/**************************************************************************/
/*  unity_script_builder.cpp                                              */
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

#include "unity_script_builder.h"

#include "unity_import_report.h"
#include "unity_project.h"
#include "unity_script_stub.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/os/mutex.h"
#include "core/os/os.h"
#include "core/os/thread.h"
#include "core/string/print_string.h"
#include "core/string/regex.h"
#include "editor/editor_node.h"
#include "editor/gui/editor_background_tasks.h"
#include "editor/gui/editor_toaster.h"
#include "scene/gui/dialogs.h"
#include "servers/display/display_server.h"

namespace {

const char *PATCH_DIR = ".unity_patched";
const int MAX_PATCHED_LINES = 60;
// A big project (thousands of scripts) needs many rounds: every round removes the statements the compiler names.
const int MAX_ROUNDS = 200;
const double MAX_BLANK_SHARE = 0.4; // A script with more than this share of its code disabled is left out instead.

bool started = false;
Mutex result_mutex;
UnityScriptBuilder::Result last_result;

bool _is_syntax_code(const String &p_code) {
	static const char *codes[] = { "CS1002", "CS1003", "CS1513", "CS1514", "CS1519", "CS1022", "CS1031", "CS1026", "CS1525", "CS1597", "CS8124" };
	for (const char *c : codes) {
		if (p_code == c) {
			return true;
		}
	}
	return false;
}

String _read_text(const String &p_path) {
	String s = FileAccess::get_file_as_string(p_path);
	if (!s.is_empty() && s[0] == 0xFEFF) {
		s = s.substr(1);
	}
	return s;
}

void _list_scripts(const String &p_dir, const String &p_rel, Vector<String> &r_out) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	for (String f = da->get_next(); !f.is_empty(); f = da->get_next()) {
		if (f == "." || f == "..") {
			continue;
		}
		const String rel = p_rel.is_empty() ? f : p_rel + "/" + f;
		if (da->current_is_dir()) {
			// Unity's generated folders (Library holds cached copies of package sources) are not the project's scripts.
			if (f.begins_with(".") || f == "bin" || f == "obj" || rel == "addons/unity_compat" || (p_rel.is_empty() && (f == "Library" || f == "Temp" || f == "Logs" || f == "Builds" || f == "Build" || f == "UserSettings"))) {
				continue;
			}
			_list_scripts(p_dir.path_join(f), rel, r_out);
		} else if (f.get_extension().to_lower() == "cs") {
			r_out.push_back(rel);
		}
	}
	da->list_dir_end();
}

// Nearest .asmdef above a script (Unity assigns scripts to the assembly definition of their folder).
Dictionary _asmdef_for(const String &p_project, const String &p_rel) {
	String d = p_rel.get_base_dir();
	while (true) {
		const String abs = d.is_empty() ? p_project : p_project.path_join(d);
		Ref<DirAccess> da = DirAccess::open(abs);
		if (da.is_valid()) {
			for (const String &f : da->get_files()) {
				if (f.get_extension() == "asmdef") {
					Variant v = JSON::parse_string(_read_text(abs.path_join(f)));
					return v.get_type() == Variant::DICTIONARY ? Dictionary(v) : Dictionary();
				}
			}
		}
		if (d.is_empty()) {
			break;
		}
		d = d.get_base_dir();
	}
	return Dictionary();
}

// Scripts that are not part of a player build: Editor folders, editor-only or test assemblies, files that use the test framework.
HashMap<String, String> _editor_and_test_scripts(const String &p_project, const Vector<String> &p_scripts) {
	HashMap<String, String> found;
	for (const String &rel : p_scripts) {
		const Vector<String> parts = rel.split("/");
		bool editor_folder = false;
		for (int i = 0; i < parts.size() - 1; i++) {
			if (parts[i] == "Editor") {
				editor_folder = true;
			}
		}
		if (editor_folder) {
			found[rel] = "editor folder";
			continue;
		}
		const Dictionary asm_def = _asmdef_for(p_project, rel);
		if (!asm_def.is_empty()) {
			Array platforms = asm_def.get("includePlatforms", Array());
			String refs;
			for (const char *key : { "references", "precompiledReferences" }) {
				Array a = asm_def.get(key, Array());
				for (int i = 0; i < a.size(); i++) {
					refs += String(a[i]) + " ";
				}
			}
			Array optional = asm_def.get("optionalUnityReferences", Array());
			bool is_test = false;
			for (int i = 0; i < optional.size(); i++) {
				is_test = is_test || String(optional[i]) == "TestAssemblies";
			}
			const bool editor_only = platforms.size() == 1 && String(platforms[0]) == "Editor";
			if (editor_only || is_test || refs.contains("UnityEngine.TestRunner") || refs.contains("nunit.framework")) {
				found[rel] = "editor or test assembly";
				continue;
			}
		}
		const String text = _read_text(p_project.path_join(rel));
		if (UnityScriptBuilder::is_test_code(text)) {
			found[rel] = "test code";
		}
	}
	return found;
}

// Regular expressions are Objects: they are held here so they can be released before the engine shuts down.
Ref<RegEx> string_regex;
Ref<RegEx> error_regex;
Ref<RegEx> test_attribute_regex;
Ref<RegEx> nunit_using_regex;
Ref<RegEx> declaration_regex;

String _code_of(const String &p_line) {
	if (string_regex.is_null()) {
		string_regex = RegEx::create_from_string("@?\"(?:[^\"\\\\]|\\\\.)*\"|'(?:[^'\\\\]|\\\\.)*'");
	}
	String line = string_regex->sub(p_line, "\"\"", true);
	const int c = line.find("//");
	return c >= 0 ? line.left(c) : line;
}

struct CompileError {
	int line = 0;
	String code;
	String message;
};

// {script path: errors} for scripts of the project; copies in the overlay folder map back to the original.
HashMap<String, Vector<CompileError>> _file_errors(const String &p_output, const String &p_project) {
	if (error_regex.is_null()) {
		error_regex = RegEx::create_from_string("^(.+?\\.cs)\\((\\d+),(\\d+)\\): error (CS\\d+): (.*?)(?: \\[.*\\])?$");
	}
	Ref<RegEx> re = error_regex;
	HashMap<String, Vector<CompileError>> found;
	for (const String &raw : p_output.split("\n")) {
		Ref<RegExMatch> m = re->search(raw.strip_edges());
		if (m.is_null()) {
			continue;
		}
		String path = m->get_string(1).replace("\\", "/");
		const String proj = p_project.simplify_path();
		if (path.begins_with(proj + "/")) {
			path = path.substr(proj.length() + 1);
		}
		if (path.begins_with(String(PATCH_DIR) + "/")) {
			path = path.substr(String(PATCH_DIR).length() + 1);
		}
		CompileError e;
		e.line = m->get_string(2).to_int();
		e.code = m->get_string(4);
		e.message = m->get_string(5);
		bool dup = false;
		for (const CompileError &o : found[path]) {
			dup = dup || (o.line == e.line && o.code == e.code && o.message == e.message);
		}
		if (!dup) {
			found[path].push_back(e);
		}
	}
	return found;
}

String _find_dotnet() {
	Vector<String> candidates;
	const String root = OS::get_singleton()->get_environment("DOTNET_ROOT");
	if (!root.is_empty()) {
		candidates.push_back(root.path_join("dotnet"));
	}
	candidates.push_back("dotnet");
	const String home = OS::get_singleton()->get_environment("HOME") + OS::get_singleton()->get_environment("USERPROFILE");
	if (!home.is_empty()) {
		candidates.push_back(home.path_join(".dotnet/dotnet"));
	}
	candidates.push_back("/usr/share/dotnet/dotnet");
	candidates.push_back("/usr/lib/dotnet/dotnet");
	candidates.push_back("/usr/local/share/dotnet/dotnet");
	candidates.push_back("C:/Program Files/dotnet/dotnet.exe");
	for (const String &c : candidates) {
		String out;
		int code = -1;
		List<String> args;
		args.push_back("--version");
		if (OS::get_singleton()->execute(c, args, &out, &code, true) == OK && code == 0) {
			return c;
		}
	}
	return String();
}

String _first_csproj(const String &p_dir) {
	// The project file the import wrote (named after the assembly) is the only one that is built: a project file or a
	// Directory.Build.* file that came with the Unity project is code of the project and is never run by the import.
	ProjectSettings *ps = ProjectSettings::get_singleton();
	if (ps->has_setting("dotnet/project/assembly_name")) {
		const String ours = p_dir.path_join(String(ps->get_setting("dotnet/project/assembly_name")) + ".csproj");
		if (FileAccess::exists(ours)) {
			return ours;
		}
	}
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_valid()) {
		for (const String &f : da->get_files()) {
			if (f.get_extension() == "csproj") {
				return p_dir.path_join(f);
			}
		}
	}
	return String();
}

void _write_props(const String &p_dir, const HashMap<String, String> &p_excluded, const HashMap<String, HashSet<int>> &p_patched) {
	String items = String("    <Compile Remove=\"") + PATCH_DIR + "/**\" />\n";
	// The default glob would compile the scripts that Unity caches in its generated folders (Library/PackageCache, ...).
	items += "    <Compile Remove=\"Library/**;Temp/**;Logs/**;Builds/**;Build/**;UserSettings/**;.unity_generated/**;.unity_build/**\" />\n";
	Vector<String> ex;
	for (const KeyValue<String, String> &kv : p_excluded) {
		ex.push_back(kv.key);
	}
	ex.sort();
	for (const String &p : ex) {
		items += "    <Compile Remove=\"" + UnityScriptBuilder::msbuild_item(p) + "\" />\n";
	}
	Vector<String> pa;
	for (const KeyValue<String, HashSet<int>> &kv : p_patched) {
		pa.push_back(kv.key);
	}
	pa.sort();
	for (const String &p : pa) {
		items += "    <Compile Remove=\"" + UnityScriptBuilder::msbuild_item(p) + "\" />\n    <Compile Include=\"" + String(PATCH_DIR) + "/" + UnityScriptBuilder::msbuild_item(p) + "\" />\n";
	}
	Ref<FileAccess> f = FileAccess::open(p_dir.path_join("unity_excluded_scripts.props"), FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string("<Project>\n  <ItemGroup>\n" + items + "  </ItemGroup>\n</Project>\n");
	}
}

} // namespace

// A file name inside an MSBuild item: MSBuild's own escapes first (a name with %, ;, $, @, *, ? or quotes means something to it),
// then XML's (& < > " ' break the file).
String UnityScriptBuilder::msbuild_item(const String &p_path) {
	String out;
	for (int i = 0; i < p_path.length(); i++) {
		const char32_t c = p_path[i];
		switch (c) {
			case '%':
				out += "%25";
				break;
			case ';':
				out += "%3B";
				break;
			case '$':
				out += "%24";
				break;
			case '@':
				out += "%40";
				break;
			case '*':
				out += "%2A";
				break;
			case '?':
				out += "%3F";
				break;
			case '\'':
				out += "%27";
				break;
			case '(':
				out += "%28";
				break;
			case ')':
				out += "%29";
				break;
			case '&':
				out += "&amp;";
				break;
			case '<':
				out += "&lt;";
				break;
			case '>':
				out += "&gt;";
				break;
			case '"':
				out += "&quot;";
				break;
			default:
				out += String::chr(c);
				break;
		}
	}
	return out;
}

bool UnityScriptBuilder::is_test_code(const String &p_text) {
	// A file is test code when it declares tests (a test attribute), or checks with NUnit's Assert. A stray `using NUnit...;` or
	// `using UnityEngine.TestTools;` that an IDE added to a runtime script does not make it test code, and neither does
	// UnityEngine.Assertions.Assert.
	if (test_attribute_regex.is_null()) {
		test_attribute_regex = RegEx::create_from_string("(?m)^\\s*\\[\\s*(?:NUnit\\.Framework\\.|UnityEngine\\.TestTools\\.)?(Test|TestCase|TestCaseSource|UnityTest|SetUp|TearDown|OneTimeSetUp|OneTimeTearDown|UnitySetUp|UnityTearDown|TestFixture|Theory|Category)\\b");
		nunit_using_regex = RegEx::create_from_string("(?m)^\\s*using\\s+NUnit\\.Framework\\s*;");
	}
	if (test_attribute_regex->search(p_text).is_valid()) {
		return true;
	}
	return nunit_using_regex->search(p_text).is_valid() && p_text.contains("Assert.") && !p_text.contains("UnityEngine.Assertions");
}

// The first line of the statement that contains p_index: the error is often reported on a later line of a statement that is split
// over several lines, and blanking only from there on leaves the head of it behind (an `if` with no condition, a dangling `||`).
int UnityScriptBuilder::statement_start(const Vector<String> &p_lines, int p_index) {
	int start = p_index;
	const String own = _code_of(p_lines[p_index]).strip_edges();
	if (own.begins_with("{") || own.begins_with("}") || own.begins_with("case ") || own.begins_with("default:")) {
		return start;
	}
	for (int i = p_index - 1; i >= 0 && p_index - i <= 40; i--) {
		const String prev = _code_of(p_lines[i]).strip_edges();
		if (prev.is_empty()) {
			continue;
		}
		if (prev.begins_with("#")) {
			break; // #if / #endif / #region lines are never part of a statement.
		}
		if (prev.ends_with(";") || prev.ends_with("{") || prev.ends_with("}") || prev.ends_with(":") || (prev.begins_with("[") && prev.ends_with("]"))) {
			break; // An attribute line.
		}
		if (prev == "else" || prev == "do" || prev.ends_with("}else")) {
			break; // The body of a braceless `else` / `do`: only the body is the statement.
		}
		if (prev.ends_with(")")) {
			int net = 0;
			for (int c = 0; c < prev.length(); c++) {
				net += prev[c] == '(' ? 1 : prev[c] == ')' ? -1
														   : 0;
			}
			static const char *heads[] = { "if", "else if", "for", "foreach", "while", "using", "lock", "fixed" };
			bool is_head = false;
			for (const char *h : heads) {
				const String hs = h;
				is_head = is_head || (prev.begins_with(hs) && prev.length() > hs.length() && (prev[hs.length()] == ' ' || prev[hs.length()] == '('));
			}
			if (is_head && net == 0) {
				break; // A complete control header: the line below is its body.
			}
		}
		start = i;
	}
	return start;
}

void UnityScriptBuilder::statement_range(const Vector<String> &p_lines, int p_index, int &r_start, int &r_end) {
	r_start = p_index;
	r_end = p_index;
	int depth = 0;
	for (int i = p_index; i < p_lines.size(); i++) {
		const String code = _code_of(p_lines[i]);
		for (int c = 0; c < code.length(); c++) {
			const char32_t ch = code[c];
			if (ch == '(' || ch == '{' || ch == '[') {
				depth++;
			} else if (ch == ')' || ch == '}' || ch == ']') {
				depth--;
			}
		}
		const String stripped = code.strip_edges();
		if (depth <= 0 && (stripped.ends_with(";") || stripped.ends_with("}"))) {
			int next = i + 1;
			while (next < p_lines.size() && p_lines[next].strip_edges().is_empty()) {
				next++;
			}
			if (stripped.ends_with("}") && next < p_lines.size()) {
				const String n = p_lines[next].strip_edges();
				if (n.begins_with("else") || n.begins_with("catch") || n.begins_with("finally")) {
					i = next - 1; // The loop increment moves to `next`.
					continue;
				}
			}
			r_end = i;
			return;
		}
	}
}

// True when the statement starting at p_line is the body of a control statement that has no braces: the previous line of code is
// `if (...)`, `else if (...)`, `for/foreach/while/using/lock (...)`, `else` or `do` and does not end the statement.
static bool _is_braceless_body(const Vector<String> &p_lines, int p_line) {
	for (int i = p_line - 1; i >= 0; i--) {
		const String prev = _code_of(p_lines[i]).strip_edges();
		if (prev.is_empty()) {
			continue;
		}
		if (prev.ends_with(";") || prev.ends_with("{") || prev.ends_with("}") || prev.ends_with(":")) {
			return false;
		}
		if (prev == "else" || prev == "do" || prev.ends_with(" else") || prev.ends_with("}else")) {
			return true;
		}
		if (!prev.ends_with(")")) {
			return false;
		}
		static const char *heads[] = { "if", "else if", "for", "foreach", "while", "using", "lock", "fixed", "} else if" };
		for (const char *h : heads) {
			const String hs = h;
			if (prev.begins_with(hs) && (prev.length() == hs.length() || prev[hs.length()] == ' ' || prev[hs.length()] == '(')) {
				return true;
			}
		}
		// A header that began on an earlier line (a condition split over lines): look for the keyword further up.
		return false;
	}
	return false;
}

String UnityScriptBuilder::symbol_of_error(const String &p_code, const String &p_message) {
	Vector<String> quoted;
	int at = 0;
	while (true) {
		const int open = p_message.find_char('\'', at);
		if (open < 0) {
			break;
		}
		const int close = p_message.find_char('\'', open + 1);
		if (close < 0) {
			break;
		}
		quoted.push_back(p_message.substr(open + 1, close - open - 1));
		at = close + 1;
	}
	if ((p_code == "CS0103" || p_code == "CS0246") && quoted.size() >= 1) {
		return quoted[0];
	}
	if ((p_code == "CS1061" || p_code == "CS0117" || p_code == "CS0176" || p_code == "CS0122") && quoted.size() >= 2) {
		return quoted[0] + "." + quoted[1];
	}
	if (p_code == "CS0234" && quoted.size() >= 2) {
		return quoted[1] + "." + quoted[0];
	}
	return String();
}

String UnityScriptBuilder::summarize_reasons(const HashMap<String, Vector<Result::DisabledLine>> &p_reasons, int p_max_symbols) {
	struct Entry {
		String symbol;
		int direct = 0;
		int taken_along = 0;
		HashSet<String> scripts;
	};
	HashMap<String, Entry> by_symbol;
	int direct_total = 0;
	int along_total = 0;
	for (const KeyValue<String, Vector<Result::DisabledLine>> &kv : p_reasons) {
		for (const Result::DisabledLine &d : kv.value) {
			const String key = d.symbol.is_empty() ? d.code : d.symbol;
			Entry &e = by_symbol[key];
			e.symbol = key;
			e.scripts.insert(kv.key);
			if (d.direct) {
				e.direct++;
				direct_total++;
			} else {
				e.taken_along++;
				along_total++;
			}
		}
	}
	Vector<Entry> list;
	for (const KeyValue<String, Entry> &kv : by_symbol) {
		list.push_back(kv.value);
	}
	// Most lines first (direct and taken along), then by name.
	for (int i = 1; i < list.size(); i++) {
		const Entry key = list[i];
		int j = i - 1;
		while (j >= 0 && (list[j].direct + list[j].taken_along < key.direct + key.taken_along || (list[j].direct + list[j].taken_along == key.direct + key.taken_along && list[j].symbol > key.symbol))) {
			list.write[j + 1] = list[j];
			j--;
		}
		list.write[j + 1] = key;
	}
	String out = "Disabled lines by missing symbol: " + itos(direct_total) + " line(s) had the error themselves, " + itos(along_total) + " more were disabled because they belong to the same statement or member.\n\n";
	out += "| symbol | lines with the error | lines taken along | scripts |\n|---|---|---|---|\n";
	for (int i = 0; i < list.size() && i < p_max_symbols; i++) {
		out += "| `" + list[i].symbol + "` | " + itos(list[i].direct) + " | " + itos(list[i].taken_along) + " | " + itos(list[i].scripts.size()) + " |\n";
	}
	if (list.size() > p_max_symbols) {
		out += "\n" + itos(list.size() - p_max_symbols) + " more symbols are in unity_disabled_reasons.json.\n";
	}
	return out + "\n";
}

// "return expr;" (not a bare "return;" and not "yield return").
static bool _is_return_statement_start(const String &p_trimmed) {
	if (!p_trimmed.begins_with("return")) {
		return false;
	}
	if (p_trimmed.length() == 6) {
		return true; // "return" with the value on the next lines
	}
	const char32_t next = p_trimmed[6];
	if (next == ';') {
		return false;
	}
	return next == ' ' || next == '\t' || next == '(' || next == '/' || next == '"' || next == '-' || next == '!' || next == '@' || next == '$';
}

String UnityScriptBuilder::disabled_line_text(const String &p_original, bool p_empty_statement, bool p_statement_start) {
	const bool is_return = p_statement_start && _is_return_statement_start(p_original.strip_edges());
	return String(p_empty_statement ? "; " : is_return ? "return default; "
													   : "") +
			"// [unity_import] disabled: it uses an API the compatibility layer does not have";
}

// `Type name = expr;` on its first line, with an explicit type: the declaration is kept as `Type name = default;` so later uses of the
// variable still compile (only the call that failed is dropped). Empty when the line is not such a declaration.
static String _kept_declaration(const String &p_line) {
	Ref<RegEx> &re = declaration_regex;
	if (re.is_null()) {
		re = RegEx::create_from_string("^(\\s*)((?:readonly\\s+|const\\s+)?[A-Za-z_][\\w\\.]*(?:<[^=;()]*>)?(?:\\[\\s*,*\\s*\\])*\\??)\\s+([A-Za-z_]\\w*)\\s*=[^=>]");
	}
	const String code = _code_of(p_line);
	Ref<RegExMatch> m = re->search(code);
	if (m.is_null()) {
		return String();
	}
	const String type = m->get_string(2).strip_edges();
	static const char *not_types[] = { "var", "return", "yield", "throw", "await", "new", "else", "goto", "using", "case", "const", "readonly", "out", "ref", "in", "dynamic", "public", "private", "protected", "internal", "static", "virtual", "override", "abstract", "sealed", "extern", "unsafe", "event", "partial", "async" };
	for (const char *n : not_types) {
		if (type == n) {
			return String();
		}
	}
	const String name = m->get_string(3);
	if (name == "is" || name == "as" || name == "in") {
		return String();
	}
	return m->get_string(1) + type + " " + name + " = default; // [unity_import] disabled: it uses an API the compatibility layer does not have (the variable is kept)";
}

// `catch (UnknownType e)` where the exception type does not exist here: the clause stays and catches System.Exception, so the try
// block keeps its handler (blanking the header alone leaves a try without catch). Empty when the line is no catch header.
static String _catch_rewrite(const String &p_line) {
	const String code = _code_of(p_line);
	const int at = code.find("catch");
	if (at < 0) {
		return String();
	}
	const String before = code.substr(0, at).strip_edges();
	if (!before.is_empty() && before != "}") {
		return String();
	}
	int open = at + 5;
	while (open < code.length() && (code[open] == ' ' || code[open] == '\t')) {
		open++;
	}
	if (open >= code.length() || code[open] != '(') {
		return String();
	}
	const int close = code.find_char(')', open);
	if (close < 0) {
		return String();
	}
	Vector<String> words = code.substr(open + 1, close - open - 1).strip_edges().split(" ", false);
	if (words.is_empty() || words.size() > 2 || words[0] == "System.Exception" || words[0] == "Exception") {
		return String();
	}
	return code.substr(0, open + 1) + "System.Exception" + (words.size() == 2 ? " " + words[1] : String()) + code.substr(close);
}

// Puts `return default;` before the closing brace of the method whose header is on line p_header (0-based), for a method that lost its
// return statements. Does nothing when the braces cannot be found.
static void _add_tail_return(Vector<String> &r_lines, int p_header) {
	int depth = 0;
	bool seen = false;
	for (int j = p_header; j >= 0 && j < r_lines.size() && j < p_header + 400; j++) {
		const String code = _code_of(r_lines[j]);
		for (int c = 0; c < code.length(); c++) {
			if (code[c] == '{') {
				depth++;
				seen = true;
			} else if (code[c] == '}') {
				depth--;
				if (seen && depth == 0) {
					r_lines.write[j] = code.substr(0, c) + " return default; " + code.substr(c);
					return;
				}
			}
		}
		if (!seen && code.strip_edges().ends_with(";")) {
			return; // An expression-bodied or abstract member: nothing to add.
		}
	}
}

// An error line inside the braces of a switch expression (`x switch { A => ..., B => ... }`): the range of the arm it belongs to, so the
// other arms stay and the braces keep matching. False when the line is not inside such a block.
static bool _switch_arm_range(const Vector<String> &p_lines, int p_index, int &r_a, int &r_b) {
	int depth = 0;
	int opener = -1;
	for (int i = p_index; i >= 0 && i > p_index - 60; i--) {
		const String code = _code_of(p_lines[i]);
		for (int c = code.length() - 1; c >= 0; c--) {
			if (i == p_index && c >= code.length()) {
				continue;
			}
			if (code[c] == '}') {
				depth++;
			} else if (code[c] == '{') {
				if (depth == 0) {
					opener = i;
					break;
				}
				depth--;
			}
		}
		if (opener >= 0) {
			break;
		}
	}
	if (opener < 0) {
		return false;
	}
	String head = _code_of(p_lines[opener]).strip_edges();
	if (head == "{" && opener > 0) {
		head = _code_of(p_lines[opener - 1]).strip_edges();
	}
	if (!(head.ends_with("switch {") || head.ends_with("switch") || head.ends_with("switch{"))) {
		return false;
	}
	r_a = p_index;
	while (r_a - 1 > opener && !_code_of(p_lines[r_a - 1]).strip_edges().ends_with(",")) {
		r_a--;
	}
	r_b = p_index;
	while (r_b + 1 < p_lines.size() && !_code_of(p_lines[r_b]).strip_edges().ends_with(",")) {
		const String next = _code_of(p_lines[r_b + 1]).strip_edges();
		if (next.begins_with("}")) {
			break;
		}
		r_b++;
	}
	return true;
}

Vector<int> UnityScriptBuilder::blank_lines(const Vector<String> &p_lines, const Vector<int> &p_error_lines, HashSet<int> *r_empty_statement, HashMap<int, String> *r_kept_declaration, const HashSet<int> *p_hard, HashSet<int> *r_starts) {
	HashSet<int> blank;
	for (int n : p_error_lines) {
		if (n <= 0 || n > p_lines.size() || blank.has(n - 1)) {
			continue;
		}
		if (r_kept_declaration && (p_hard == nullptr || !p_hard->has(n - 1))) {
			const String rewritten = _catch_rewrite(p_lines[n - 1]);
			if (!rewritten.is_empty()) {
				blank.insert(n - 1);
				(*r_kept_declaration)[n - 1] = rewritten;
				if (r_starts) {
					r_starts->insert(n - 1);
				}
				continue;
			}
		}
		int a, b;
		if (_switch_arm_range(p_lines, n - 1, a, b)) {
			for (int i = a; i <= b; i++) {
				blank.insert(i);
			}
			if (r_starts) {
				r_starts->insert(a);
			}
			continue;
		}
		const int first = statement_start(p_lines, n - 1);
		statement_range(p_lines, first, a, b);
		if (b < n - 1) {
			// The statement that starts above the error line ended before it (a misparse): take the error line alone.
			a = n - 1;
			statement_range(p_lines, a, a, b);
		}
		if (b - a > 400) {
			a = n - 1;
			b = a; // Most likely a misparse; blank only the line.
		}
		// The attributes above a declaration go with it, or they would attach to the next member (two [SerializeField] on one field).
		const int decl_line = a;
		const bool keeps_declaration = r_kept_declaration && (p_hard == nullptr || !p_hard->has(decl_line)) && !_kept_declaration(p_lines[decl_line]).is_empty();
		for (int i = a - 1; i >= 0 && !keeps_declaration; i--) {
			const String prev = _code_of(p_lines[i]).strip_edges();
			if (prev.is_empty()) {
				continue;
			}
			if (prev.begins_with("[") && prev.ends_with("]")) {
				a = i;
				continue;
			}
			break;
		}
		for (int i = a; i <= b; i++) {
			blank.insert(i);
		}
		if (r_starts) {
			r_starts->insert(decl_line);
		}
		if (r_empty_statement && _is_braceless_body(p_lines, decl_line)) {
			r_empty_statement->insert(decl_line);
		}
		if (r_kept_declaration && (p_hard == nullptr || !p_hard->has(decl_line)) && !(r_empty_statement && r_empty_statement->has(decl_line))) {
			const String kept = _kept_declaration(p_lines[decl_line]);
			if (!kept.is_empty()) {
				(*r_kept_declaration)[decl_line] = kept;
			}
		}
	}
	Vector<int> out;
	for (int i : blank) {
		out.push_back(i);
	}
	out.sort();
	return out;
}

UnityScriptBuilder::Result UnityScriptBuilder::build(const String &p_project_dir, const Ref<EditorBackgroundTask> &p_task) {
	Result result;
	const String dir = p_project_dir.simplify_path();
	auto status = [&](const String &p_text) {
		if (p_task.is_valid()) {
			p_task->set_progress(-1, p_text);
		}
	};
	const String csproj = _first_csproj(dir);
	if (csproj.is_empty()) {
		result.message = "No C# project file found.";
		return result;
	}
	status("Looking for the .NET SDK");
	const String dotnet = _find_dotnet();
	if (dotnet.is_empty()) {
		result.sdk_missing = true;
		result.message = "The .NET SDK was not found. Install the .NET 10 SDK (https://dotnet.microsoft.com/download), then import the Unity project again; until then its C# scripts are not compiled and not attached.";
		return result;
	}

	status("Listing scripts");
	Vector<String> scripts;
	_list_scripts(dir, String(), scripts);
	HashMap<String, String> not_in_build = _editor_and_test_scripts(dir, scripts);
	HashMap<String, String> excluded;
	for (const KeyValue<String, String> &kv : not_in_build) {
		excluded[kv.key] = kv.value;
	}
	HashMap<String, HashSet<int>> patched;
	HashMap<String, HashSet<int>> tail_return; // Lines (1-based) of methods that lost their return statements (CS0161): `return default;` is added at their end.
	HashMap<String, HashSet<int>> hard; // First lines (0-based) of declarations that stayed broken when kept: blanked whole.
	HashMap<String, HashSet<int>> weakened; // Lines (1-based) written as `Type name = default;` in the last round.
	HashMap<String, HashMap<int, CompileError>> error_info; // The first compiler error of each line that was disabled.
	result.editor_test = not_in_build.size();
	// A script that cannot be built is not dropped when its declarations can be kept: other scripts that mention its types
	// still compile, calls into it do nothing and warn once. Only when the stub does not compile either is it left out.
	HashMap<String, String> stubs; // Script path to the text of its stub.
	HashMap<String, String> stub_reason;
	HashSet<String> stub_failed;
	HashMap<String, Vector<CompileError>> last_errors; // The errors that made a script a stub or left it out.
	auto exclude = [&](const String &p_key, const String &p_reason, const Vector<CompileError> *p_errors = nullptr) {
		if (p_errors != nullptr) {
			last_errors[p_key] = *p_errors;
		}
		patched.erase(p_key);
		if (!stub_failed.has(p_key) && !stubs.has(p_key) && !p_key.begins_with("addons/unity_compat/")) {
			const String stub = UnityScriptStub::make(_read_text(dir.path_join(p_key)));
			if (!stub.is_empty()) {
				stubs[p_key] = stub;
				stub_reason[p_key] = p_reason;
				return;
			}
		}
		if (stubs.has(p_key)) {
			stub_failed.insert(p_key);
			stubs.erase(p_key);
		}
		excluded[p_key] = stub_reason.has(p_key) ? stub_reason[p_key] : p_reason;
	};

	for (int round = 1; round <= MAX_ROUNDS; round++) {
		if (p_task.is_valid() && p_task->is_cancel_requested()) {
			result.message = "Canceled.";
			return result;
		}
		// Overlay copies of the patched scripts; line numbers stay the same.
		{
			const String overlay = dir.path_join(PATCH_DIR);
			if (DirAccess::dir_exists_absolute(overlay)) {
				Ref<DirAccess> od = DirAccess::open(overlay);
				if (od.is_valid()) {
					od->erase_contents_recursive();
				}
			}
		}
		HashMap<String, Vector<int>> blanked_lines;
		weakened.clear();
		HashMap<String, Vector<UnityScriptBuilder::Result::DisabledLine>> round_reasons;
		Vector<String> too_much;
		HashMap<String, HashSet<int>> overlay;
		for (const KeyValue<String, HashSet<int>> &kv : patched) {
			overlay[kv.key] = HashSet<int>();
			for (int l : kv.value) {
				overlay[kv.key].insert(l);
			}
		}
		for (const KeyValue<String, String> &kv : stubs) {
			if (!overlay.has(kv.key)) {
				overlay[kv.key] = HashSet<int>();
			}
		}
		for (const KeyValue<String, HashSet<int>> &kv : tail_return) {
			if (!overlay.has(kv.key) && !stubs.has(kv.key) && !excluded.has(kv.key)) {
				overlay[kv.key] = HashSet<int>();
			}
		}
		for (const KeyValue<String, HashSet<int>> &kv : overlay) {
			Vector<String> lines = (stubs.has(kv.key) ? stubs[kv.key] : _read_text(dir.path_join(kv.key))).split("\n", true);
			Vector<int> errs;
			for (int l : kv.value) {
				errs.push_back(l);
			}
			HashSet<int> empty_statement;
			HashMap<int, String> kept_declaration;
			HashSet<int> starts;
			const Vector<int> blank = blank_lines(lines, errs, &empty_statement, &kept_declaration, hard.getptr(kv.key), &starts);
			int code_lines = 0;
			for (const String &l : lines) {
				const String t = l.strip_edges();
				if (!t.is_empty() && !t.begins_with("//")) {
					code_lines++;
				}
			}
			if (blank.size() > MAX_BLANK_SHARE * MAX(code_lines, 1)) {
				too_much.push_back(kv.key);
				continue;
			}
			for (int i : blank) {
				if (lines[i].strip_edges().begins_with("#")) {
					continue; // A preprocessor line stays, so #if and #endif keep matching.
				}
				// `return default;` only where a whole `return` statement is disabled; a return inside a disabled member goes with it.
				lines.write[i] = kept_declaration.has(i) ? kept_declaration[i] : disabled_line_text(lines[i], empty_statement.has(i), starts.has(i));
				if (kept_declaration.has(i)) {
					weakened[kv.key].insert(i + 1);
				}
			}
			if (const HashSet<int> *tails = tail_return.getptr(kv.key)) {
				for (int header : *tails) {
					_add_tail_return(lines, header - 1);
				}
			}
			String joined;
			for (int i = 0; i < lines.size(); i++) {
				joined += (i ? "\n" : "") + lines[i];
			}
			const String dest = dir.path_join(PATCH_DIR).path_join(kv.key);
			DirAccess::make_dir_recursive_absolute(dest.get_base_dir());
			Ref<FileAccess> f = FileAccess::open(dest, FileAccess::WRITE);
			if (f.is_valid()) {
				f->store_string(joined);
			}
			Vector<int> shown;
			Vector<UnityScriptBuilder::Result::DisabledLine> why;
			CompileError last_direct;
			for (int i : blank) {
				shown.push_back(i + 1);
				UnityScriptBuilder::Result::DisabledLine d;
				d.line = i + 1;
				const HashMap<int, CompileError> *infos = error_info.getptr(kv.key);
				const CompileError *own = infos ? infos->getptr(i + 1) : nullptr;
				d.direct = own != nullptr && kv.value.has(i + 1);
				if (d.direct) {
					last_direct = *own;
				}
				const CompileError &src = d.direct ? *own : last_direct;
				d.code = src.code;
				d.message = src.message;
				d.symbol = UnityScriptBuilder::symbol_of_error(src.code, src.message);
				why.push_back(d);
			}
			blanked_lines[kv.key] = shown;
			round_reasons[kv.key] = why;
		}
		if (!too_much.is_empty()) {
			for (const String &r : too_much) {
				Vector<CompileError> seen;
				if (error_info.has(r)) {
					Vector<int> lines;
					for (const KeyValue<int, CompileError> &e : error_info[r]) {
						lines.push_back(e.key);
					}
					lines.sort();
					for (int l : lines) {
						seen.push_back(error_info[r][l]);
					}
				}
				exclude(r, "most of the script uses APIs the compatibility layer does not have", &seen);
			}
			continue;
		}
		_write_props(dir, excluded, overlay);
		status(vformat("Compiling C# scripts (round %d): %d scripts with disabled statements, %d scripts left out or stubbed", round, patched.size(), excluded.size() - not_in_build.size() + stubs.size()));

		String output;
		int exit_code = -1;
		List<String> args;
		args.push_back("build");
		args.push_back(csproj);
		args.push_back("--nologo");
		args.push_back("-v");
		args.push_back("q");
		// The check build writes into its own folder: the editor must not see a project assembly appear in the middle of
		// an import; it builds the project itself when the user runs or builds it.
		args.push_back("-p:OutDir=" + dir.path_join(".unity_build/bin") + "/");
		args.push_back("-p:PreferredUILang=en"); // Compiler messages in English whatever the system language (they are parsed).
		// Nothing of the Unity project's own build setup is run: no Directory.Build.props / .targets / Directory.Packages.props
		// of the project folder or its parents.
		args.push_back("-p:ImportDirectoryBuildProps=false");
		args.push_back("-p:ImportDirectoryBuildTargets=false");
		args.push_back("-p:ImportDirectoryPackagesProps=false");
		const Error err = OS::get_singleton()->execute(dotnet, args, &output, &exit_code, true);
		if (err != OK) {
			result.message = "Could not run dotnet.";
			return result;
		}
		if (exit_code == 0) {
			result.ok = true;
			result.left_out = excluded.size() - not_in_build.size();
			result.stubbed = stubs.size();
			result.patched_scripts = patched.size();
			for (const KeyValue<String, Vector<int>> &kv : blanked_lines) {
				result.disabled_statements += kv.value.size();
				result.disabled[kv.key] = kv.value;
			}
			result.reasons = round_reasons;
			auto fate_of = [&](const String &p_key, const String &p_kind, const String &p_reason) {
				UnityScriptBuilder::Result::ScriptFate fate;
				fate.kind = p_kind;
				fate.reason = p_reason;
				if (last_errors.has(p_key) && last_errors[p_key].size() > 0) {
					const CompileError &first = last_errors[p_key][0];
					fate.first_error = first.code + " (line " + itos(first.line) + "): " + first.message;
					for (int i = 0; i < last_errors[p_key].size() && i < 12; i++) {
						const CompileError &e = last_errors[p_key][i];
						fate.errors.push_back(e.code + " line " + itos(e.line) + " [" + UnityScriptBuilder::symbol_of_error(e.code, e.message) + "]: " + e.message);
					}
				}
				result.fates[p_key] = fate;
			};
			for (const KeyValue<String, String> &kv : excluded) {
				fate_of(kv.key, not_in_build.has(kv.key) ? "not in the build" : "left out", kv.value);
			}
			for (const KeyValue<String, String> &kv : stubs) {
				fate_of(kv.key, "stub", stub_reason[kv.key]);
			}
			Vector<String> left;
			for (const KeyValue<String, String> &kv : excluded) {
				if (!not_in_build.has(kv.key)) {
					left.push_back(kv.key + ": " + kv.value);
				}
			}
			for (const KeyValue<String, String> &kv : stubs) {
				left.push_back(kv.key + ": " + stub_reason[kv.key] + " (its types and member signatures were kept as a stub, so calls do nothing and warn once)");
			}
			left.sort();
			String text;
			for (const String &l : left) {
				text += "- `" + l.replace(": ", "`: ") + "\n";
			}
			result.message = text; // The caller formats the report; the list of left-out scripts travels here.
			return result;
		}
		bool progress = false;
		HashMap<String, Vector<CompileError>> errors = _file_errors(output, dir);
		for (const KeyValue<String, Vector<CompileError>> &kv : errors) {
			if (excluded.has(kv.key)) {
				continue;
			}
			if (kv.key.begins_with("addons/unity_compat/")) {
				// A part of the compatibility layer this engine build cannot compile (for example UI Toolkit classes
				// missing in the C# glue): leave that file out, never patch it.
				excluded[kv.key] = kv.value[0].code + ": " + kv.value[0].message;
				progress = true;
				continue;
			}
			HashSet<int> now;
			if (patched.has(kv.key)) {
				for (int l : patched[kv.key]) {
					now.insert(l);
				}
			}
			HashSet<int> all;
			for (int l : now) {
				all.insert(l);
			}
			bool bad = false;
			bool new_line = false;
			for (const CompileError &e : kv.value) {
				if (e.code == "CS0161" && !stubs.has(kv.key)) {
					// A method whose return statements were disabled: it ends with `return default;`.
					if (!tail_return[kv.key].has(e.line)) {
						tail_return[kv.key].insert(e.line);
						new_line = true;
					}
					continue;
				}
				bad = bad || _is_syntax_code(e.code);
				if (!error_info[kv.key].has(e.line)) {
					error_info[kv.key][e.line] = e;
				}
				if (weakened.has(kv.key) && weakened[kv.key].has(e.line) && !hard[kv.key].has(e.line - 1)) {
					hard[kv.key].insert(e.line - 1);
					new_line = true;
				}
				if (!now.has(e.line)) {
					new_line = true;
				}
				all.insert(e.line);
			}
			if (bad || !new_line || all.size() > MAX_PATCHED_LINES) {
				const CompileError &first = kv.value[0];
				exclude(kv.key, first.code + ": " + first.message + " (line " + itos(first.line) + ")", &kv.value);
			} else {
				patched[kv.key] = HashSet<int>();
				for (int l : all) {
					patched[kv.key].insert(l);
				}
			}
			progress = true;
		}
		if (!progress) {
			// Not a problem of single scripts: restore, SDK or project file. Show the end of the output.
			Vector<String> lines = output.split("\n");
			String tail;
			int shown = 0;
			for (int i = lines.size() - 1; i >= 0 && shown < 8; i--) {
				if (!lines[i].strip_edges().is_empty()) {
					tail = lines[i].strip_edges() + "\n" + tail;
					shown++;
				}
			}
			result.message = "dotnet build failed for a reason that is not a single script:\n" + tail;
			return result;
		}
	}
	result.message = vformat("Gave up after %d build rounds.", MAX_ROUNDS);
	return result;
}

void UnityScriptBuilder::_work(const Ref<EditorBackgroundTask> &p_task, const String &p_dir) {
	Result r = build(p_dir, p_task);
	MutexLock lock(result_mutex);
	last_result = r;
}

void UnityScriptBuilder::_finished(const Ref<EditorBackgroundTask> &p_task) {
	Result r;
	{
		MutexLock lock(result_mutex);
		r = last_result;
	}
	_present(ProjectSettings::get_singleton()->get_resource_path(), r);
}

void UnityScriptBuilder::_present(const String &p_dir, const Result &p_result) {
	const String dir = p_dir.simplify_path();
	if (!p_result.ok) {
		const String msg = p_result.sdk_missing ? p_result.message : "Unity import: the C# scripts could not be compiled. " + p_result.message;
		WARN_PRINT(msg);
		UnityImportReport::count(p_result.sdk_missing ? "script:.NET SDK not found, C# scripts not compiled" : "script:C# build failed");
		if (Thread::is_main_thread() && EditorToaster::get_singleton()) {
			EditorToaster::get_singleton()->popup_str(msg.get_slicec('\n', 0), EditorToaster::SEVERITY_WARNING, msg);
		}
		return;
	}
	// Report section and the file the game reads at start (one warning per disabled place with file and line).
	String section = "## Scripts that did not compile\n\n";
	if (p_result.editor_test) {
		section += itos(p_result.editor_test) + " editor or test script(s) are not part of a game build (Editor folders, editor/test assemblies) and were not compiled.\n\n";
	}
	if (p_result.disabled_statements) {
		section += itos(p_result.disabled_statements) + " line(s) in " + itos(p_result.patched_scripts) + " script(s) were disabled (whole statements or members that use Unity APIs the compatibility layer does not have); the rest of those scripts runs.\n\n";
	}
	if (p_result.disabled_statements) {
		section += UnityScriptBuilder::summarize_reasons(p_result.reasons);
	}
	if (p_result.left_out == 0 && p_result.stubbed == 0) {
		section += "All other scripts compiled.\n";
	} else if (UnityImportReport::is_summary_only()) {
		section += itos(p_result.left_out) + " script(s) did not compile and were left out, " + itos(p_result.stubbed) + " more were kept as stubs (names hidden in summary mode).\n";
	} else {
		section += itos(p_result.left_out) + " script(s) did not compile and were left out, " + itos(p_result.stubbed) + " more were kept as stubs (types and signatures only); the rest of the project is not affected:\n\n" + p_result.message;
	}
	UnityImportReport::add_section(dir, "scripts", section);

	Dictionary json;
	Vector<String> keys;
	for (const KeyValue<String, Vector<int>> &kv : p_result.disabled) {
		keys.push_back(kv.key);
	}
	keys.sort();
	int warned = 0;
	for (const String &k : keys) {
		Array lines;
		const Vector<int> &v = p_result.disabled[k];
		for (int l : v) {
			lines.push_back(l);
		}
		json[k] = lines;
		// One warning per contiguous range, with file and line.
		int i = 0;
		while (i < v.size()) {
			int j = i;
			while (j + 1 < v.size() && v[j + 1] == v[j] + 1) {
				j++;
			}
			if (warned < 100) {
				WARN_PRINT(vformat("%s:%s: statement disabled by the Unity import because it uses an API GodotN's UnityEngine layer does not have; it does nothing at run time.", k, v[i] == v[j] ? itos(v[i]) : itos(v[i]) + "-" + itos(v[j])));
			}
			warned++;
			i = j + 1;
		}
	}
	if (warned > 100) {
		WARN_PRINT(vformat("%d more disabled places are listed in unity_disabled_statements.json.", warned - 100));
	}
	Ref<FileAccess> f = FileAccess::open(dir.path_join("unity_disabled_statements.json"), FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string(JSON::stringify(json, "\t"));
	}
	// Why: compiler error code, missing symbol and message per disabled line (direct: the error was on that line).
	Dictionary why_json;
	for (const String &k : keys) {
		Array entries;
		for (const UnityScriptBuilder::Result::DisabledLine &d : p_result.reasons[k]) {
			Dictionary e;
			e["line"] = d.line;
			e["direct"] = d.direct;
			e["code"] = d.code;
			e["symbol"] = d.symbol;
			e["message"] = d.message;
			entries.push_back(e);
		}
		why_json[k] = entries;
	}
	// Scripts that are not compiled as they are: why, and the first compiler error (unity_script_fates.json).
	{
		Dictionary fates_json;
		Vector<String> fate_keys;
		for (const KeyValue<String, UnityScriptBuilder::Result::ScriptFate> &kv : p_result.fates) {
			fate_keys.push_back(kv.key);
		}
		fate_keys.sort();
		for (const String &k : fate_keys) {
			const UnityScriptBuilder::Result::ScriptFate &fate = p_result.fates[k];
			Dictionary e;
			e["kind"] = fate.kind;
			e["reason"] = fate.reason;
			e["first_error"] = fate.first_error;
			Array errs;
			for (const String &s : fate.errors) {
				errs.push_back(s);
			}
			e["errors"] = errs;
			fates_json[k] = e;
		}
		Ref<FileAccess> ff = FileAccess::open(dir.path_join("unity_script_fates.json"), FileAccess::WRITE);
		if (ff.is_valid()) {
			ff->store_string(JSON::stringify(fates_json, "\t"));
		}
	}
	Ref<FileAccess> wf = FileAccess::open(dir.path_join("unity_disabled_reasons.json"), FileAccess::WRITE);
	if (wf.is_valid()) {
		wf->store_string(JSON::stringify(why_json, "\t"));
	}
	if (Thread::is_main_thread() && EditorToaster::get_singleton()) {
		EditorToaster::get_singleton()->popup_str(vformat("Unity import: C# scripts compiled (%d scripts have disabled statements, %d left out). Details: Console dock and unity_import_report.md.", p_result.patched_scripts, p_result.left_out), p_result.patched_scripts + p_result.left_out ? EditorToaster::SEVERITY_WARNING : EditorToaster::SEVERITY_INFO);
	}
}

void UnityScriptBuilder::maybe_start() {
	{
		MutexLock lock(result_mutex);
		if (started) {
			return;
		}
		started = true;
	}
	ProjectSettings *ps = ProjectSettings::get_singleton();
	if (!ps->has_setting("unity_import/source_unity_version") || !ps->has_setting("dotnet/project/assembly_name")) {
		return;
	}
	const String dir = ps->get_resource_path();
	if (_first_csproj(dir).is_empty() || FileAccess::exists(dir.path_join("unity_disabled_statements.json"))) {
		return; // Not a Unity project with scripts, or built already (delete the json to build again).
	}
	// Compiling runs the .NET build tool on files that came with the Unity project, so it asks once per project (the answer is
	// kept in the project settings). Headless there is nobody to ask: GODOTN_UNITY_BUILD=1 or the setting allows it.
	const bool allowed = bool(ps->get_setting("unity_import/script_build_allowed", false)) || OS::get_singleton()->get_environment("GODOTN_UNITY_BUILD") == "1";
	const bool headless = DisplayServer::get_singleton() && DisplayServer::get_singleton()->get_name() == "headless";
	if (!allowed) {
		if (headless || !EditorNode::get_singleton()) {
			WARN_PRINT("Unity import: the C# scripts were NOT compiled, so scripts will not run. Set the environment variable GODOTN_UNITY_BUILD=1 (or the project setting unity_import/script_build_allowed) and import again.");
			UnityImportReport::count("warning:C# scripts of the Unity project were not compiled: compiling runs the project's own build files and needs a yes (project setting unity_import/script_build_allowed, or environment GODOTN_UNITY_BUILD=1)");
			return;
		}
		callable_mp_static(&UnityScriptBuilder::_ask).bind(dir).call_deferred();
		return;
	}
	_start_build(dir);
}

void UnityScriptBuilder::_ask(const String &p_dir) {
	ConfirmationDialog *dialog = memnew(ConfirmationDialog);
	dialog->set_title("Compile the C# scripts of this Unity project?");
	dialog->set_text("The C# scripts of the imported Unity project are compiled with the .NET SDK so that they can run.\nThis runs a build tool on files from the project: only continue if you trust it. The Unity folder itself was copied; nothing is written there.\n\nWithout compiling the scenes load, but their scripts do not run.");
	dialog->get_ok_button()->set_text("Compile");
	dialog->connect(SceneStringName(confirmed), callable_mp_static(&UnityScriptBuilder::_start_confirmed).bind(dialog, p_dir));
	dialog->connect("canceled", callable_mp_static(&UnityScriptBuilder::_ask_canceled).bind(dialog));
	EditorNode::get_singleton()->get_gui_base()->add_child(dialog);
	dialog->popup_centered();
}

void UnityScriptBuilder::_start_confirmed(Object *p_dialog, const String &p_dir) {
	ProjectSettings::get_singleton()->set_setting("unity_import/script_build_allowed", true);
	ProjectSettings::get_singleton()->save();
	if (Node *n = Object::cast_to<Node>(p_dialog)) {
		n->queue_free();
	}
	_start_build(p_dir);
}

void UnityScriptBuilder::_ask_canceled(Object *p_dialog) {
	if (Node *n = Object::cast_to<Node>(p_dialog)) {
		n->queue_free();
	}
	UnityImportReport::count("warning:C# scripts of the Unity project were not compiled (not allowed)");
}

void UnityScriptBuilder::_start_build(const String &p_dir) {
	const String dir = p_dir;
	const bool headless = DisplayServer::get_singleton() && DisplayServer::get_singleton()->get_name() == "headless";
	EditorBackgroundTasks *tasks = EditorBackgroundTasks::get_singleton();
	if (headless || !tasks) {
		// Without a window (headless import) there is nobody to show progress to: build right here.
		Result r = build(dir, Ref<EditorBackgroundTask>());
		_present(dir, r);
		return;
	}
	tasks->add_task("Compiling Unity C# scripts", callable_mp_static(&UnityScriptBuilder::_work).bind(dir), callable_mp_static(&UnityScriptBuilder::_finished), "unity_scripts", 0, true);
}

void UnityScriptBuilder::release_statics() {
	string_regex.unref();
	error_regex.unref();
	test_attribute_regex.unref();
	nunit_using_regex.unref();
	declaration_regex.unref();
}
