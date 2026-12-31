/**************************************************************************/
/*  project_checker.cpp                                                   */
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

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/object/class_db.h"
#include "core/string/translation_server.h"

namespace ProjectCheckerUtil {

String get_attribute(const String &p_line, const String &p_name) {
	const String needle = " " + p_name + "=\"";
	const int start = p_line.find(needle);
	if (start < 0) {
		return String();
	}
	const int value_start = start + needle.length();
	const int end = p_line.find_char('"', value_start);
	if (end < 0) {
		return String();
	}
	return p_line.substr(value_start, end - value_start);
}

bool is_image_extension(const String &p_ext) {
	return p_ext == "png" || p_ext == "jpg" || p_ext == "jpeg" || p_ext == "webp" || p_ext == "bmp" || p_ext == "tga";
}

String strip_gdscript_line(const String &p_line, bool p_blank_strings) {
	String out;
	char32_t quote = 0;
	for (int i = 0; i < p_line.length(); i++) {
		const char32_t c = p_line[i];
		if (quote) {
			if (c == '\\' && i + 1 < p_line.length()) {
				out += p_blank_strings ? String("  ") : p_line.substr(i, 2);
				i++;
				continue;
			}
			if (c == quote) {
				quote = 0;
				out += c;
			} else {
				out += p_blank_strings ? String(" ") : String::chr(c);
			}
			continue;
		}
		if (c == '#') {
			break;
		}
		if (c == '"' || c == '\'') {
			quote = c;
		}
		out += c;
	}
	return out;
}

String human_size(int64_t p_bytes) {
	return String::humanize_size(p_bytes);
}

} //namespace ProjectCheckerUtil

// -------------------------------------------------------------------------------------------------------------
// Context

String ProjectChecker::Context::disk(const String &p_path) const {
	if (opts.root == "res://" || !p_path.begins_with("res://")) {
		return p_path;
	}
	return opts.root.path_join(p_path.trim_prefix("res://"));
}

bool ProjectChecker::Context::exists(const String &p_path) const {
	return FileAccess::exists(disk(p_path));
}

String ProjectChecker::Context::read_text(const String &p_path, int64_t p_max_bytes) const {
	Ref<FileAccess> f = FileAccess::open(disk(p_path), FileAccess::READ);
	if (f.is_null() || int64_t(f->get_length()) > p_max_bytes) {
		return String();
	}
	return f->get_as_text();
}

void ProjectChecker::Context::step(const String &p_step, int p_index, int p_count) const {
	if (opts.progress) {
		opts.progress(p_step, p_index, p_count, opts.progress_userdata);
	}
}

static void _collect_dir(ProjectChecker::Context &p_ctx, const String &p_res_dir, int p_depth) {
	if (p_depth > 40) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(p_ctx.disk(p_res_dir));
	if (da.is_null()) {
		return;
	}
	p_ctx.dirs.insert(p_res_dir.ends_with("/") ? p_res_dir : p_res_dir + "/");
	Vector<String> subdirs;
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (!name.begins_with(".")) {
			if (da->current_is_dir()) {
				subdirs.push_back(name);
			} else {
				const String path = p_res_dir.path_join(name);
				p_ctx.files.push_back(path);
				Ref<FileAccess> f = FileAccess::open(p_ctx.disk(path), FileAccess::READ);
				p_ctx.sizes[path] = f.is_valid() ? int64_t(f->get_length()) : 0;
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
	subdirs.sort();
	for (const String &sub : subdirs) {
		const String sub_path = p_res_dir.path_join(sub);
		// Godot ignores folders with their own project and folders marked with .gdignore.
		if (FileAccess::exists(p_ctx.disk(sub_path.path_join("project.godot"))) || FileAccess::exists(p_ctx.disk(sub_path.path_join(".gdignore")))) {
			continue;
		}
		_collect_dir(p_ctx, sub_path, p_depth + 1);
	}
}

void ProjectChecker::Context::collect_files() {
	files.clear();
	sizes.clear();
	dirs.clear();
	_collect_dir(*this, "res://", 0);
	files.sort();
}

static bool _is_material_type(const String &p_type) {
	return p_type == "StandardMaterial3D" || p_type == "ORMMaterial3D" || p_type == "BaseMaterial3D";
}

// Finds "3D" at the end of a class name (Node3D, CharacterBody3D, ...).
static bool _mentions_3d_class(const String &p_text) {
	int from = 0;
	while (true) {
		const int pos = p_text.find("3D", from);
		if (pos < 0) {
			return false;
		}
		from = pos + 2;
		if (pos == 0 || !is_ascii_alphabet_char(p_text[pos - 1])) {
			continue;
		}
		if (from < p_text.length() && (is_ascii_alphanumeric_char(p_text[from]) || p_text[from] == '_')) {
			continue;
		}
		return true;
	}
}

void ProjectChecker::Context::scan_usage() {
	textures_in_3d.clear();
	textures_in_3d_with_mipmaps.clear();
	scripts.clear();
	has_3d = false;
	maybe_3d = false;

	for (const String &path : files) {
		const String ext = path.get_extension().to_lower();
		if (ext == "glb" || ext == "gltf" || ext == "obj" || ext == "fbx" || ext == "dae" || ext == "blend" || ext == "escn") {
			has_3d = true;
		}
		if (ext == "scn" || ext == "res") {
			maybe_3d = true; // Binary, not read.
		}
		if (ext == "gd") {
			if (sizes[path] <= 2 * 1024 * 1024) {
				const String text = read_text(path);
				if (_mentions_3d_class(text)) {
					has_3d = true;
				}
				scripts[path] = text;
			}
			continue;
		}
		if (ext != "tscn" && ext != "tres") {
			continue;
		}
		const String text = read_text(path);
		if (text.is_empty()) {
			maybe_3d = true;
			continue;
		}

		// ext_resource id -> path, for the ones that are textures.
		HashMap<String, String> texture_ids;
		String file_type;
		String section_type;
		bool in_material = false;
		HashSet<String> section_textures;
		int filter = 3; // BaseMaterial3D default: linear with mipmaps.

		auto flush = [&]() {
			if (in_material) {
				for (const String &tex : section_textures) {
					textures_in_3d.insert(tex);
					if (filter != 0 && filter != 1) {
						textures_in_3d_with_mipmaps.insert(tex);
					}
				}
			}
			in_material = false;
			section_textures.clear();
			filter = 3;
		};

		for (const String &raw : text.split("\n")) {
			const String line = raw.strip_edges();
			if (line.begins_with("[")) {
				flush();
				if (line.begins_with("[gd_resource")) {
					file_type = ProjectCheckerUtil::get_attribute(line, "type");
				} else if (line.begins_with("[ext_resource")) {
					const String type = ProjectCheckerUtil::get_attribute(line, "type");
					const String id = ProjectCheckerUtil::get_attribute(line, "id");
					const String res_path = ProjectCheckerUtil::get_attribute(line, "path");
					if (type.contains("Texture") && !id.is_empty()) {
						texture_ids[id] = res_path;
					}
				} else if (line.begins_with("[sub_resource") || line.begins_with("[resource]")) {
					section_type = line.begins_with("[resource]") ? file_type : ProjectCheckerUtil::get_attribute(line, "type");
					in_material = _is_material_type(section_type);
					if (section_type.ends_with("3D") || section_type.ends_with("Mesh")) {
						has_3d = true;
					}
				} else if (line.begins_with("[node")) {
					const String type = ProjectCheckerUtil::get_attribute(line, "type");
					if (type.ends_with("3D")) {
						has_3d = true;
					}
				}
				continue;
			}
			if (!in_material) {
				continue;
			}
			const int eq = line.find(" = ");
			if (eq < 0) {
				continue;
			}
			const String key = line.substr(0, eq);
			const String value = line.substr(eq + 3).strip_edges();
			if (key == "texture_filter") {
				filter = value.to_int();
			} else if (value.begins_with("ExtResource(")) {
				// ExtResource("1_abc") or ExtResource( "1" ): the id is between the quotes.
				const int q1 = value.find_char('"');
				const int q2 = q1 >= 0 ? value.find_char('"', q1 + 1) : -1;
				if (q1 >= 0 && q2 > q1) {
					const String id = value.substr(q1 + 1, q2 - q1 - 1);
					if (texture_ids.has(id)) {
						section_textures.insert(texture_ids[id]);
					}
				}
			}
		}
		flush();
	}
}

void ProjectChecker::Context::report(const String &p_check, Severity p_severity, const String &p_category, const String &p_path, int p_line, const String &p_title, const String &p_explanation, int64_t p_saves, const Fix &p_fix) {
	if (!enabled(p_check) || opts.ignored.has(p_check + "|" + p_path)) {
		return;
	}
	int &count = counts[p_check];
	count++;
	if (count > opts.max_per_check) {
		dropped[p_check]++;
		return;
	}
	Finding f;
	f.check = p_check;
	f.severity = p_severity;
	f.category = p_category;
	f.path = p_path;
	f.line = p_line;
	f.title = p_title;
	f.explanation = p_explanation;
	f.saves_bytes = p_saves;
	f.fix = p_fix;
	findings.push_back(f);
}

struct _FindingOrder {
	bool operator()(const ProjectChecker::Finding &p_a, const ProjectChecker::Finding &p_b) const {
		if (p_a.severity != p_b.severity) {
			return p_a.severity > p_b.severity;
		}
		if (p_a.category != p_b.category) {
			return p_a.category < p_b.category;
		}
		if (p_a.path != p_b.path) {
			return p_a.path < p_b.path;
		}
		return p_a.line < p_b.line;
	}
};

void ProjectChecker::Context::finish() {
	for (const KeyValue<String, int> &kv : dropped) {
		Finding f;
		f.check = kv.key;
		f.severity = SEVERITY_INFO;
		f.category = get_check_description(kv.key).get_slicec('|', 0);
		f.title = vformat(TTR("%d more findings of this kind are not shown."), kv.value);
		f.explanation = TTR("Fix the ones shown, or ignore this check, and run the checks again to see the rest.");
		findings.push_back(f);
	}
	findings.sort_custom<_FindingOrder>();
}

// -------------------------------------------------------------------------------------------------------------
// Public interface

// "Category|what the check looks for" for every check.
static const char *const CHECKS[][2] = {
	{ "texture_too_large", "Textures|A texture is larger than the limit in the project settings." },
	{ "texture_no_mipmaps", "Textures|A texture used in 3D has no mipmaps." },
	{ "texture_uncompressed", "Textures|A large texture used in 3D is not compressed for the graphics card." },
	{ "texture_streaming_candidates", "Textures|Many large 3D textures could use texture streaming to save graphics memory." },
	{ "audio_wav_large", "Audio|A large WAV file is imported without compression." },
	{ "audio_long_in_memory", "Audio|A long MP3 or Ogg track is imported In Memory instead of Streamed From Disk." },
	{ "duplicate_file", "Files|Several files have exactly the same content." },
	{ "unused_file", "Files|A file is not reachable from anything in the project." },
	{ "script_expensive_call", "Scripts|_process or _physics_process looks nodes up or loads files every frame." },
	{ "script_untyped_variables", "Scripts|_process or _physics_process uses untyped variables." },
	{ "missing_reference", "References|A scene, script or setting points to a file that does not exist." },
	{ "no_main_scene", "Settings|The project has scenes but no main scene." },
	{ "renderer_2d_project", "Settings|A project without any 3D content uses the Forward+ renderer." },
	{ "dx11_compat_missing", "Export|A Windows preset uses DirectX 11 Compatibility, but the project uses features the Compatibility renderer does not have." },
	{ "mobile_leaves_tile", "Mobile|A setting or material takes the Mobile renderer off its fast one-pass path (hint, not measured on a phone)." },
	{ "large_world_origin", "Scenes|A scene places 3D content so far from the origin that positions get coarse." },
	{ "class_name_collision", "Scripts|A script class_name or an autoload has the same name as a class that GodotN adds to Godot." },
	{ "console_mouse_input", "Console|A script reads the mouse (console checks)." },
	{ "console_keyboard_input", "Console|A script reads the keyboard (console checks)." },
	{ "console_quit_item", "Console|A script ends the game, which many console platforms do not want in a menu (console checks)." },
	{ "console_os_process", "Console|A script starts programs or opens the file manager or browser (console checks)." },
	{ "console_absolute_path", "Console|A script contains a file path of a PC (console checks)." },
	{ "console_write_res", "Console|A script writes into res:// (console checks)." },
	{ "console_no_suspend_handling", "Console|Nothing reacts to the game being suspended (console checks)." },
	{ "console_no_controller_loss", "Console|Nothing reacts to a controller being disconnected (console checks)." },
	{ "console_no_safe_area", "Console|Nothing uses a safe area (console checks)." },
	{ "console_online_permission", "Console|Online features are used without a permission check (console checks)." },
	{ "console_text_input", "Console|A scene has a text field that needs an on-screen keyboard (console checks)." },
	{ "console_gdextension", "Console|A GDExtension is loaded from a library file (console checks)." },
	{ "console_csharp", "Console|The project uses C# (console checks)." },
	{ "console_action_without_pad", "Console|An input action has no controller button (console checks)." },
	{ "console_window_stretch", "Console|The window stretch mode is off (console checks)." },
	{ nullptr, nullptr }
};

Vector<String> ProjectChecker::get_check_ids() {
	Vector<String> ids;
	for (int i = 0; CHECKS[i][0]; i++) {
		ids.push_back(CHECKS[i][0]);
	}
	return ids;
}

String ProjectChecker::get_check_description(const String &p_check) {
	for (int i = 0; CHECKS[i][0]; i++) {
		if (p_check == CHECKS[i][0]) {
			return CHECKS[i][1];
		}
	}
	return String();
}

void ProjectChecker::register_settings() {
	GLOBAL_DEF(PropertyInfo(Variant::INT, SETTING_MAX_TEXTURE_SIZE, PROPERTY_HINT_RANGE, "256,16384,1"), 4096);
	GLOBAL_DEF(PropertyInfo(Variant::PACKED_STRING_ARRAY, SETTING_DISABLED), PackedStringArray());
	GLOBAL_DEF(SETTING_CONSOLE, false);
	GLOBAL_DEF_INTERNAL(PropertyInfo(Variant::PACKED_STRING_ARRAY, SETTING_IGNORED), PackedStringArray());
}

ProjectChecker::Options ProjectChecker::options_from_project_settings() {
	Options o;
	o.max_texture_size = GLOBAL_GET(SETTING_MAX_TEXTURE_SIZE);
	o.console_checks = GLOBAL_GET(SETTING_CONSOLE);
	// Registered by the editor (Project > Tools > Convert 3D Textures to Streamed...), when that part is built in.
	o.offer_streaming_convert = ClassDB::class_exists("GodotNoaStreamingConvertDialog");
	for (const String &id : PackedStringArray(GLOBAL_GET(SETTING_DISABLED))) {
		o.disabled_checks.insert(id);
	}
	for (const String &entry : PackedStringArray(GLOBAL_GET(SETTING_IGNORED))) {
		o.ignored.insert(entry);
	}
	return o;
}

void ProjectChecker::ignore_finding(const Finding &p_finding) {
	PackedStringArray list = GLOBAL_GET(SETTING_IGNORED);
	const String entry = p_finding.check + "|" + p_finding.path;
	if (!list.has(entry)) {
		list.push_back(entry);
		ProjectSettings::get_singleton()->set_setting(SETTING_IGNORED, list);
		ProjectSettings::get_singleton()->save();
	}
}

Vector<ProjectChecker::Finding> ProjectChecker::run(const Options &p_options) {
	Context ctx;
	ctx.opts = p_options;

	ctx.step(TTR("Listing files"), 0, 10);
	ctx.collect_files();
	ctx.step(TTR("Reading scenes and scripts"), 1, 10);
	ctx.scan_usage();
	ctx.step(TTR("Checking textures"), 2, 10);
	_check_textures(ctx);
	ctx.step(TTR("Checking audio"), 3, 10);
	_check_audio(ctx);
	ctx.step(TTR("Checking scripts"), 4, 10);
	_check_scripts(ctx);
	ctx.step(TTR("Checking references"), 5, 10);
	_check_references(ctx);
	ctx.step(TTR("Checking project settings"), 6, 10);
	_check_settings(ctx);
	_check_large_world(ctx);
	_check_renderer_features(ctx);
	_check_class_names(ctx);
	ctx.step(TTR("Looking for duplicate files"), 7, 10);
	_check_duplicates(ctx);
	ctx.step(TTR("Looking for unused files"), 8, 10);
	_check_unused(ctx);
	if (ctx.opts.console_checks) {
		ctx.step(TTR("Checking console readiness"), 9, 10);
		_check_console(ctx);
	}

	ctx.finish();
	return ctx.findings;
}

// -------------------------------------------------------------------------------------------------------------
// Fixes

Error ProjectChecker::apply_fix(const Fix &p_fix, const String &p_root, String &r_previous_text) {
	ERR_FAIL_COND_V(!p_fix.is_valid(), ERR_INVALID_PARAMETER);
	Context ctx;
	ctx.opts.root = p_root;
	const String import_path = ctx.disk(p_fix.source_path + ".import");
	r_previous_text = FileAccess::get_file_as_string(import_path);
	if (r_previous_text.is_empty()) {
		return ERR_FILE_NOT_FOUND;
	}
	Ref<ConfigFile> cf;
	cf.instantiate();
	Error err = cf->load(import_path);
	if (err != OK) {
		return err;
	}
	cf->set_value("params", p_fix.key, p_fix.value);
	return cf->save(import_path);
}

Error ProjectChecker::restore_file(const String &p_path, const String &p_root, const String &p_text) {
	Context ctx;
	ctx.opts.root = p_root;
	Error err = OK;
	Ref<FileAccess> f = FileAccess::open(ctx.disk(p_path), FileAccess::WRITE, &err);
	if (f.is_null()) {
		return err;
	}
	f->store_string(p_text);
	return OK;
}

// -------------------------------------------------------------------------------------------------------------
// Reports

const char *ProjectChecker::severity_name(Severity p_severity) {
	switch (p_severity) {
		case SEVERITY_ERROR:
			return "error";
		case SEVERITY_WARNING:
			return "warning";
		default:
			return "info";
	}
}

int ProjectChecker::count_at_least(const Vector<Finding> &p_findings, Severity p_severity) {
	int n = 0;
	for (const Finding &f : p_findings) {
		if (f.severity >= p_severity) {
			n++;
		}
	}
	return n;
}

String ProjectChecker::to_text(const Vector<Finding> &p_findings) {
	String out;
	for (const Finding &f : p_findings) {
		String where = f.path;
		if (!where.is_empty() && f.line > 0) {
			where += ":" + itos(f.line);
		}
		out += vformat("[%s] %s%s (%s)\n", String(severity_name(f.severity)).to_upper(), where.is_empty() ? String() : where + ": ", f.title, f.check);
		if (!f.explanation.is_empty()) {
			out += "    " + f.explanation.replace("\n", "\n    ") + "\n";
		}
		if (f.fix.is_valid()) {
			out += "    Fix available in the editor: " + f.fix.label + "\n";
		}
	}
	return out;
}

String ProjectChecker::to_json(const Vector<Finding> &p_findings) {
	Array list;
	for (const Finding &f : p_findings) {
		Dictionary d;
		d["severity"] = severity_name(f.severity);
		d["check"] = f.check;
		d["category"] = f.category;
		d["path"] = f.path;
		d["line"] = f.line;
		d["title"] = f.title;
		d["explanation"] = f.explanation;
		d["saves_bytes"] = f.saves_bytes;
		d["fix"] = f.fix.label;
		list.push_back(d);
	}
	Dictionary root;
	root["findings"] = list;
	root["errors"] = count_at_least(p_findings, SEVERITY_ERROR);
	root["warnings"] = count_at_least(p_findings, SEVERITY_WARNING) - count_at_least(p_findings, SEVERITY_ERROR);
	return JSON::stringify(root, "\t");
}

#endif // TOOLS_ENABLED
