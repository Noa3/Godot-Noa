/**************************************************************************/
/*  project_checker_project.cpp                                           */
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

#ifdef TOOLS_ENABLED

#include "project_checker.h"
#include "project_checker_context.h"

#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/io/resource_uid.h"
#include "core/object/script_language.h"
#include "core/string/translation_server.h"
#include "editor/export/godot_noa_strip_unused.h"

// -------------------------------------------------------------------------------------------------------------
// References

static bool _target_exists(ProjectChecker::Context &p_ctx, const String &p_path, const String &p_uid) {
	if (p_ctx.exists(p_path)) {
		return true;
	}
	// Godot finds a moved file by its unique id, so a stale path with a known id is not a problem.
	if (!p_uid.is_empty() && ResourceUID::get_singleton()) {
		const ResourceUID::ID id = ResourceUID::get_singleton()->text_to_id(p_uid);
		if (id != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(id)) {
			return p_ctx.exists(ResourceUID::get_singleton()->get_id_path(id));
		}
	}
	return false;
}

// Literal paths in preload("res://...") and load("res://..."). A path that is built with %, + or a variable is skipped.
static void _scan_script_paths(ProjectChecker::Context &p_ctx, const String &p_script, const String &p_text) {
	const Vector<String> lines = p_text.split("\n");
	for (int i = 0; i < lines.size(); i++) {
		const String code = ProjectCheckerUtil::strip_gdscript_line(lines[i], false);
		int from = 0;
		while (true) {
			const int start = code.find("\"res://", from);
			if (start < 0) {
				break;
			}
			const int end = code.find_char('"', start + 1);
			if (end < 0) {
				break;
			}
			from = end + 1;
			const String path = code.substr(start + 1, end - start - 1);
			// The call must be right before the string, and the string must be the whole argument.
			String before = code.substr(0, start).strip_edges();
			if (!before.ends_with("(")) {
				continue;
			}
			before = before.substr(0, before.length() - 1).strip_edges();
			const bool is_load = before.ends_with("preload") || before.ends_with("load");
			if (!is_load || before.ends_with("_threaded_request")) {
				continue;
			}
			const String after = code.substr(end + 1).strip_edges();
			if (!after.begins_with(")")) {
				continue;
			}
			if (path.contains("%") || path.contains("{") || path.contains("*") || path.ends_with("/")) {
				continue;
			}
			if (!p_ctx.exists(path)) {
				const bool is_preload = before.ends_with("preload");
				p_ctx.report("missing_reference", ProjectChecker::SEVERITY_ERROR, TTR("References"), p_script, i + 1,
						vformat(TTR("Missing file: %s"), path),
						is_preload ? TTR("preload() needs the file when the script is compiled, so this script fails to load. Restore the file or fix the path.") : TTR("load() fails at runtime when this line runs. Restore the file or fix the path."));
			}
		}
	}
}

void ProjectChecker::_check_references(Context &p_ctx) {
	const String category = TTR("References");
	for (const String &path : p_ctx.files) {
		const String ext = path.get_extension().to_lower();
		if (ext == "tscn" || ext == "tres") {
			const Vector<String> lines = p_ctx.read_text(path).split("\n");
			for (int i = 0; i < lines.size(); i++) {
				if (!lines[i].begins_with("[ext_resource")) {
					continue;
				}
				const String target = ProjectCheckerUtil::get_attribute(lines[i], "path");
				if (!target.begins_with("res://") || _target_exists(p_ctx, target, ProjectCheckerUtil::get_attribute(lines[i], "uid"))) {
					continue;
				}
				p_ctx.report("missing_reference", SEVERITY_ERROR, category, path, i + 1,
						vformat(TTR("Missing file: %s"), target),
						TTR("This scene or resource refers to a file that is not in the project. Godot prints an error when it loads and the part that needs the file is empty. Restore the file, or open the scene and replace the reference."));
			}
		}
	}
	for (const KeyValue<String, String> &kv : p_ctx.scripts) {
		_scan_script_paths(p_ctx, kv.key, kv.value);
	}

	// Main scene and autoloads, from project.godot.
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (cf->load(p_ctx.disk("res://project.godot")) != OK) {
		return;
	}
	const String main_scene = cf->get_value("application", "run/main_scene", "");
	if (main_scene.begins_with("res://") && !p_ctx.exists(main_scene)) {
		p_ctx.report("missing_reference", SEVERITY_ERROR, category, "res://project.godot", -1,
				vformat(TTR("The main scene does not exist: %s"), main_scene),
				TTR("The game has nothing to start with. Set an existing scene under Project Settings > Application > Run > Main Scene."));
	}
	if (cf->has_section("autoload")) {
		for (const String &key : cf->get_section_keys("autoload")) {
			String value = cf->get_value("autoload", key);
			value = value.trim_prefix("*");
			if (value.begins_with("res://") && !p_ctx.exists(value)) {
				p_ctx.report("missing_reference", SEVERITY_ERROR, category, "res://project.godot", -1,
						vformat(TTR("The autoload \"%s\" points to a missing file: %s"), key, value),
						TTR("The autoload is skipped with an error when the game starts, and everything that uses it fails. Remove it under Project Settings > Globals or restore the file."));
			}
		}
	}
}

// -------------------------------------------------------------------------------------------------------------
// Settings

void ProjectChecker::_check_settings(Context &p_ctx) {
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (cf->load(p_ctx.disk("res://project.godot")) != OK) {
		return;
	}
	int scene_count = 0;
	for (const String &path : p_ctx.files) {
		if (path.get_extension().to_lower() == "tscn" && !path.begins_with("res://addons/")) {
			scene_count++;
		}
	}

	const String main_scene = cf->get_value("application", "run/main_scene", "");
	if (main_scene.is_empty() && scene_count > 0) {
		p_ctx.report("no_main_scene", SEVERITY_WARNING, TTR("Settings"), "res://project.godot", -1,
				TTR("No main scene is set"),
				vformat(TTR("The project has %d scenes, but nothing says which one starts the game, so an exported game stops with an error right away. Set it under Project Settings > Application > Run > Main Scene."), scene_count));
	}

	const String renderer = cf->get_value("rendering", "renderer/rendering_method", "forward_plus");
	const bool has_code = !p_ctx.scripts.is_empty() || scene_count > 0;
	if (renderer == "forward_plus" && has_code && !p_ctx.has_3d && !p_ctx.maybe_3d) {
		p_ctx.report("renderer_2d_project", SEVERITY_INFO, TTR("Settings"), "res://project.godot", -1,
				TTR("This project has no 3D content but uses the Forward+ renderer"),
				TTR("Forward+ is made for large 3D scenes. A 2D game runs on more graphics cards, starts faster and uses less memory with the Compatibility or Mobile renderer (Project Settings > Rendering > Renderer). Check first that the 2D features you use are available there, which the documentation lists. Nothing was found that needs Forward+, but code that builds 3D content from a computed class name would not show up in this check."));
	}
}

// -------------------------------------------------------------------------------------------------------------
// Unused files

static String s_unused_root = "res://";

static String _unused_disk(const String &p_path) {
	if (s_unused_root == "res://" || !p_path.begins_with("res://")) {
		return p_path;
	}
	return s_unused_root.path_join(p_path.trim_prefix("res://"));
}

static String _unused_read(const String &p_path, GodotNoaStripUnused::Input::ReadKind &r_kind) {
	return GodotNoaStripUnused::read_file_text(_unused_disk(p_path), r_kind);
}

static bool _is_metadata_file(const String &p_path) {
	const String ext = p_path.get_extension().to_lower();
	if (ext == "import" || ext == "uid" || ext == "md" || ext == "gdignore" || ext == "license") {
		return true;
	}
	const String name = p_path.get_file().to_lower();
	return name.begins_with("license") || name.begins_with("readme") || name.begins_with("copying") || name == "project.godot" || name == "export_presets.cfg" || name == "override.cfg" || name == "default_bus_layout.tres";
}

void ProjectChecker::_check_unused(Context &p_ctx) {
	if (!p_ctx.enabled("unused_file")) {
		return;
	}
	s_unused_root = p_ctx.opts.root;

	GodotNoaStripUnused::Input input;
	input.read_text = _unused_read;
	input.resolve_uid = GodotNoaStripUnused::resolve_uid_path;
	input.strip_scripts = true;
	input.strip_files = true;
	input.dirs = p_ctx.dirs;
	input.root_paths.push_back("res://project.godot");

	for (const String &path : p_ctx.files) {
		const String ext = path.get_extension().to_lower();
		const bool root = path.begins_with("res://addons/") || path == "res://default_bus_layout.tres" || path == "res://export_presets.cfg" || path == "res://override.cfg" || ext == "gdextension";
		if (root) {
			input.root_paths.push_back(path);
		}
		if (_is_metadata_file(path)) {
			continue;
		}
		if (ext == "gd") {
			input.scripts.push_back(path);
		} else {
			input.files.push_back(path);
		}
	}

	LocalVector<StringName> classes;
	ScriptServer::get_global_class_list(classes);
	for (const StringName &cn : classes) {
		const String path = ScriptServer::get_global_class_path(cn);
		if (path.ends_with(".gd")) {
			input.class_to_path[String(cn)] = path;
		}
	}

	// Files that export presets include by pattern stay.
	Ref<ConfigFile> presets;
	presets.instantiate();
	if (presets->load(p_ctx.disk("res://export_presets.cfg")) == OK) {
		for (const String &section : presets->get_sections()) {
			if (!section.begins_with("preset.") || section.ends_with(".options")) {
				continue;
			}
			for (const String &pattern : String(presets->get_value(section, "include_filter", "")).split(",")) {
				const String p = pattern.strip_edges();
				if (!p.is_empty()) {
					input.keep_patterns.push_back(p);
				}
			}
		}
	}

	const GodotNoaStripUnused::Result result = GodotNoaStripUnused::analyze(input);

	Vector<String> unused;
	for (const String &p : result.stripped_scripts) {
		unused.push_back(p);
	}
	for (const String &p : result.stripped_files) {
		unused.push_back(p);
	}
	unused.sort();

	String uncertain;
	if (result.unknown_targets || !result.unanalyzed.is_empty()) {
		uncertain = " " + TTR("Careful: some code builds file names while the game runs, or a file could not be read, so this list may include files that are loaded that way.");
	}
	for (const String &path : unused) {
		p_ctx.report("unused_file", SEVERITY_INFO, TTR("Files"), path, -1,
				vformat(TTR("Nothing in the project uses this file (%s)"), ProjectCheckerUtil::human_size(p_ctx.sizes[path])),
				TTR("No scene, script, setting or other file refers to it, by path or by name. It still ends up in the exported game unless the export option \"Strip Unused Files\" is on, and it makes the project harder to read.") + uncertain,
				p_ctx.sizes[path]);
	}
}

#endif // TOOLS_ENABLED
