/**************************************************************************/
/*  dedicated_server_export_plugin.h                                      */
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

#pragma once

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "editor/export/editor_export_plugin.h"

class DedicatedServerExportPlugin : public EditorExportPlugin {
	GDSOFTCLASS(DedicatedServerExportPlugin, EditorExportPlugin);

private:
	EditorExportPreset::FileExportMode current_export_mode;

	EditorExportPreset::FileExportMode _get_export_mode_for_path(const String &p_path);

	// Godot-Noa: what the scripts of the project read as data (images, meshes), found before the export starts.
	// Files that a script names and reads as data stay in the server export; the rest is reported.
	struct ReportEntry {
		int count = 0;
		uint64_t bytes = 0;
	};
	mutable bool scanned = false;
	mutable HashMap<String, String> script_kept_paths; // Project file -> the script that reads it as data.
	mutable Vector<String> scan_warnings;
	HashMap<String, ReportEntry> report_removed; // By kind: Textures, Meshes, ...
	HashMap<String, ReportEntry> report_kept; // By reason.
	Vector<String> report_kept_files;
	String report_path;

	void _scan_scripts() const;
	void _scan_directory(const String &p_dir, int p_depth) const;
	void _scan_script(const String &p_path) const;
	static String _removal_kind(const String &p_type);
	static uint64_t _stored_size(const String &p_path);
	static Ref<Resource> _make_audio_placeholder(const Ref<Resource> &p_stream);
	String _build_report() const;

	// Godot-Noa: folders named "server_only" are left out of exports that are not dedicated server exports.
	HashSet<String> server_only_dirs; // res:// paths of the folders
	HashMap<String, String> server_only_classes; // class_name -> script, for scripts inside those folders
	void _collect_server_only_classes(const String &p_dir, int p_depth);
	void _find_server_only_dirs(const String &p_dir, int p_depth);
	void _check_server_only_references(const String &p_dir, int p_depth);
	bool _is_in_server_only_dir(const String &p_path) const;
	void _server_only_error(const String &p_message) const;
	void _write_example_files(const String &p_export_path) const;
	void _write_docker_files(const String &p_export_path, bool p_build) const;
	void _get_export_names(const String &p_export_path, String &r_exe, String &r_service_name, String &r_project, bool &r_windows) const;
	bool _is_linux_export() const;

protected:
	String get_name() const override { return "DedicatedServer"; }

	PackedStringArray _get_export_features(const Ref<EditorExportPlatform> &p_platform, bool p_debug) const override;
	void _get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const override;
	bool _get_export_option_visibility(const Ref<EditorExportPlatform> &p_platform, const String &p_option_name) const override;
	uint64_t _get_customization_configuration_hash() const override;

	bool _begin_customize_scenes(const Ref<EditorExportPlatform> &p_platform, const Vector<String> &p_features) override;
	bool _begin_customize_resources(const Ref<EditorExportPlatform> &p_platform, const Vector<String> &p_features) override;

	Node *_customize_scene(Node *p_root, const String &p_path) override;
	Ref<Resource> _customize_resource(const Ref<Resource> &p_resource, const String &p_path) override;

	void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
	void _export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) override;
	void _export_end() override;

	void _end_customize_scenes() override;
	void _end_customize_resources() override;
};
