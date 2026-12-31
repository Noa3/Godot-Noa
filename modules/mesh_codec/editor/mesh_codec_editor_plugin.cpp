/**************************************************************************/
/*  mesh_codec_editor_plugin.cpp                                          */
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */

#include "mesh_codec_editor_plugin.h"

#include "../mesh_codec.h"

#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/os/os.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_preset.h"
#include "editor/file_system/editor_paths.h"
#include "scene/resources/mesh.h"
#include "scene/resources/packed_scene.h"

static String _size_text(int64_t p_bytes) {
	return String::humanize_size(MAX<int64_t>(0, p_bytes));
}

void MeshCodecExportPlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_COMPRESS_MESHES), false));
}

String MeshCodecExportPlugin::_get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const {
	if (p_option == OPTION_COMPRESS_MESHES) {
		const Ref<EditorExportPreset> preset = get_export_preset();
		if (preset.is_valid() && bool(preset->get(OPTION_COMPRESS_MESHES))) {
			return TTR("Imported scenes and meshes are stored with their vertex and index data packed (nothing is lost, they load exactly as before). The pack can only be read by a GodotN build that contains the mesh codec; other builds refuse it. Project files stay as they are.");
		}
	}
	return String();
}

void MeshCodecExportPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	enabled = false;
	converted = cached = left_alone = 0;
	bytes_before = bytes_after = mesh_bytes_saved = 0;
	EditorExportPlatform::pack_needs_version_5 = false;
	const Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null() || !bool(preset->get(OPTION_COMPRESS_MESHES))) {
		return;
	}
	enabled = true;
	cache_dir = EditorPaths::get_singleton()->get_cache_dir().path_join("godot_noa_mesh_codec");
	DirAccess::make_dir_recursive_absolute(cache_dir);
}

void MeshCodecExportPlugin::_export_end() {
	if (!enabled) {
		return;
	}
	enabled = false;
	if (converted + cached == 0 && left_alone == 0) {
		return;
	}
	const String report = vformat(TTR("%d scenes and meshes use the mesh codec (%d from the cache), %s smaller (%s to %s); %d were left as they are because they would not get smaller. The pack can only be read by a GodotN build with the mesh codec."),
			converted + cached, cached, _size_text(bytes_before - bytes_after), _size_text(bytes_before), _size_text(bytes_after), left_alone);
	Ref<EditorExportPlatform> platform = get_export_platform();
	if (platform.is_valid()) {
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, TTR("Compress Meshes"), report);
	} else {
		print_line(report);
	}
}

// The imported file with the codec applied, or an empty vector when it has no meshes or would not get smaller.
Vector<uint8_t> MeshCodecExportPlugin::_convert(const String &p_imported_path, const Vector<uint8_t> &p_data) {
	const String tmp = cache_dir.path_join(vformat("tmp_%d.scn", int(OS::get_singleton()->get_process_id())));
	Ref<Resource> res = ResourceLoader::load(p_imported_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	if (res.is_null()) {
		return Vector<uint8_t>();
	}
	ArrayMesh::encode_surfaces_when_saving = true;
	const Error err = ResourceSaver::save(res, tmp, ResourceSaver::FLAG_COMPRESS);
	ArrayMesh::encode_surfaces_when_saving = false;
	Vector<uint8_t> out;
	if (err == OK) {
		out = FileAccess::get_file_as_bytes(tmp);
	}
	DirAccess::remove_absolute(tmp);
	return out;
}

Vector<uint8_t> MeshCodecExportPlugin::_convert_imported_file(const String &p_source_path, const String &p_imported_path, const Ref<ConfigFile> &p_import_config, const Vector<uint8_t> &p_data, const HashSet<String> &p_features) {
	if (!enabled || p_data.size() < 4096) {
		return p_data;
	}
	const String ext = p_imported_path.get_extension().to_lower();
	if (ext != "scn" && ext != "res" && ext != "mesh") {
		return p_data;
	}
	const String type = ResourceLoader::get_resource_type(p_imported_path);
	if (type != "PackedScene" && type != "ArrayMesh") {
		return p_data;
	}

	unsigned char hash[16];
	CryptoCore::md5(p_data.ptr(), p_data.size(), hash);
	String key;
	for (int i = 0; i < 16; i++) {
		key += String::num_int64(hash[i], 16, false).lpad(2, "0");
	}
	key += vformat("_%d_%d_%d", int(p_data.size()), MeshCodec::FORMAT_VERSION, CACHE_VERSION);
	const String cache_file = cache_dir.path_join(key + ".scn");
	const String no_gain_file = cache_dir.path_join(key + ".none");
	Vector<uint8_t> out;
	bool from_cache = false;
	if (FileAccess::exists(no_gain_file)) {
		left_alone++;
		return p_data;
	}
	if (FileAccess::exists(cache_file)) {
		out = FileAccess::get_file_as_bytes(cache_file);
		from_cache = !out.is_empty();
	}
	if (out.is_empty()) {
		out = _convert(p_imported_path, p_data);
		// Only a clear gain is worth a file that is not the one the import made (also remembered when there is none).
		if (out.is_empty() || out.size() + 4096 > p_data.size() || int64_t(out.size()) * 100 > int64_t(p_data.size()) * 97) {
			Ref<FileAccess> nf = FileAccess::open(no_gain_file, FileAccess::WRITE);
			if (nf.is_valid()) {
				nf->store_8(0);
			}
			left_alone++;
			return p_data;
		}
		Ref<FileAccess> cf = FileAccess::open(cache_file, FileAccess::WRITE);
		if (cf.is_valid()) {
			cf->store_buffer(out.ptr(), out.size());
		}
	}
	if (from_cache) {
		cached++;
	} else {
		converted++;
	}
	bytes_before += p_data.size();
	bytes_after += out.size();
	EditorExportPlatform::pack_needs_version_5 = true;
	return out;
}

MeshCodecEditorPlugin::MeshCodecEditorPlugin() {
	export_plugin.instantiate();
	add_export_plugin(export_plugin);
}
