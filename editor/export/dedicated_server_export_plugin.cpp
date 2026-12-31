/**************************************************************************/
/*  dedicated_server_export_plugin.cpp                                    */
/**************************************************************************/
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
/**************************************************************************/

#include "dedicated_server_export_plugin.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "editor/export/dedicated_server_docker.h"

static const char *EXAMPLE_FILES_OPTION = "godot_noa/server_example_files";
static const char *DOCKER_OPTION = "godot_noa/server_docker"; // 0 = off, 1 = write the files, 2 = also build the image
static const char *DOCKER_IMAGE_OPTION = "godot_noa/server_docker_image";
static const char *DOCKER_PORTS_OPTION = "godot_noa/server_docker_ports";
static const char *DOCKER_BASE_OPTION = "godot_noa/server_docker_base";

EditorExportPreset::FileExportMode DedicatedServerExportPlugin::_get_export_mode_for_path(const String &p_path) {
	Ref<EditorExportPreset> preset = get_export_preset();
	ERR_FAIL_COND_V(preset.is_null(), EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED);

	_scan_scripts();

	EditorExportPreset::FileExportMode mode = preset->get_file_export_mode(p_path);
	if (mode == EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED) {
		String path = p_path;
		if (path.begins_with("res://")) {
			path = path.substr(6);
		}

		Vector<String> parts = path.split("/");

		while (parts.size() > 0) {
			parts.resize(parts.size() - 1);

			String test_path = "res://";
			if (parts.size() > 0) {
				test_path += String("/").join(parts) + "/";
			}

			mode = preset->get_file_export_mode(test_path);
			if (mode != EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED) {
				break;
			}
		}
	}

	// Godot-Noa: a file that a script names and reads as data (a height map, a collision mesh) is kept.
	if (mode == EditorExportPreset::MODE_FILE_STRIP && script_kept_paths.has(p_path)) {
		mode = EditorExportPreset::MODE_FILE_KEEP;
	}
	return mode;
}

PackedStringArray DedicatedServerExportPlugin::_get_export_features(const Ref<EditorExportPlatform> &p_platform, bool p_debug) const {
	PackedStringArray ret;

	Ref<EditorExportPreset> preset = get_export_preset();
	ERR_FAIL_COND_V(preset.is_null(), ret);

	if (preset->is_dedicated_server()) {
		ret.append("dedicated_server");
	}
	return ret;
}

uint64_t DedicatedServerExportPlugin::_get_customization_configuration_hash() const {
	Ref<EditorExportPreset> preset = get_export_preset();
	ERR_FAIL_COND_V(preset.is_null(), 0);

	if (preset->get_export_filter() != EditorExportPreset::EXPORT_CUSTOMIZED) {
		return 0;
	}

	// Godot-Noa: the files that scripts read as data and the kinds of placeholders change what is exported, too.
	_scan_scripts();
	Vector<String> kept;
	for (const KeyValue<String, String> &E : script_kept_paths) {
		kept.push_back(E.key);
	}
	kept.sort();
	return hash_murmur3_one_64(preset->get_customized_files().hash(), hash_murmur3_one_64(String("|").join(kept).hash64(), 2));
}

bool DedicatedServerExportPlugin::_begin_customize_scenes(const Ref<EditorExportPlatform> &p_platform, const Vector<String> &p_features) {
	Ref<EditorExportPreset> preset = get_export_preset();
	ERR_FAIL_COND_V(preset.is_null(), false);

	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;

	return preset->get_export_filter() == EditorExportPreset::EXPORT_CUSTOMIZED;
}

bool DedicatedServerExportPlugin::_begin_customize_resources(const Ref<EditorExportPlatform> &p_platform, const Vector<String> &p_features) {
	Ref<EditorExportPreset> preset = get_export_preset();
	ERR_FAIL_COND_V(preset.is_null(), false);

	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;

	return preset->get_export_filter() == EditorExportPreset::EXPORT_CUSTOMIZED;
}

Node *DedicatedServerExportPlugin::_customize_scene(Node *p_root, const String &p_path) {
	// Simply set the export mode based on the scene path. All the real
	// customization happens in _customize_resource().
	current_export_mode = _get_export_mode_for_path(p_path);
	return nullptr;
}

Ref<Resource> DedicatedServerExportPlugin::_customize_resource(const Ref<Resource> &p_resource, const String &p_path) {
	// If the resource has a path, we use that to get our export mode. But if it
	// doesn't, we assume that this resource is embedded in the last resource with
	// a path.
	if (p_path != "") {
		current_export_mode = _get_export_mode_for_path(p_path);
	}

	if (p_resource.is_valid() && current_export_mode == EditorExportPreset::MODE_FILE_STRIP) {
		Callable::CallError err;
		Ref<Resource> result = p_resource->callp("create_placeholder", nullptr, 0, err);
		if (err.error == Callable::CallError::CALL_OK) {
			return result;
		}
		// Godot-Noa: sounds and fonts have no placeholder in Godot. A server plays no sound and draws no text.
		const StringName cls = p_resource->get_class_name();
		if (cls == "AudioStreamWAV" || cls == "AudioStreamOggVorbis" || cls == "AudioStreamMP3" || cls == "AudioStreamQOA") {
			return _make_audio_placeholder(p_resource);
		}
		if (cls == "FontFile") {
			Ref<Resource> font(Object::cast_to<Resource>(ClassDB::instantiate("FontFile")));
			return font;
		}
	}

	return Ref<Resource>();
}

void DedicatedServerExportPlugin::_end_customize_scenes() {
	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;
}

void DedicatedServerExportPlugin::_end_customize_resources() {
	current_export_mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;
}

// ---------------------------------------------------------------------------------------------------------------------
// Godot-Noa additions: sound and font placeholders, what scripts read as data, and the export report.

Ref<Resource> DedicatedServerExportPlugin::_make_audio_placeholder(const Ref<Resource> &p_stream) {
	// A short silent 8 bit sound with the length of the original, so that code that waits for get_length() keeps working.
	double length = 0.0;
	Callable::CallError err;
	Variant ret = p_stream->callp("get_length", nullptr, 0, err);
	if (err.error == Callable::CallError::CALL_OK && (ret.get_type() == Variant::FLOAT || ret.get_type() == Variant::INT)) {
		length = ret;
	}
	length = CLAMP(length, 0.0, 86400.0);
	const int rate = length > 4096.0 ? 1 : MAX(1, (int)(4096.0 / MAX(length, 0.001)));
	const int count = MAX(1, (int)Math::round(length * rate));

	Object *obj = ClassDB::instantiate("AudioStreamWAV");
	ERR_FAIL_NULL_V(obj, Ref<Resource>());
	Ref<Resource> placeholder(Object::cast_to<Resource>(obj));
	PackedByteArray data;
	data.resize(count);
	data.fill(0);
	placeholder->set("format", 0); // 8 bits.
	placeholder->set("mix_rate", rate);
	placeholder->set("stereo", false);
	placeholder->set("data", data);
	return placeholder;
}

String DedicatedServerExportPlugin::_removal_kind(const String &p_type) {
	if (p_type.is_empty() || !ClassDB::class_exists(p_type)) {
		return String();
	}
	if (ClassDB::is_parent_class(p_type, "Texture")) {
		return "Textures";
	}
	if (ClassDB::is_parent_class(p_type, "Mesh")) {
		return "Meshes";
	}
	if (ClassDB::is_parent_class(p_type, "Material")) {
		return "Materials";
	}
	if (p_type == "AudioStreamWAV" || p_type == "AudioStreamOggVorbis" || p_type == "AudioStreamMP3" || p_type == "AudioStreamQOA") {
		return "Sounds";
	}
	if (p_type == "FontFile") {
		return "Fonts";
	}
	return String();
}

uint64_t DedicatedServerExportPlugin::_stored_size(const String &p_path) {
	String stored = p_path;
	if (FileAccess::exists(p_path + ".import")) {
		const String internal = ResourceFormatImporter::get_singleton()->get_internal_resource_path(p_path);
		if (!internal.is_empty()) {
			stored = internal;
		}
	}
	Ref<FileAccess> f = FileAccess::open(stored, FileAccess::READ);
	return f.is_valid() ? f->get_length() : 0;
}

static bool _is_data_path_char(char32_t p_c) {
	return !(p_c == '"' || p_c == '\'' || p_c == ' ' || p_c == '\t' || p_c == '\n' || p_c == '\r' || p_c == ')' || p_c == '(' || p_c == ',' || p_c == ']' || p_c == '[' || p_c == '}' || p_c == '{' || p_c == ';' || p_c == '`');
}

static bool _has_data_extension(const String &p_path, bool &r_is_mesh) {
	const String ext = p_path.get_extension().to_lower();
	static const char *image_ext[] = { "png", "jpg", "jpeg", "webp", "bmp", "tga", "exr", "hdr", "svg", "ktx", "dds", nullptr };
	static const char *mesh_ext[] = { "res", "tres", "mesh", "obj", "glb", "gltf", "fbx", nullptr };
	for (int i = 0; image_ext[i]; i++) {
		if (ext == image_ext[i]) {
			r_is_mesh = false;
			return true;
		}
	}
	for (int i = 0; mesh_ext[i]; i++) {
		if (ext == mesh_ext[i]) {
			r_is_mesh = true;
			return true;
		}
	}
	return false;
}

void DedicatedServerExportPlugin::_scan_script(const String &p_path) const {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	if (f.is_null() || f->get_length() > 4 * 1024 * 1024) {
		return;
	}
	const String text = f->get_as_text();
	// Compare without case and underscores, so that GDScript (get_image) and C# (GetImage) match the same token.
	const String normalized = text.to_lower().replace("_", "");

	static const char *image_tokens[] = { "getimage(", "image.load", "loadfromfile(", nullptr };
	static const char *mesh_tokens[] = { "createtrimeshshape", "createconvexshape", "createmultipleconvexshapes", "createoutline", "generatetrianglemesh", "getfaces(", "surfacegetarrays", "surfacegetblendshapearrays", "meshdatatool", "getmesharrays", nullptr };
	static const char *nav_tokens[] = { "parsesourcegeometrydata", "bakefromsourcegeometrydata", "bakenavigationmesh", nullptr };

	String image_token, mesh_token, nav_token;
	for (int i = 0; image_tokens[i] && image_token.is_empty(); i++) {
		if (normalized.contains(image_tokens[i])) {
			image_token = image_tokens[i];
		}
	}
	for (int i = 0; mesh_tokens[i] && mesh_token.is_empty(); i++) {
		if (normalized.contains(mesh_tokens[i])) {
			mesh_token = mesh_tokens[i];
		}
	}
	for (int i = 0; nav_tokens[i] && nav_token.is_empty(); i++) {
		if (normalized.contains(nav_tokens[i])) {
			nav_token = nav_tokens[i];
		}
	}
	if (image_token.is_empty() && mesh_token.is_empty() && nav_token.is_empty()) {
		return;
	}

	// Files this script names with a path.
	int named_images = 0;
	int named_meshes = 0;
	int from = 0;
	while (true) {
		const int at = text.find("res://", from);
		if (at < 0) {
			break;
		}
		int end = at + 6;
		while (end < text.length() && _is_data_path_char(text[end])) {
			end++;
		}
		const String path = text.substr(at, end - at);
		from = end;
		bool is_mesh = false;
		if (!_has_data_extension(path, is_mesh) || !FileAccess::exists(path)) {
			continue;
		}
		if (is_mesh && !mesh_token.is_empty()) {
			script_kept_paths[path] = p_path;
			named_meshes++;
		} else if (!is_mesh && !image_token.is_empty()) {
			script_kept_paths[path] = p_path;
			named_images++;
		}
	}
	if (!image_token.is_empty() && named_images == 0) {
		scan_warnings.push_back(vformat("%s reads image data (%s) but names no image file. Images that scenes or exported variables give it are replaced by placeholders on the server. Set them to \"Keep\" in the export dialog if it needs their pixels.", p_path, image_token));
	}
	if (!mesh_token.is_empty() && named_meshes == 0) {
		scan_warnings.push_back(vformat("%s reads mesh data (%s) but names no mesh file. Meshes that scenes give it are replaced by placeholders on the server (no triangles). Set them to \"Keep\" in the export dialog if it needs them, for example to build a collision shape.", p_path, mesh_token));
	}
	if (!nav_token.is_empty()) {
		scan_warnings.push_back(vformat("%s builds a navigation mesh at runtime (%s) from meshes. Meshes are placeholders on the server, so the result would be empty. Bake in the editor, or set the meshes to \"Keep\".", p_path, nav_token));
	}
}

void DedicatedServerExportPlugin::_scan_directory(const String &p_dir, int p_depth) const {
	if (p_depth > 24) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (name.begins_with(".")) {
			name = da->get_next();
			continue;
		}
		const String path = p_dir.path_join(name);
		if (da->current_is_dir()) {
			// A folder with its own project.godot is another project.
			if (!FileAccess::exists(path.path_join("project.godot"))) {
				_scan_directory(path, p_depth + 1);
			}
		} else {
			const String ext = name.get_extension().to_lower();
			if (ext == "gd" || ext == "cs") {
				_scan_script(path);
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
}

void DedicatedServerExportPlugin::_scan_scripts() const {
	if (scanned) {
		return;
	}
	scanned = true;
	script_kept_paths.clear();
	scan_warnings.clear();
	_scan_directory("res://", 0);
}

void DedicatedServerExportPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	server_only_dirs.clear();
	server_only_classes.clear();
	Ref<EditorExportPreset> begin_preset = get_export_preset();
	if (begin_preset.is_valid() && !begin_preset->is_dedicated_server()) {
		// A game for players: server-only folders stay out, and nothing else may point into them.
		_find_server_only_dirs("res://", 0);
		if (!server_only_dirs.is_empty()) {
			for (const String &dir : server_only_dirs) {
				_collect_server_only_classes(dir, 0);
			}
			_check_server_only_references("res://", 0);
			// project.godot (autoloads and settings) is not in the file list.
			const String settings = FileAccess::get_file_as_string("res://project.godot");
			for (const String &dir : server_only_dirs) {
				if (settings.contains(dir + "/")) {
					_server_only_error(vformat("project.godot refers to a file in the server-only folder %s (an autoload or a setting). The game for players would not find it. Move it out of the folder, or load it only on the server (OS.has_feature(\"dedicated_server\")).", dir));
					break;
				}
			}
		}
		return;
	}
	scanned = false;
	_scan_scripts();
	report_removed.clear();
	report_kept.clear();
	report_kept_files.clear();
	report_path = p_path;
}

bool DedicatedServerExportPlugin::_is_in_server_only_dir(const String &p_path) const {
	for (const String &dir : server_only_dirs) {
		if (p_path.begins_with(dir + "/")) {
			return true;
		}
	}
	return false;
}

void DedicatedServerExportPlugin::_server_only_error(const String &p_message) const {
	Ref<EditorExportPlatform> platform = get_export_platform();
	if (platform.is_valid()) {
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, "Server only", p_message);
	}
	ERR_PRINT("Server-only folder: " + p_message);
}

void DedicatedServerExportPlugin::_find_server_only_dirs(const String &p_dir, int p_depth) {
	if (p_depth > 24) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (da->current_is_dir() && !name.begins_with(".")) {
			const String path = p_dir.path_join(name);
			if (name == "server_only") {
				server_only_dirs.insert(path);
			} else if (!FileAccess::exists(path.path_join("project.godot"))) {
				_find_server_only_dirs(path, p_depth + 1);
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
}

void DedicatedServerExportPlugin::_collect_server_only_classes(const String &p_dir, int p_depth) {
	if (p_depth > 24) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		const String path = p_dir.path_join(name);
		if (name.begins_with(".")) {
			// hidden
		} else if (da->current_is_dir()) {
			_collect_server_only_classes(path, p_depth + 1);
		} else if (name.get_extension().to_lower() == "gd") {
			const String text = FileAccess::get_file_as_string(path);
			for (const String &line : text.split("\n")) {
				const String t = line.strip_edges();
				if (t.begins_with("class_name ")) {
					const String rest = t.substr(11).strip_edges();
					int end = 0;
					while (end < rest.length() && (rest[end] == '_' || (rest[end] >= '0' && rest[end] <= '9') || (rest[end] >= 'a' && rest[end] <= 'z') || (rest[end] >= 'A' && rest[end] <= 'Z'))) {
						end++;
					}
					if (end > 0) {
						server_only_classes[rest.left(end)] = path;
					}
				}
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
}

static bool _uses_identifier(const String &p_text, const String &p_name) {
	int from = 0;
	while (true) {
		const int at = p_text.find(p_name, from);
		if (at < 0) {
			return false;
		}
		from = at + p_name.length();
		auto is_ident = [](char32_t c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
		const bool before_ok = at == 0 || !is_ident(p_text[at - 1]);
		const bool after_ok = from >= p_text.length() || !is_ident(p_text[from]);
		if (before_ok && after_ok) {
			return true;
		}
	}
}

void DedicatedServerExportPlugin::_check_server_only_references(const String &p_dir, int p_depth) {
	if (p_depth > 24) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		const String path = p_dir.path_join(name);
		if (name.begins_with(".")) {
			// .godot and hidden folders
		} else if (da->current_is_dir()) {
			if (name != "server_only" && !FileAccess::exists(path.path_join("project.godot"))) {
				_check_server_only_references(path, p_depth + 1);
			}
		} else {
			const String ext = name.get_extension().to_lower();
			if (ext == "gd" || ext == "cs" || ext == "tscn" || ext == "tres" || ext == "gdshader") {
				Ref<FileAccess> f = FileAccess::open(path, FileAccess::READ);
				if (f.is_valid() && f->get_length() < 8 * 1024 * 1024) {
					const String text = f->get_as_text();
					for (const String &dir : server_only_dirs) {
						if (text.contains(dir + "/")) {
							_server_only_error(vformat("%s refers to a file in the server-only folder %s, but that folder is not part of the game for players, so it would fail there. Load it only on the server (OS.has_feature(\"dedicated_server\")) and keep the reference inside the server_only folder, or move the file out of it.", path, dir));
							break;
						}
					}
					if (ext == "gd" || ext == "cs") {
						for (const KeyValue<String, String> &E : server_only_classes) {
							if (_uses_identifier(text, E.key)) {
								_server_only_error(vformat("%s uses the class %s, which is declared in %s inside a server-only folder. That script is not part of the game for players. Use it only from scripts in a server_only folder, or move the class out of it.", path, E.key, E.value));
							}
						}
					}
				}
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
}

void DedicatedServerExportPlugin::_export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) {
	Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_valid() && !preset->is_dedicated_server() && _is_in_server_only_dir(p_path)) {
		skip();
		return;
	}
	if (preset.is_null() || preset->get_export_filter() != EditorExportPreset::EXPORT_CUSTOMIZED) {
		return;
	}
	const String kind = _removal_kind(p_type);
	if (kind.is_empty()) {
		return;
	}
	const EditorExportPreset::FileExportMode mode = _get_export_mode_for_path(p_path);
	if (mode == EditorExportPreset::MODE_FILE_STRIP) {
		ReportEntry &e = report_removed[kind];
		e.count++;
		e.bytes += _stored_size(p_path);
	} else if (mode == EditorExportPreset::MODE_FILE_KEEP) {
		const String reason = script_kept_paths.has(p_path) ? String("read as data by ") + script_kept_paths[p_path] : String("set to Keep");
		ReportEntry &e = report_kept[reason.begins_with("read as data") ? String("read as data by a script") : reason];
		e.count++;
		e.bytes += _stored_size(p_path);
		report_kept_files.push_back(p_path + " (" + reason + ")");
	}
}

String DedicatedServerExportPlugin::_build_report() const {
	String text = "Dedicated server export report\n";
	uint64_t removed_total = 0;
	const char *order[] = { "Textures", "Meshes", "Materials", "Sounds", "Fonts" };
	text += "\nReplaced by placeholders (size before; a placeholder takes a few hundred bytes to a few KB):\n";
	bool any = false;
	for (const char *kind : order) {
		if (!report_removed.has(kind)) {
			continue;
		}
		any = true;
		const ReportEntry &e = report_removed[kind];
		removed_total += e.bytes;
		text += vformat("  %s: %d files, %s\n", kind, e.count, String::humanize_size(e.bytes));
	}
	if (!any) {
		text += "  nothing\n";
	}
	text += vformat("  Together about %s less than a normal export.\n", String::humanize_size(removed_total));

	text += "\nKept although visual (and why):\n";
	if (report_kept.is_empty()) {
		text += "  nothing\n";
	}
	for (const KeyValue<String, ReportEntry> &E : report_kept) {
		text += vformat("  %s: %d files, %s\n", E.key, E.value.count, String::humanize_size(E.value.bytes));
	}
	for (const String &f : report_kept_files) {
		text += "    " + f + "\n";
	}
	text += "\nStays in any case: collision shapes, navigation data, animations, scenes, scripts and everything the export dialog marks as Keep.\n";

	if (!scan_warnings.is_empty()) {
		text += "\nWarnings:\n";
		for (const String &w : scan_warnings) {
			text += "  - " + w + "\n";
		}
	}
	text += "\nThe project files were not changed. To see the real sizes, compare the size of this pack with an export of a normal preset.\n";
	return text;
}

void DedicatedServerExportPlugin::_export_end() {
	Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null()) {
		return;
	}
	if (preset->get_export_filter() == EditorExportPreset::EXPORT_CUSTOMIZED) {
		const String text = _build_report();
		print_line(text);
		for (const String &w : scan_warnings) {
			WARN_PRINT("Dedicated server export: " + w);
		}
		if (!report_path.is_empty()) {
			Ref<FileAccess> f = FileAccess::open(report_path + ".server-report.txt", FileAccess::WRITE);
			if (f.is_valid()) {
				f->store_string(text);
			}
		}
		if (bool(preset->get(EXAMPLE_FILES_OPTION))) {
			_write_example_files(report_path);
		}
		scanned = false;
	}
	if (preset->is_dedicated_server() && _is_linux_export() && int(preset->get(DOCKER_OPTION)) > 0) {
		_write_docker_files(report_path, int(preset->get(DOCKER_OPTION)) >= 2);
	}
}

void DedicatedServerExportPlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, EXAMPLE_FILES_OPTION), true));
	if (p_platform.is_valid() && p_platform->get_os_name() == "Linux") {
		// Docker image for the server (Linux programs only). Off by default: presets from before this option stay as they were.
		r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, DOCKER_OPTION, PROPERTY_HINT_ENUM, "Off,Write Files,Write Files and Build Image"), 0));
		r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, DOCKER_IMAGE_OPTION), ""));
		r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, DOCKER_PORTS_OPTION), DedicatedServerDocker::DEFAULT_PORTS));
		r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, DOCKER_BASE_OPTION), ""));
	}
}

bool DedicatedServerExportPlugin::_get_export_option_visibility(const Ref<EditorExportPlatform> &p_platform, const String &p_option_name) const {
	if (p_option_name == EXAMPLE_FILES_OPTION || p_option_name == DOCKER_OPTION || p_option_name == DOCKER_IMAGE_OPTION || p_option_name == DOCKER_PORTS_OPTION || p_option_name == DOCKER_BASE_OPTION) {
		Ref<EditorExportPreset> preset = get_export_preset();
		return preset.is_valid() && preset->is_dedicated_server();
	}
	return true;
}

bool DedicatedServerExportPlugin::_is_linux_export() const {
	Ref<EditorExportPlatform> platform = get_export_platform();
	return platform.is_valid() && platform->get_os_name() == "Linux";
}

// The program name next to the pack, the lower case name for services and containers, and the project name.
void DedicatedServerExportPlugin::_get_export_names(const String &p_export_path, String &r_exe, String &r_service_name, String &r_project, bool &r_windows) const {
	Ref<EditorExportPlatform> platform = get_export_platform();
	r_windows = platform.is_valid() && platform->get_os_name() == "Windows";
	String exe = p_export_path.get_file();
	String project = String(GLOBAL_GET("application/config/name")).strip_edges();
	if (project.is_empty()) {
		project = "game";
	}
	if (exe.get_extension().to_lower() == "pck" || exe.get_extension().to_lower() == "zip") {
		// Linux exports are named after the processor type (like the Linux export itself does).
		String arch = "x86_64";
		Ref<EditorExportPreset> arch_preset = get_export_preset();
		if (arch_preset.is_valid() && platform.is_valid() && platform->get_os_name() == "Linux" && arch_preset->has("binary_format/architecture")) {
			const String preset_arch = arch_preset->get("binary_format/architecture");
			if (!preset_arch.is_empty()) {
				arch = preset_arch;
			}
		}
		exe = exe.get_basename() + (r_windows ? ".exe" : "." + arch);
	}
	String service_name = exe.get_basename().to_lower().replace(" ", "-");
	if (service_name.is_empty()) {
		service_name = "game-server";
	}
	r_exe = exe;
	r_service_name = service_name;
	r_project = project;
}

void DedicatedServerExportPlugin::_write_example_files(const String &p_export_path) const {
	if (p_export_path.is_empty()) {
		return;
	}
	const String dir = p_export_path.get_base_dir();
	String exe, service_name, project;
	bool windows = false;
	_get_export_names(p_export_path, exe, service_name, project, windows);

	// Existing files are never overwritten: the developer may have changed them.
	auto write = [&](const String &p_name, const String &p_text) {
		const String path = dir.path_join(p_name);
		if (FileAccess::exists(path)) {
			return;
		}
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(p_text);
			print_line("Dedicated server export: wrote example file " + path);
		}
	};

	write("server.cfg", "; Settings of the server. ServerRuntime reads this file (next to the program), command line options and\n; SERVER_<NAME> environment variables win over it. Remove the semicolon to use a line.\n[server]\n;port=7777\n;max_players=16\n;password=\n");
	if (windows) {
		write("start-server.bat", "@echo off\r\nrem Starts the dedicated server of " + project + ". Options after -- are read by the game (see server.cfg).\r\ncd /d \"%~dp0\"\r\n\"" + exe + "\" -- --server %*\r\n");
		return;
	}
	write("start-server.sh", "#!/bin/sh\n# Starts the dedicated server of " + project + ". Options after -- are read by the game (see server.cfg).\ncd \"$(dirname \"$0\")\" || exit 1\nexec ./" + exe + " -- --server \"$@\"\n");
	write(service_name + ".service", "# systemd unit. Copy the folder to /opt/" + service_name + ", then:\n#   sudo cp " + service_name + ".service /etc/systemd/system/ && sudo systemctl enable --now " + service_name + "\n# Stopping sends SIGTERM; the game gets time to save (see ServerRuntime.shutdown_requested).\n[Unit]\nDescription=" + project + " dedicated server\nAfter=network-online.target\nWants=network-online.target\n\n[Service]\nType=simple\nUser=gameserver\nWorkingDirectory=/opt/" + service_name + "\nExecStart=/opt/" + service_name + "/" + exe + " -- --server --config=/opt/" + service_name + "/server.cfg\nRestart=on-failure\nKillSignal=SIGTERM\nTimeoutStopSec=45\nStandardInput=null\nNoNewPrivileges=true\nProtectSystem=strict\nReadWritePaths=/opt/" + service_name + "\n\n[Install]\nWantedBy=multi-user.target\n");
	// Presets that do not use the Docker option keep the simple example Dockerfile from before. With the option the full set is written instead (see _write_docker_files).
	Ref<EditorExportPreset> docker_preset = get_export_preset();
	if (docker_preset.is_null() || int(docker_preset->get(DOCKER_OPTION)) == 0) {
		write("Dockerfile", "# Build:  docker build -t " + service_name + " .\n# Run:    docker run -d -i --name " + service_name + " -p 7777:7777/udp " + service_name + "\n# (-i keeps the terminal commands of ServerRuntime working, docker stop sends SIGTERM)\nFROM debian:stable-slim\nRUN useradd --create-home gameserver\nWORKDIR /srv/game\nCOPY --chown=gameserver:gameserver . /srv/game\nRUN chmod +x /srv/game/" + exe + "\nUSER gameserver\nEXPOSE 7777/udp\nSTOPSIGNAL SIGTERM\nENTRYPOINT [\"/srv/game/" + exe + "\", \"--\", \"--server\"]\n");
	}
}

void DedicatedServerExportPlugin::_write_docker_files(const String &p_export_path, bool p_build) const {
	if (p_export_path.is_empty()) {
		return;
	}
	Ref<EditorExportPlatform> platform = get_export_platform();
	Ref<EditorExportPreset> preset = get_export_preset();
	ERR_FAIL_COND(platform.is_null() || preset.is_null());
	const String dir = p_export_path.get_base_dir();
	String exe, service_name, project;
	bool windows = false;
	_get_export_names(p_export_path, exe, service_name, project, windows);
	const String category = "Server Docker";
	// The export dialog shows the messages; a command-line export prints them.
	auto notify = [&](EditorExportPlatform::ExportMessageType p_type, const String &p_text) {
		platform->add_message(p_type, category, p_text);
	};

	DedicatedServerDocker::Settings settings;
	settings.project = project;
	settings.exe = exe;
	settings.name = DedicatedServerDocker::sanitize_image(service_name, "game-server");
	settings.image = DedicatedServerDocker::sanitize_image(String(preset->get(DOCKER_IMAGE_OPTION)), settings.name);
	String port_error;
	settings.ports = DedicatedServerDocker::parse_ports(String(preset->get(DOCKER_PORTS_OPTION)), port_error);
	if (settings.ports.is_empty()) {
		notify(EditorExportPlatform::EXPORT_MESSAGE_WARNING, port_error + " " + vformat(TTR("Using %s."), DedicatedServerDocker::DEFAULT_PORTS));
		settings.ports = DedicatedServerDocker::parse_ports(DedicatedServerDocker::DEFAULT_PORTS, port_error);
	}
	// A "data_*" folder next to the program holds the .NET runtime of a C# game.
	{
		Ref<DirAccess> da = DirAccess::open(dir);
		if (da.is_valid()) {
			da->list_dir_begin();
			String entry = da->get_next();
			while (!entry.is_empty()) {
				if (da->current_is_dir() && entry.begins_with("data_")) {
					settings.csharp = true;
				}
				entry = da->get_next();
			}
			da->list_dir_end();
		}
	}
	const bool csharp_project = ProjectSettings::get_singleton()->has_setting("dotnet/project/assembly_name") && !String(GLOBAL_GET("dotnet/project/assembly_name")).strip_edges().is_empty();
	if (csharp_project && !settings.csharp) {
		// The C# export failed (the build of the project, for example): there is no .NET runtime next to the program.
		notify(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("The project uses C#, but the export has no data_* folder with the .NET runtime (the C# build probably failed, see the messages above). No Docker files were written and no image was built."));
		return;
	}
	if (p_build && platform->get_worst_message_type() == EditorExportPlatform::EXPORT_MESSAGE_ERROR) {
		notify(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("The export has errors, so no image was built."));
		p_build = false;
	}
	const bool server_exists = FileAccess::exists(dir.path_join(exe));
	const DedicatedServerDocker::ElfInfo elf = server_exists ? DedicatedServerDocker::scan_elf_file(dir.path_join(exe)) : DedicatedServerDocker::ElfInfo();
	settings.base_image = String(preset->get(DOCKER_BASE_OPTION)).strip_edges();
	if (settings.base_image.is_empty()) {
		// Automatic: the small default, or a newer distribution if the program (a template built on a rolling distribution) needs a newer glibc.
		settings.base_image = DedicatedServerDocker::choose_base(elf, settings.csharp);
		if (settings.base_image != DedicatedServerDocker::get_default_base(settings.csharp)) {
			notify(EditorExportPlatform::EXPORT_MESSAGE_INFO, vformat(TTR("The server program needs glibc %d.%d, newer than the small default base image (%s). The image is based on %s instead (about 100 MB instead of 4 MB). To choose another base, set \"Server Docker Base\"."), elf.glibc_major, elf.glibc_minor, DedicatedServerDocker::get_default_base(settings.csharp), settings.base_image));
		}
	}
	const String existing_dockerfile = dir.path_join("Dockerfile");
	if (FileAccess::exists(existing_dockerfile)) {
		// Files from an earlier export are never overwritten: tell if the one that stays uses another base than this export would.
		const String old_base = DedicatedServerDocker::get_dockerfile_base(FileAccess::get_file_as_string(existing_dockerfile));
		if (!old_base.is_empty() && old_base != settings.base_image) {
			notify(EditorExportPlatform::EXPORT_MESSAGE_WARNING, vformat(TTR("The existing Dockerfile uses the base image %s, this export would use %s. Existing files are not overwritten: delete the Dockerfile to write a new one."), old_base, settings.base_image));
		}
	}

	// Existing files are never overwritten: the developer may have changed them.
	auto write = [&](const String &p_name, const String &p_text) {
		const String path = dir.path_join(p_name);
		if (FileAccess::exists(path)) {
			return;
		}
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(p_text);
			print_line("Dedicated server export: wrote " + path);
		} else {
			notify(EditorExportPlatform::EXPORT_MESSAGE_WARNING, vformat(TTR("Could not write %s."), path));
		}
	};
	write("Dockerfile", DedicatedServerDocker::make_dockerfile(settings));
	write(".dockerignore", DedicatedServerDocker::make_dockerignore(settings));
	write("docker-compose.yml", DedicatedServerDocker::make_compose(settings));
	if (!FileAccess::exists(dir.path_join("server.cfg"))) {
		// The compose file mounts server.cfg; a missing file would become an empty folder.
		write("server.cfg", "; Settings of the server. See the example files option. Remove the semicolon to use a line.\n[server]\n;port=7777\n;max_players=16\n");
	}

	if (!server_exists) {
		if (p_build) {
			notify(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("No server program was exported (pack only), so no image was built."));
		}
		return;
	}
	if (!elf.valid) {
		notify(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("The server program is not a 64-bit Linux program for x86_64 or arm64, so it cannot run in this kind of image."));
		return;
	}
	const String glibc_problem = DedicatedServerDocker::check_glibc(elf, settings);
	if (!glibc_problem.is_empty()) {
		notify(EditorExportPlatform::EXPORT_MESSAGE_WARNING, glibc_problem);
	}
	if (!p_build) {
		return;
	}
	String problem;
	const String tool = DedicatedServerDocker::find_tool(problem);
	if (tool.is_empty()) {
		notify(EditorExportPlatform::EXPORT_MESSAGE_WARNING, problem);
		return;
	}
	String log;
	const String error = DedicatedServerDocker::build_image(tool, dir, settings, elf, log);
	if (!error.is_empty()) {
		notify(EditorExportPlatform::EXPORT_MESSAGE_ERROR, error);
		return;
	}
	notify(EditorExportPlatform::EXPORT_MESSAGE_INFO, vformat(TTR("Image %s was built with %s. Nothing was pushed anywhere; to run it: docker compose up -d (in the export folder)."), settings.image, tool));
}
