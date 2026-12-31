/**************************************************************************/
/*  mesh_codec_editor_plugin.h                                            */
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

#pragma once

#include "editor/export/editor_export_plugin.h"
#include "editor/plugins/editor_plugin.h"

// Export option "Compress Meshes" (godot_noa/compress_meshes, off by default): the imported scenes and meshes are
// written to the export with their surface arrays packed by the mesh codec (modules/mesh_codec/mesh_codec.h). The
// project files and the import results on disk stay as they are; a mesh loads bit-identical to before.
class MeshCodecExportPlugin : public EditorExportPlugin {
	GDSOFTCLASS(MeshCodecExportPlugin, EditorExportPlugin);

public:
	static constexpr const char *OPTION_COMPRESS_MESHES = "godot_noa/compress_meshes";
	static constexpr int ZSTD_LEVEL = 19;
	// Changes whenever the encoder changes what it writes, so that cached results are not reused.
	static constexpr int CACHE_VERSION = 1;

private:
	bool enabled = false;
	String cache_dir;
	int converted = 0;
	int cached = 0;
	int left_alone = 0;
	int64_t bytes_before = 0;
	int64_t bytes_after = 0;
	int64_t mesh_bytes_saved = 0;

	Vector<uint8_t> _convert(const String &p_imported_path, const Vector<uint8_t> &p_data);

protected:
	String get_name() const override { return "GodotNoaMeshCodec"; }

	void _get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const override;
	String _get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const override;
	void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
	void _export_end() override;
	Vector<uint8_t> _convert_imported_file(const String &p_source_path, const String &p_imported_path, const Ref<ConfigFile> &p_import_config, const Vector<uint8_t> &p_data, const HashSet<String> &p_features) override;
};

class MeshCodecEditorPlugin : public EditorPlugin {
	GDCLASS(MeshCodecEditorPlugin, EditorPlugin);

	Ref<MeshCodecExportPlugin> export_plugin;

public:
	MeshCodecEditorPlugin();
};
