/**************************************************************************/
/*  godot_noa_script_strip.cpp                                            */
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

#include "godot_noa_script_strip.h"

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "core/object/script_language.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_preset.h"
#include "editor/file_system/editor_file_system.h"

static bool _is_ident_char(char32_t p_c) {
	return (p_c >= 'a' && p_c <= 'z') || (p_c >= 'A' && p_c <= 'Z') || (p_c >= '0' && p_c <= '9') || p_c == '_';
}

static bool _is_path_end(char32_t p_c) {
	return p_c == '"' || p_c == '\'' || p_c == ' ' || p_c == '\t' || p_c == '\n' || p_c == '\r' || p_c == ')' || p_c == ',' || p_c == ']' || p_c == '}' || p_c == ';' || p_c == '\\';
}

// Reads a text and notes everything in it that can name a script.
void GodotNoaScriptStrip::_scan_text(const String &p_text, const HashMap<String, String> &p_classes, Scan &r_scan) {
	const char32_t *c = p_text.ptr();
	const int n = p_text.length();
	int i = 0;
	while (i < n) {
		if (!_is_ident_char(c[i])) {
			i++;
			continue;
		}
		int j = i;
		while (j < n && _is_ident_char(c[j])) {
			j++;
		}
		const int len = j - i;

		// "res://..." and "uid://...".
		if (len == 3 && j + 2 < n && c[j] == ':' && c[j + 1] == '/' && c[j + 2] == '/') {
			const bool is_res = c[i] == 'r' && c[i + 1] == 'e' && c[i + 2] == 's';
			const bool is_uid = c[i] == 'u' && c[i + 1] == 'i' && c[i + 2] == 'd';
			if (is_res || is_uid) {
				int k = j + 3;
				while (k < n && !_is_path_end(c[k])) {
					k++;
				}
				const String s = p_text.substr(i, k - i);
				if (is_res) {
					r_scan.paths.insert(s);
				} else {
					r_scan.uids.insert(s);
				}
				i = k;
				continue;
			}
		}

		const String token = p_text.substr(i, len);

		// "name.gd", for paths relative to the script that uses them.
		if (j + 2 < n && c[j] == '.' && c[j + 1] == 'g' && c[j + 2] == 'd' && (j + 3 >= n || !_is_ident_char(c[j + 3]))) {
			r_scan.gd_names.insert(token + ".gd");
		}

		if (p_classes.has(token)) {
			r_scan.classes.insert(token);
		}

		// load(x) with something other than a plain string: the target is only known while the game runs.
		if (token == "load" || token == "load_threaded_request") {
			int back = i - 1;
			while (back >= 0 && (c[back] == ' ' || c[back] == '\t')) {
				back--;
			}
			const bool is_definition = back >= 3 && c[back - 3] == 'f' && c[back - 2] == 'u' && c[back - 1] == 'n' && c[back] == 'c';
			int k = j;
			while (k < n && (c[k] == ' ' || c[k] == '\t')) {
				k++;
			}
			if (!is_definition && k < n && c[k] == '(') {
				k++;
				while (k < n && (c[k] == ' ' || c[k] == '\t')) {
					k++;
				}
				if (k < n && c[k] != '"' && c[k] != '\'' && c[k] != ')') {
					r_scan.dynamic_load = true;
				}
			}
		}
		i = j;
	}
}

GodotNoaScriptStrip::Result GodotNoaScriptStrip::analyze(const Input &p_input) {
	Result result;

	HashSet<String> script_set;
	HashMap<String, Vector<String>> scripts_by_name;
	for (const String &path : p_input.scripts) {
		script_set.insert(path);
		scripts_by_name[path.get_file()].push_back(path);
	}

	Vector<String> queue;
	Vector<String> prefixes;
	bool names_project_root = false;

	auto mark = [&](const String &p_path) {
		if (script_set.has(p_path) && !result.kept.has(p_path)) {
			result.kept.insert(p_path);
			queue.push_back(p_path);
		}
	};

	auto handle_path = [&](const String &p_path) {
		if (p_path == "res://" || p_path == "res:///") {
			names_project_root = true;
			return;
		}
		if (script_set.has(p_path)) {
			mark(p_path);
		} else if (p_path.ends_with("/") || p_input.existing_paths.has(p_path + "/")) {
			// A folder: anything below it may be loaded.
			prefixes.push_back(p_path.ends_with("/") ? p_path : p_path + "/");
		} else if (!p_input.existing_paths.has(p_path)) {
			// Not a file of the project: the start of a path that is finished while the game runs.
			int cut = p_path.length();
			for (int i = 0; i < p_path.length(); i++) {
				const char32_t ch = p_path[i];
				if (ch == '%' || ch == '{' || ch == '$') {
					cut = i;
					break;
				}
			}
			const String prefix = p_path.substr(0, cut);
			if (prefix.length() > 6) {
				prefixes.push_back(prefix);
			}
		}
	};

	auto handle_scan = [&](const Scan &p_scan) {
		for (const String &p : p_scan.paths) {
			handle_path(p);
		}
		if (p_input.resolve_uid) {
			for (const String &u : p_scan.uids) {
				const String path = p_input.resolve_uid(u);
				if (!path.is_empty()) {
					mark(path);
				}
			}
		}
		for (const String &cn : p_scan.classes) {
			const HashMap<String, String>::ConstIterator it = p_input.class_to_path.find(cn);
			if (it) {
				mark(it->value);
			}
		}
		for (const String &g : p_scan.gd_names) {
			const HashMap<String, Vector<String>>::Iterator it = scripts_by_name.find(g);
			if (it) {
				for (const String &p : it->value) {
					mark(p);
				}
			}
		}
	};

	// Scripts the developer wants to keep.
	for (const String &pattern : p_input.keep_patterns) {
		for (const String &path : p_input.scripts) {
			if (path.match(pattern)) {
				mark(path);
			}
		}
	}

	// Everything exported that is not a script.
	for (const String &text : p_input.root_texts) {
		Scan scan;
		_scan_text(text, p_input.class_to_path, scan);
		handle_scan(scan);
	}
	for (const String &path : p_input.root_paths) {
		Scan scan;
		scan.paths.insert(path);
		handle_scan(scan);
	}

	// Follow scripts that are kept until nothing new turns up.
	while (true) {
		while (!queue.is_empty()) {
			const String path = queue[queue.size() - 1];
			queue.resize(queue.size() - 1);

			Scan scan;
			const HashMap<String, String>::ConstIterator src = p_input.script_sources.find(path);
			if (src) {
				_scan_text(src->value, p_input.class_to_path, scan);
			}
			handle_scan(scan);

			if (scan.dynamic_load) {
				String dir = path.get_base_dir();
				if (!dir.ends_with("/")) {
					dir += "/";
				}
				if (dir == "res://") {
					result.dynamic_load_notes.push_back(vformat("%s loads with a computed path; it is in the project root, so nothing extra was kept. Add the scripts it loads to \"Keep Scripts\".", path));
				} else {
					prefixes.push_back(dir);
					result.dynamic_load_notes.push_back(vformat("%s loads with a computed path; every script below %s was kept.", path, dir));
				}
			}
			if (scan.paths.has("res://") || scan.paths.has("res:///")) {
				result.root_scan_notes.push_back(path);
			}
		}

		bool added = false;
		for (const String &path : p_input.scripts) {
			if (result.kept.has(path)) {
				continue;
			}
			for (const String &prefix : prefixes) {
				if (path.begins_with(prefix)) {
					mark(path);
					added = true;
					break;
				}
			}
		}
		if (!added && queue.is_empty()) {
			break;
		}
	}

	for (const String &path : p_input.scripts) {
		if (!result.kept.has(path)) {
			result.stripped.insert(path);
		}
	}
	if (names_project_root && result.root_scan_notes.is_empty()) {
		result.root_scan_notes.push_back("(a scene, resource or setting)");
	}
	return result;
}

// -------------------------------------------------------------------------------------------------------------

static String _resolve_uid(const String &p_uid) {
	ResourceUID *uids = ResourceUID::get_singleton();
	const ResourceUID::ID id = uids->text_to_id(p_uid);
	if (id != ResourceUID::INVALID_ID && uids->has_id(id)) {
		return uids->get_id_path(id);
	}
	return String();
}

enum ReadKind {
	READ_OK,
	READ_RAW, // Unknown binary format: only the readable strings in it were scanned.
	READ_UNANALYSED, // Too large or unreadable: nothing could be scanned.
};

static bool _is_text_extension(const String &p_ext) {
	static const char *exts[] = { "gd", "godot", "tscn", "tres", "escn", "cfg", "json", "gdshader", "gdshaderinc", "shader", "gdextension", "theme", "txt", "csv", "xml", "ini", "gltf", "obj", "mtl", nullptr };
	for (int i = 0; exts[i]; i++) {
		if (p_ext == exts[i]) {
			return true;
		}
	}
	return false;
}

// The dependencies the resource loader reports, one per line: "uid://...::Type::res://path" is split into its parts.
static String _dependencies_text(const String &p_path) {
	List<String> deps;
	ResourceLoader::get_dependencies(p_path, &deps);
	String text;
	for (const String &dep : deps) {
		for (const String &part : dep.split("::")) {
			text += part + "\n";
		}
	}
	return text;
}

// Readable strings of a binary file, each in quotes on its own line.
static String _printable_strings(const Vector<uint8_t> &p_data) {
	String text;
	const uint8_t *d = p_data.ptr();
	const int64_t n = p_data.size();
	int64_t run_start = -1;
	for (int64_t i = 0; i <= n; i++) {
		const bool printable = i < n && ((d[i] >= 0x20 && d[i] < 0x7f) || d[i] == '\t');
		if (printable) {
			if (run_start < 0) {
				run_start = i;
			}
		} else if (run_start >= 0) {
			if (i - run_start >= 4) {
				String run;
				for (int64_t k = run_start; k < i; k++) {
					run += (d[k] == '"' || d[k] == '\'') ? char32_t('_') : char32_t(d[k]);
				}
				text += "\"" + run + "\"\n";
			}
			run_start = -1;
		}
	}
	return text;
}

// Everything in a file that can name another file, whatever its format:
// text files are read; for anything the resource loader knows (scenes, resources, imported assets, binary or
// text) its dependency list is added, and import settings too; other files are scanned for readable strings.
static String _read_file_text(const String &p_path, ReadKind &r_kind) {
	constexpr int64_t MAX_SIZE = 64 * 1024 * 1024;
	r_kind = READ_OK;
	const String ext = p_path.get_extension().to_lower();
	const bool is_text = _is_text_extension(ext);
	const bool has_import = FileAccess::exists(p_path + ".import");
	const bool is_resource = has_import || !ResourceLoader::get_resource_type(p_path).is_empty();

	String text;
	if (is_text) {
		Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
		if (f.is_null() || int64_t(f->get_length()) > MAX_SIZE) {
			r_kind = READ_UNANALYSED;
		} else {
			text = f->get_as_text();
		}
	}
	if (is_resource && ext != "gd") {
		text += "\n" + _dependencies_text(p_path);
	}
	if (!is_text && !is_resource) {
		Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
		if (f.is_null() || int64_t(f->get_length()) > MAX_SIZE) {
			r_kind = READ_UNANALYSED;
		} else {
			const Vector<uint8_t> data = f->get_buffer(f->get_length());
			bool has_nul = false;
			for (int64_t i = 0; i < MIN<int64_t>(data.size(), 4096); i++) {
				if (data[i] == 0) {
					has_nul = true;
					break;
				}
			}
			if (has_nul) {
				text = _printable_strings(data);
				r_kind = READ_RAW;
			} else {
				text = String::utf8((const char *)data.ptr(), data.size());
			}
		}
	}
	// Import settings can name other files (scripts, materials) as well.
	if (has_import) {
		text += "\n" + FileAccess::get_file_as_string(p_path + ".import");
	}
	return text;
}

static void _collect_files(EditorFileSystemDirectory *p_dir, Vector<String> &r_files, Vector<String> &r_dirs) {
	r_dirs.push_back(p_dir->get_path());
	for (int i = 0; i < p_dir->get_file_count(); i++) {
		r_files.push_back(p_dir->get_file_path(i));
	}
	for (int i = 0; i < p_dir->get_subdir_count(); i++) {
		_collect_files(p_dir->get_subdir(i), r_files, r_dirs);
	}
}

void GodotNoaScriptStripPlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_ENABLED), false));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, OPTION_KEEP, PROPERTY_HINT_MULTILINE_TEXT), ""));
}

void GodotNoaScriptStripPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	active = false;
	stripped.clear();

	const Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null() || !bool(preset->get(OPTION_ENABLED))) {
		return;
	}
	if (!EditorFileSystem::get_singleton()) {
		return;
	}

	Vector<String> files;
	Vector<String> dirs;
	_collect_files(EditorFileSystem::get_singleton()->get_filesystem(), files, dirs);

	Vector<String> raw_scanned;
	Vector<String> unanalysed;
	GodotNoaScriptStrip::Input input;
	input.resolve_uid = _resolve_uid;
	for (const String &d : dirs) {
		input.existing_paths.insert(d);
	}

	for (const String &path : files) {
		const String ext = path.get_extension().to_lower();
		if (ext == "gd") {
			input.scripts.push_back(path);
			input.script_sources[path] = FileAccess::get_file_as_string(path);
			continue;
		}
		input.existing_paths.insert(path);

		ReadKind kind;
		input.root_texts.push_back(_read_file_text(path, kind));
		if (kind == READ_RAW) {
			raw_scanned.push_back(path);
		} else if (kind == READ_UNANALYSED) {
			unanalysed.push_back(path);
		}
	}
	input.root_texts.push_back(FileAccess::get_file_as_string("res://project.godot"));

	LocalVector<StringName> classes;
	ScriptServer::get_global_class_list(classes);
	for (const StringName &cn : classes) {
		const String path = ScriptServer::get_global_class_path(cn);
		if (path.ends_with(".gd")) {
			input.class_to_path[String(cn)] = path;
		}
	}

	const String keep = String(preset->get(OPTION_KEEP)).replace(",", "\n");
	for (const String &line : keep.split("\n")) {
		const String pattern = line.strip_edges();
		if (!pattern.is_empty()) {
			input.keep_patterns.push_back(pattern);
		}
	}

	GodotNoaScriptStrip::Result result = GodotNoaScriptStrip::analyze(input);
	stripped = result.stripped;
	active = true;

	Ref<EditorExportPlatform> platform = get_export_platform();
	if (platform.is_null()) {
		return;
	}
	const String category = TTR("Strip Unused Scripts");

	if (!raw_scanned.is_empty()) {
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, category,
				vformat(TTR("%d files have no known format; only the readable strings in them were checked for script paths: %s"), raw_scanned.size(), String(", ").join(raw_scanned.slice(0, 10))));
	}
	if (!unanalysed.is_empty()) {
		// A file could not be read, so a script that only it names could be wrongly left out. Leave nothing out.
		active = false;
		stripped.clear();
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, category,
				vformat(TTR("No script was left out: these files could not be analyzed (too large or unreadable): %s. Remove \"Strip Unused Scripts\" for this export or make the files smaller."), String(", ").join(unanalysed.slice(0, 10))));
		return;
	}

	uint64_t stripped_bytes = 0;
	Vector<String> stripped_list;
	for (const String &path : stripped) {
		stripped_bytes += input.script_sources[path].utf8().length();
		stripped_list.push_back(path);
	}
	stripped_list.sort();

	platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, category,
			vformat(TTR("Left out %d of %d scripts (%s of source) that nothing in the project uses. Project files are not changed."), stripped_list.size(), input.scripts.size(), String::humanize_size(stripped_bytes)));
	const int shown = MIN(stripped_list.size(), 40);
	for (int i = 0; i < shown; i++) {
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, category, vformat(TTR("Left out: %s"), stripped_list[i]));
	}
	if (stripped_list.size() > shown) {
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, category, vformat(TTR("...and %d more."), stripped_list.size() - shown));
	}
	for (const String &note : result.dynamic_load_notes) {
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, category, note);
	}
	if (!result.root_scan_notes.is_empty()) {
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, category,
				vformat(TTR("\"res://\" is named as a whole in: %s. If that code loads scripts by scanning the project, add them to \"Keep Scripts\"."), String(", ").join(result.root_scan_notes)));
	}
}

void GodotNoaScriptStripPlugin::_export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) {
	if (active && stripped.has(p_path)) {
		skip();
	}
}

void GodotNoaScriptStripPlugin::_export_end() {
	active = false;
	stripped.clear();
}
