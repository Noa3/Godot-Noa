/**************************************************************************/
/*  godot_noa_strip_unused.cpp                                            */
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

#include "godot_noa_strip_unused.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "core/io/xml_parser.h"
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

static void _scan_literal(const String &p_literal, HashSet<String> &r_paths, HashSet<String> &r_uids, HashSet<String> &r_strings) {
	bool found = false;
	for (const char *scheme : { "res://", "uid://" }) {
		int from = 0;
		while (true) {
			const int at = p_literal.find(scheme, from);
			if (at < 0) {
				break;
			}
			int end = at;
			while (end < p_literal.length() && !_is_path_end(p_literal[end])) {
				end++;
			}
			(scheme[0] == 'r' ? r_paths : r_uids).insert(p_literal.substr(at, end - at));
			found = true;
			from = end;
		}
	}
	if (!found) {
		r_strings.insert(p_literal);
	}
}

// True when the argument of load() that starts at p_from is a variable or a member of one ("path", "items[i].path"), and
// the variable is not a parameter of the function around p_call: then its value is written down somewhere as text, in this
// project, and that text is already followed. A parameter takes whatever the caller builds, so it stays "computed".
static bool _is_variable_argument(const String &p_text, int p_from, int p_call) {
	const char32_t *c = p_text.ptr();
	const int n = p_text.length();
	int k = p_from;
	int first_end = -1;
	int depth = 0;
	while (k < n) {
		const char32_t ch = c[k];
		if (ch == '[') {
			depth++;
			if (first_end < 0) {
				first_end = k;
			}
		} else if (ch == ']') {
			depth--;
			if (depth < 0) {
				return false;
			}
		} else if (ch == ')') {
			break;
		} else if (ch == '.') {
			if (first_end < 0) {
				first_end = k;
			}
		} else if (ch == '\n' || ch == '\r' || ch == ',') {
			return false; // More than one argument, or a call that goes on in the next line: leave it to the cautious rule.
		} else if (!_is_ident_char(ch) && ch != ' ' && ch != '\t' && ch != '^') {
			return false; // A call, an operator, a string: computed.
		}
		k++;
	}
	if (k >= n || depth != 0) {
		return false;
	}
	if (first_end < 0) {
		first_end = k;
	}
	String name = p_text.substr(p_from, first_end - p_from).strip_edges();
	if (name.is_empty() || name == "self") {
		return false;
	}

	// The function around the call: the last line before it that starts with "func" (after tabs, spaces, "static").
	int line_start = p_call;
	while (line_start > 0) {
		// Find the start of the current line, then test it.
		while (line_start > 0 && c[line_start - 1] != '\n') {
			line_start--;
		}
		int q = line_start;
		while (q < n && (c[q] == ' ' || c[q] == '\t')) {
			q++;
		}
		if (p_text.substr(q, 7) == "static ") {
			q += 7;
		}
		if (p_text.substr(q, 5) == "func ") {
			int open = p_text.find("(", q);
			int close = open >= 0 ? p_text.find(")", open) : -1;
			if (open < 0 || close < 0) {
				return false;
			}
			const Vector<String> params = p_text.substr(open + 1, close - open - 1).split(",");
			for (const String &param : params) {
				String pn = param.strip_edges();
				int cut = pn.length();
				for (int i = 0; i < pn.length(); i++) {
					if (!_is_ident_char(pn[i])) {
						cut = i;
						break;
					}
				}
				if (pn.substr(0, cut) == name) {
					return false;
				}
			}
			return true;
		}
		if (line_start == 0) {
			break;
		}
		line_start--; // Step into the previous line.
	}
	return true; // Outside of any function (a member initializer): not a parameter.
}

// True when the text just before p_at is p_suffix ("GD." before the name of a call).
static bool _ends_with_at(const String &p_text, int p_at, const char *p_suffix) {
	const int len = strlen(p_suffix);
	return p_at >= len && p_text.substr(p_at - len, len) == p_suffix;
}

// Reads a text and notes everything in it that can name another file.
void GodotNoaStripUnused::_scan_text(const String &p_text, const HashMap<String, String> &p_classes, Scan &r_scan) {
	const char32_t *c = p_text.ptr();
	const int n = p_text.length();
	int i = 0;
	while (i < n) {
		const char32_t ch = c[i];

		// String literals: paths, uids, and other strings that can be a file name or a part of a path.
		if (ch == '"' || ch == '\'') {
			int k = i + 1;
			while (k < n && c[k] != ch && c[k] != '\n' && c[k] != '\r') {
				if (c[k] == '\\' && k + 1 < n) {
					k++;
				}
				k++;
			}
			const int len = MIN(k, n) - i - 1;
			if (len > 0 && len <= 400) {
				_scan_literal(p_text.substr(i + 1, len), r_scan.paths, r_scan.uids, r_scan.strings);
			}
			i = (k < n && c[k] == ch) ? k + 1 : k;
			continue;
		}

		if (!_is_ident_char(ch)) {
			i++;
			continue;
		}
		int j = i;
		while (j < n && _is_ident_char(c[j])) {
			j++;
		}
		const int len = j - i;

		// res:// and uid:// outside of quotes (dependency lists of binary resources).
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
		if (p_classes.has(token)) {
			r_scan.classes.insert(token);
		}
		if (token == "DirAccess" || token == "list_dir_begin" || token == "get_files_at" || token == "list_directory" || token == "HTTPRequest") {
			r_scan.lists_files = true;
		}

		// load(x) with something other than a plain string: the target is only known while the game runs.
		// C# spells it GD.Load<T>(x), ResourceLoader.Load(x) or ResourceLoader.LoadThreadedRequest(x).
		const bool is_cs_load = (token == "Load" && (_ends_with_at(p_text, i, "GD.") || _ends_with_at(p_text, i, "ResourceLoader."))) || (token == "LoadThreadedRequest" && _ends_with_at(p_text, i, "ResourceLoader."));
		if (token == "load" || token == "load_threaded_request" || is_cs_load) {
			int back = i - 1;
			while (back >= 0 && (c[back] == ' ' || c[back] == '\t')) {
				back--;
			}
			const bool is_definition = !is_cs_load && back >= 3 && c[back - 3] == 'f' && c[back - 2] == 'u' && c[back - 1] == 'n' && c[back] == 'c';
			int k = j;
			if (is_cs_load && k < n && c[k] == '<') {
				// The generic argument: Load<PackedScene>(...).
				int depth = 0;
				while (k < n && c[k] != '\n' && c[k] != '(') {
					if (c[k] == '<') {
						depth++;
					} else if (c[k] == '>' && --depth == 0) {
						k++;
						break;
					}
					k++;
				}
			}
			while (k < n && (c[k] == ' ' || c[k] == '\t')) {
				k++;
			}
			if (!is_definition && k < n && c[k] == '(') {
				k++;
				while (k < n && (c[k] == ' ' || c[k] == '\t')) {
					k++;
				}
				if (is_cs_load) {
					// Verbatim and interpolated strings (@"...", $"...", $@"...") are string literals as well.
					while (k < n && (c[k] == '@' || c[k] == '$')) {
						k++;
					}
				}
				if (k < n && c[k] != '"' && c[k] != '\'' && c[k] != ')') {
					if (_is_variable_argument(p_text, k, i)) {
						r_scan.variable_load = true;
					} else {
						r_scan.dynamic_load = true;
					}
				}
			}
		}
		i = j;
	}
}

namespace {
struct NameEntry {
	String name;
	String path;
	bool operator<(const NameEntry &p_other) const { return name < p_other.name; }
};
} //namespace

GodotNoaStripUnused::Result GodotNoaStripUnused::analyze(const Input &p_input) {
	Result result;

	HashSet<String> script_set;
	HashSet<String> node_set;
	Vector<String> all_nodes;
	Vector<NameEntry> names;
	for (const String &path : p_input.scripts) {
		script_set.insert(path);
		node_set.insert(path);
		all_nodes.push_back(path);
	}
	for (const String &path : p_input.files) {
		node_set.insert(path);
		all_nodes.push_back(path);
	}
	for (const String &path : all_nodes) {
		NameEntry entry;
		entry.name = path.get_file();
		entry.path = path;
		names.push_back(entry);
	}
	names.sort();

	Vector<String> queue;
	HashSet<String> visited;
	Vector<String> prefixes;
	HashSet<String> handled_strings;

	auto mark = [&](const String &p_path) {
		if (node_set.has(p_path) && !result.kept.has(p_path)) {
			result.kept.insert(p_path);
			queue.push_back(p_path);
		}
	};

	auto handle_path = [&](const String &p_path) {
		if (p_path == "res://" || p_path == "res:///") {
			return;
		}
		if (node_set.has(p_path)) {
			mark(p_path);
		} else if (p_path.ends_with("/") || p_input.dirs.has(p_path + "/")) {
			// A folder: anything below it may be loaded.
			prefixes.push_back(p_path.ends_with("/") ? p_path : p_path + "/");
		} else {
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

	// A string that is not a res:// path: a relative path, a file name, or the beginning of one.
	auto handle_string = [&](const String &p_string) {
		if (handled_strings.has(p_string)) {
			return;
		}
		handled_strings.insert(p_string);

		int cut = p_string.length();
		for (int i = 0; i < p_string.length(); i++) {
			const char32_t ch = p_string[i];
			if (ch == '%' || ch == '{' || ch == '$') {
				cut = i;
				break;
			}
		}
		String head = p_string.substr(0, cut);
		while (head.begins_with("./") || head.begins_with("../") || head.begins_with("/")) {
			head = head.substr(head.begins_with("../") ? 3 : (head.begins_with("./") ? 2 : 1));
		}
		if (head.length() < 4) {
			return;
		}
		if (head.contains("/")) {
			const String needle = "/" + head;
			for (const String &path : all_nodes) {
				if (path.contains(needle)) {
					mark(path);
				}
			}
		} else {
			// Binary search for the first file name that is not smaller than the string, then take all that start with it.
			int lo = 0;
			int hi = names.size();
			while (lo < hi) {
				const int mid = (lo + hi) / 2;
				if (names[mid].name < head) {
					lo = mid + 1;
				} else {
					hi = mid;
				}
			}
			for (int i = lo; i < names.size() && names[i].name.begins_with(head); i++) {
				mark(names[i].path);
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
		for (const String &s : p_scan.strings) {
			handle_string(s);
		}
	};

	// What is needed whatever the analysis finds.
	if (!p_input.strip_scripts) {
		for (const String &path : p_input.scripts) {
			mark(path);
		}
	}
	if (!p_input.strip_files) {
		for (const String &path : p_input.files) {
			mark(path);
		}
	}
	for (const String &path : p_input.root_paths) {
		if (node_set.has(path)) {
			mark(path);
		} else {
			queue.push_back(path);
		}
	}
	for (const String &pattern : p_input.keep_patterns) {
		for (const String &path : all_nodes) {
			if (path.match(pattern)) {
				mark(path);
			}
		}
	}

	// A script that loads with a path nobody can know: all that is near it stays (or, in the project root, only a note).
	bool lists_files = false;
	Vector<String> variable_loaders;
	auto escalate = [&](const String &p_script) {
		result.unknown_targets = true;
		String dir = p_script.get_base_dir();
		if (!dir.ends_with("/")) {
			dir += "/";
		}
		if (dir == "res://") {
			result.dynamic_load_notes.push_back(vformat("%s loads with a computed path; it is in the project root, so nothing extra was kept. Add what it loads to \"Keep Files\".", p_script));
		} else {
			prefixes.push_back(dir);
			result.dynamic_load_notes.push_back(vformat("%s loads with a computed path; every script and file below %s was kept.", p_script, dir));
		}
	};

	// Follow what is kept until nothing new turns up.
	while (true) {
		while (!queue.is_empty()) {
			const String path = queue[queue.size() - 1];
			queue.resize(queue.size() - 1);
			if (visited.has(path)) {
				continue;
			}
			visited.insert(path);

			Scan scan;
			if (p_input.read_text) {
				Input::ReadKind kind = Input::READ_OK;
				_scan_text(p_input.read_text(path, kind), p_input.class_to_path, scan);
				if (kind == Input::READ_RAW) {
					result.raw_scanned.push_back(path);
				} else if (kind == Input::READ_UNANALYZED) {
					result.unanalyzed.push_back(path);
				}
			}
			handle_scan(scan);

			if (script_set.has(path) || path.get_extension().to_lower() == "cs") {
				if (scan.lists_files && !lists_files) {
					// Code that lists folders can make paths that are written nowhere: a path in a variable is no longer safe.
					lists_files = true;
					for (const String &loader : variable_loaders) {
						escalate(loader);
					}
					variable_loaders.clear();
				}
				if (scan.dynamic_load) {
					escalate(path);
				} else if (scan.variable_load) {
					if (lists_files) {
						escalate(path);
					} else {
						variable_loaders.push_back(path);
						result.variable_load_scripts.push_back(path);
					}
				}
				if (scan.paths.has("res://")) {
					result.unknown_targets = true;
					result.root_scan_notes.push_back(path);
				}
			}
		}

		bool added = false;
		for (const String &path : all_nodes) {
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

	if (p_input.strip_scripts) {
		for (const String &path : p_input.scripts) {
			if (!result.kept.has(path)) {
				result.stripped_scripts.insert(path);
			}
		}
	}
	if (p_input.strip_files) {
		for (const String &path : p_input.files) {
			if (!result.kept.has(path)) {
				result.stripped_files.insert(path);
			}
		}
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

static bool _is_text_extension(const String &p_ext) {
	static const char *exts[] = { "gd", "cs", "godot", "tscn", "tres", "escn", "cfg", "json", "gdshader", "gdshaderinc", "shader", "gdextension", "theme", "txt", "csv", "xml", "ini", "gltf", "obj", "mtl", nullptr };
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
static String _read_node_text(const String &p_path, GodotNoaStripUnused::Input::ReadKind &r_kind) {
	constexpr int64_t MAX_SIZE = 64 * 1024 * 1024;
	r_kind = GodotNoaStripUnused::Input::READ_OK;
	const String ext = p_path.get_extension().to_lower();
	const bool is_text = _is_text_extension(ext);
	const bool has_import = FileAccess::exists(p_path + ".import");
	const bool is_resource = has_import || !ResourceLoader::get_resource_type(p_path).is_empty();

	String text;
	if (is_text) {
		Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
		if (f.is_null() || int64_t(f->get_length()) > MAX_SIZE) {
			r_kind = GodotNoaStripUnused::Input::READ_UNANALYZED;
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
			r_kind = GodotNoaStripUnused::Input::READ_UNANALYZED;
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
				r_kind = GodotNoaStripUnused::Input::READ_RAW;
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

String GodotNoaStripUnused::read_file_text(const String &p_path, Input::ReadKind &r_kind) {
	return _read_node_text(p_path, r_kind);
}

String GodotNoaStripUnused::resolve_uid_path(const String &p_uid) {
	return _resolve_uid(p_uid);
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

static void _collect_unlisted_matches(const String &p_dir, const Vector<String> &p_patterns, const HashSet<String> &p_listed, Vector<String> &r_found) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		const String path = p_dir.path_join(name);
		if (da->current_is_dir()) {
			if (!name.begins_with(".")) {
				_collect_unlisted_matches(path, p_patterns, p_listed, r_found);
			}
		} else if (!p_listed.has(path)) {
			for (const String &pattern : p_patterns) {
				if (path.matchn(pattern) || path.trim_prefix("res://").matchn(pattern)) {
					r_found.push_back(path);
					break;
				}
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
}

static Vector<String> _split_patterns_strip(const String &p_text) {
	Vector<String> patterns;
	for (const String &line : p_text.replace(",", "\n").split("\n")) {
		const String pattern = line.strip_edges();
		if (!pattern.is_empty()) {
			patterns.push_back(pattern);
		}
	}
	return patterns;
}

// -------------------------------------------------------------------------------------------------------------
// Rules of a Unity project (copied into the project folder, see the Unity import): Unity always includes the folders
// "Resources" (assets loaded by name) and "StreamingAssets", and its linker keeps what link.xml, [Preserve],
// [RuntimeInitializeOnLoadMethod] and [assembly: AlwaysLinkAssembly] name. The same files stay here.

static bool _is_unity_project() {
	return FileAccess::exists("res://ProjectSettings/ProjectVersion.txt") || FileAccess::exists("res://ProjectSettings/ProjectSettings.asset");
}

static bool _in_unity_always_folder(const String &p_path) {
	return p_path.contains("/Resources/") || p_path.contains("/StreamingAssets/");
}

static void _collect_script_files(const String &p_dir, Vector<String> &r_found) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		const String path = p_dir.path_join(name);
		if (da->current_is_dir()) {
			if (!name.begins_with(".")) {
				_collect_script_files(path, r_found);
			}
		} else if (name.ends_with(".cs") || name.ends_with(".gd") || name.ends_with(".asmdef")) {
			r_found.push_back(path);
		}
		name = da->get_next();
	}
	da->list_dir_end();
}

// The first identifier after each of the given keywords ("class Foo", "struct Bar : Base").
static void _declared_names(const String &p_text, const char *const *p_keywords, HashSet<String> &r_names) {
	for (int k = 0; p_keywords[k]; k++) {
		const String keyword = String(p_keywords[k]) + " ";
		int from = 0;
		while (true) {
			const int at = p_text.find(keyword, from);
			if (at < 0) {
				break;
			}
			from = at + keyword.length();
			if (at > 0 && _is_ident_char(p_text[at - 1])) {
				continue; // The end of a longer word, for example "subclass ".
			}
			int end = from;
			while (end < p_text.length() && _is_ident_char(p_text[end])) {
				end++;
			}
			if (end > from) {
				r_names.insert(p_text.substr(from, end - from));
			}
		}
	}
}

static bool _has_keep_attribute(const String &p_text) {
	int from = 0;
	while (true) {
		const int open = p_text.find("[", from);
		if (open < 0) {
			return false;
		}
		const int close = p_text.find("]", open);
		if (close < 0) {
			return false;
		}
		from = open + 1;
		if (close - open > 200) {
			continue;
		}
		const String inner = p_text.substr(open + 1, close - open - 1);
		for (const char *name : { "Preserve", "RuntimeInitializeOnLoadMethod", "AlwaysLinkAssembly" }) {
			const int at = inner.find(name);
			if (at < 0) {
				continue;
			}
			const bool starts = at == 0 || !_is_ident_char(inner[at - 1]);
			const int after = at + String(name).length();
			const bool ends = after >= inner.length() || !_is_ident_char(inner[after]);
			if (starts && ends) {
				return true;
			}
		}
	}
}

// Returns the files that a Unity project's linker settings keep: types and assemblies named in link.xml files,
// scripts with [Preserve] or [RuntimeInitializeOnLoadMethod] and assemblies with [assembly: AlwaysLinkAssembly].
// r_notes gets one line per link.xml entry that matched nothing in the project.
static void _collect_unity_linker_keeps(const Vector<String> &p_files, HashSet<String> &r_keep, Vector<String> &r_notes) {
	Vector<String> link_files;
	for (const String &f : p_files) {
		if (f.get_file() == "link.xml") {
			link_files.push_back(f);
		}
	}
	Vector<String> scripts;
	_collect_script_files("res://", scripts);

	// Which assembly a script belongs to: the nearest folder with an .asmdef, otherwise the default one.
	HashMap<String, String> asmdef_dirs; // folder (with trailing slash) -> assembly name
	for (const String &f : scripts) {
		if (f.ends_with(".asmdef")) {
			Ref<JSON> json;
			json.instantiate();
			if (json->parse(FileAccess::get_file_as_string(f)) == OK && json->get_data().get_type() == Variant::DICTIONARY) {
				const Dictionary d = json->get_data();
				if (d.has("name")) {
					asmdef_dirs[f.get_base_dir() + "/"] = String(d["name"]);
				}
			}
		}
	}
	auto assembly_of = [&](const String &p_script) {
		String dir = p_script.get_base_dir();
		while (dir.length() >= 6) {
			const String key = dir + "/";
			if (asmdef_dirs.has(key)) {
				return asmdef_dirs[key];
			}
			if (dir == "res://") {
				break;
			}
			dir = dir.get_base_dir();
		}
		return String("Assembly-CSharp");
	};

	static const char *const type_keywords[] = { "class", "struct", "interface", "enum", "class_name", nullptr };
	static const char *const namespace_keywords[] = { "namespace", nullptr };
	HashMap<String, Vector<String>> by_type;
	HashMap<String, Vector<String>> by_namespace;
	HashMap<String, Vector<String>> by_assembly;
	for (const String &f : scripts) {
		if (f.ends_with(".asmdef")) {
			continue;
		}
		const String text = FileAccess::get_file_as_string(f);
		if (f.ends_with(".cs") && _has_keep_attribute(text)) {
			r_keep.insert(f);
		}
		by_assembly[assembly_of(f)].push_back(f);
		if (link_files.is_empty()) {
			continue;
		}
		HashSet<String> names;
		_declared_names(text, type_keywords, names);
		for (const String &n : names) {
			by_type[n].push_back(f);
		}
		HashSet<String> namespaces;
		_declared_names(text, namespace_keywords, namespaces);
		for (const String &n : namespaces) {
			by_namespace[n].push_back(f);
		}
	}

	auto keep_all = [&](const Vector<String> &p_list) {
		for (const String &f : p_list) {
			r_keep.insert(f);
		}
	};
	for (const String &link : link_files) {
		Ref<XMLParser> xml;
		xml.instantiate();
		if (xml->open(link) != OK) {
			continue;
		}
		String assembly;
		bool assembly_all = false;
		while (xml->read() == OK) {
			const XMLParser::NodeType type = xml->get_node_type();
			if (type == XMLParser::NODE_ELEMENT_END && xml->get_node_name() == "assembly") {
				assembly = String();
				assembly_all = false;
				continue;
			}
			if (type != XMLParser::NODE_ELEMENT) {
				continue;
			}
			const String element = xml->get_node_name();
			const String fullname = xml->get_named_attribute_value_safe("fullname");
			const String preserve = xml->get_named_attribute_value_safe("preserve");
			if (element == "assembly") {
				assembly = fullname;
				// An assembly without a preserve value, but with types inside, keeps just those types.
				assembly_all = preserve == "all" || (preserve.is_empty() && xml->is_empty());
				if (assembly_all && by_assembly.has(assembly)) {
					keep_all(by_assembly[assembly]);
				} else if (assembly_all) {
					r_notes.push_back(vformat("link.xml: assembly \"%s\" is not in the project (%s)", assembly, link));
				}
			} else if (element == "type" && !fullname.is_empty()) {
				// "Ns.Outer/Nested" and "List`1": the simple name of the outermost type.
				String simple = fullname.get_slice("/", 0);
				simple = simple.get_slice("`", 0);
				simple = simple.get_slice(".", simple.get_slice_count(".") - 1);
				if (by_type.has(simple)) {
					keep_all(by_type[simple]);
				} else if (!assembly_all) {
					r_notes.push_back(vformat("link.xml: type \"%s\" is not declared in a script of the project (%s)", fullname, link));
				}
			} else if (element == "namespace" && !fullname.is_empty()) {
				if (by_namespace.has(fullname)) {
					keep_all(by_namespace[fullname]);
				}
			}
		}
	}
}

void GodotNoaStripUnusedPlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_SCRIPTS), false));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, OPTION_FILES, PROPERTY_HINT_ENUM, "Off,Report Only,Leave Out"), FILES_LEAVE_OUT));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_FORCE), false));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, OPTION_KEEP, PROPERTY_HINT_MULTILINE_TEXT), ""));
}

void GodotNoaStripUnusedPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	leave_out_scripts = false;
	leave_out_files = false;
	stripped.clear();

	const Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null() || !EditorFileSystem::get_singleton()) {
		return;
	}
	const bool strip_scripts = bool(preset->get(OPTION_SCRIPTS));
	const int files_mode = int(preset->get(OPTION_FILES));
	if (!strip_scripts && files_mode == FILES_OFF) {
		return;
	}

	Vector<String> files;
	Vector<String> dirs;
	_collect_files(EditorFileSystem::get_singleton()->get_filesystem(), files, dirs);

	GodotNoaStripUnused::Input input;
	input.read_text = _read_node_text;
	input.resolve_uid = _resolve_uid;
	input.strip_scripts = strip_scripts;
	input.strip_files = files_mode != FILES_OFF;
	for (const String &d : dirs) {
		input.dirs.insert(d);
	}

	// Always needed: project settings, GDExtensions (the GDExtension export plugin handles those), addons, the
	// default bus layout (loaded without being named), and whatever the preset includes by pattern.
	input.root_paths.push_back("res://project.godot");
	const Vector<String> include_patterns = _split_patterns_strip(preset->get_include_filter());
	// Files that the engine or one of its modules loads by a fixed name (or a name from a project setting), which no
	// file of the project names: the content groups (their files are only reached by address when the game runs) and
	// the server runtime's config file.
	HashSet<String> engine_loaded;
	engine_loaded.insert("res://default_bus_layout.tres");
	engine_loaded.insert("res://export_presets.cfg");
	engine_loaded.insert("res://override.cfg");
	engine_loaded.insert("res://server.cfg");
	engine_loaded.insert("res://content_groups.tres");
	if (ProjectSettings::get_singleton()->has_setting("godot_noa/content_packs/groups_file")) {
		const String groups_file = ProjectSettings::get_singleton()->get_setting("godot_noa/content_packs/groups_file");
		if (!groups_file.is_empty()) {
			engine_loaded.insert(groups_file.begins_with("res://") ? groups_file : "res://" + groups_file);
		}
	}
	// A project copied from Unity: what Unity's build and linker always keep stays (see above).
	const bool unity_project = _is_unity_project();
	HashSet<String> unity_keep;
	Vector<String> unity_notes;
	if (unity_project) {
		_collect_unity_linker_keeps(files, unity_keep, unity_notes);
	}
	auto is_root = [&](const String &p_file) {
		if (p_file.begins_with("res://addons/") || engine_loaded.has(p_file) || p_file.get_extension().to_lower() == "gdextension") {
			return true;
		}
		if (unity_project && (_in_unity_always_folder(p_file) || unity_keep.has(p_file))) {
			return true;
		}
		// C# classes are not named by a path: a class that only another class uses (new Spawner()) is in no scene. Every
		// C# file is compiled into the game, so every one is read for the paths it names. (In a Unity project the
		// Unity rules above decide, as before.)
		if (!unity_project && p_file.get_extension().to_lower() == "cs") {
			return true;
		}
		for (const String &pattern : include_patterns) {
			if (p_file.matchn(pattern) || p_file.trim_prefix("res://").matchn(pattern)) {
				return true;
			}
		}
		return false;
	};

	// Files in formats the editor does not list (for example .bin) are exported only when the include filter
	// names them. They are roots as well, and what they refer to has to stay.
	if (!include_patterns.is_empty()) {
		HashSet<String> listed;
		for (const String &f : files) {
			listed.insert(f);
		}
		Vector<String> unlisted;
		_collect_unlisted_matches("res://", include_patterns, listed, unlisted);
		for (const String &f : unlisted) {
			files.push_back(f);
		}
	}

	// Scripts that the linker rules keep but the editor does not list (C# files in a build without .NET) are read too.
	{
		HashSet<String> listed;
		for (const String &f : files) {
			listed.insert(f);
		}
		for (const String &f : unity_keep) {
			if (!listed.has(f)) {
				files.push_back(f);
			}
		}
	}

	for (const String &path : files) {
		if (path.get_extension().to_lower() == "gd") {
			input.scripts.push_back(path);
		} else {
			input.files.push_back(path);
		}
		if (is_root(path)) {
			input.root_paths.push_back(path);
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
	input.keep_patterns = _split_patterns_strip(preset->get(OPTION_KEEP));

	const GodotNoaStripUnused::Result result = GodotNoaStripUnused::analyze(input);

	Ref<EditorExportPlatform> platform = get_export_platform();
	const String category = TTR("Strip Unused");
	auto message = [&](EditorExportPlatform::ExportMessageType p_type, const String &p_text) {
		if (platform.is_valid()) {
			platform->add_message(p_type, category, p_text);
		}
	};

	const bool force = bool(preset->get(OPTION_FORCE));
	const bool unreadable = !result.unanalyzed.is_empty() && !force;
	if (!result.raw_scanned.is_empty()) {
		message(EditorExportPlatform::EXPORT_MESSAGE_INFO,
				vformat(TTR("%d kept files have no known format; only the readable strings in them were checked for paths: %s"), result.raw_scanned.size(), String(", ").join(result.raw_scanned.slice(0, 10))));
	}
	if (!result.unanalyzed.is_empty()) {
		message(EditorExportPlatform::EXPORT_MESSAGE_WARNING,
				vformat(TTR("These files could not be analyzed (too large or unreadable), so what they refer to is unknown: %s. %s"), String(", ").join(result.unanalyzed.slice(0, 10)), force ? TTR("Left out anyway, because \"Strip Unused Files Force\" is ticked.") : TTR("Nothing is left out. Tick \"Strip Unused Files Force\" to leave things out anyway.")));
	}

	// Scripts.
	if (strip_scripts) {
		leave_out_scripts = !unreadable;
		for (const String &path : result.stripped_scripts) {
			if (leave_out_scripts) {
				stripped.insert(path);
			}
		}
		Vector<String> list;
		uint64_t bytes = 0;
		for (const String &path : result.stripped_scripts) {
			list.push_back(path);
			bytes += FileAccess::get_file_as_string(path).utf8().length();
		}
		list.sort();
		message(EditorExportPlatform::EXPORT_MESSAGE_INFO,
				vformat(leave_out_scripts ? TTR("Left out %d of %d scripts (%s of source) that nothing in the project uses. Project files are not changed.") : TTR("Report only: %d of %d scripts (%s of source) are not used by anything in the project. Nothing was left out."), list.size(), input.scripts.size(), String::humanize_size(bytes)));
		const int shown = MIN(list.size(), 40);
		for (int i = 0; i < shown; i++) {
			message(EditorExportPlatform::EXPORT_MESSAGE_INFO, vformat(leave_out_scripts ? TTR("Left out script: %s") : TTR("Unused script: %s"), list[i]));
		}
		if (list.size() > shown) {
			message(EditorExportPlatform::EXPORT_MESSAGE_INFO, vformat(TTR("...and %d more scripts."), list.size() - shown));
		}
	}

	// Other files.
	if (files_mode != FILES_OFF) {
		const bool downgraded = files_mode == FILES_LEAVE_OUT && ((result.unknown_targets && !force) || unreadable);
		leave_out_files = files_mode == FILES_LEAVE_OUT && !downgraded;
		if (downgraded) {
			message(EditorExportPlatform::EXPORT_MESSAGE_WARNING,
					TTR("Files are only reported, not left out: some code loads with a computed path, names the whole project, or a file could not be analyzed (see the warnings), so what is used cannot be known for sure. Check the list, add what is needed to \"Keep Files\", or tick \"Strip Unused Files Force\" to leave files out anyway."));
		}

		struct Entry {
			uint64_t size;
			String path;
			bool operator<(const Entry &p_other) const { return size > p_other.size; }
		};
		Vector<Entry> list;
		uint64_t bytes = 0;
		for (const String &path : result.stripped_files) {
			Entry entry;
			entry.path = path;
			Ref<FileAccess> f = FileAccess::open(path, FileAccess::READ);
			entry.size = f.is_valid() ? uint64_t(f->get_length()) : 0;
			bytes += entry.size;
			list.push_back(entry);
			if (leave_out_files) {
				stripped.insert(path);
			}
		}
		list.sort();
		message(EditorExportPlatform::EXPORT_MESSAGE_INFO,
				vformat(leave_out_files ? TTR("Left out %d of %d files (%s of source files) that nothing in the project uses. Project files are not changed.") : TTR("Report only: %d of %d files (%s of source files) are not used by anything in the project. Nothing was left out."), list.size(), input.files.size(), String::humanize_size(bytes)));
		const int shown = MIN(list.size(), 60);
		for (int i = 0; i < shown; i++) {
			message(EditorExportPlatform::EXPORT_MESSAGE_INFO, vformat(leave_out_files ? TTR("Left out file: %s (%s)") : TTR("Unused file: %s (%s)"), list[i].path, String::humanize_size(list[i].size)));
		}
		if (list.size() > shown) {
			message(EditorExportPlatform::EXPORT_MESSAGE_INFO, vformat(TTR("...and %d more files."), list.size() - shown));
		}
	}

	if (unity_project) {
		message(EditorExportPlatform::EXPORT_MESSAGE_INFO, vformat(TTR("Unity project: the folders \"Resources\" and \"StreamingAssets\" and %d scripts named by link.xml, [Preserve], [RuntimeInitializeOnLoadMethod] or AlwaysLinkAssembly are kept, as Unity does."), unity_keep.size()));
		for (const String &note : unity_notes) {
			message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, note);
		}
	}
	for (const String &note : result.dynamic_load_notes) {
		message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, note);
	}
	if (!result.variable_load_scripts.is_empty()) {
		message(EditorExportPlatform::EXPORT_MESSAGE_INFO, vformat(TTR("%d scripts load a path that is kept in a variable (%s). Every path that is written as text in the project is kept, so this does not stop \"Leave Out\". Paths that code builds from other data are not known: add them to \"Keep Files\"."), result.variable_load_scripts.size(), String(", ").join(result.variable_load_scripts)));
	}
	if (!result.root_scan_notes.is_empty()) {
		message(EditorExportPlatform::EXPORT_MESSAGE_WARNING,
				vformat(TTR("\"res://\" is named as a whole in: %s. If that code loads files by scanning the project, add them to \"Keep Files\"."), String(", ").join(result.root_scan_notes)));
	}
}

void GodotNoaStripUnusedPlugin::_export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) {
	if ((leave_out_scripts || leave_out_files) && stripped.has(p_path)) {
		skip();
	}
}

void GodotNoaStripUnusedPlugin::_export_end() {
	leave_out_scripts = false;
	leave_out_files = false;
	stripped.clear();
}
