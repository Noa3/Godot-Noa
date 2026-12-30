/**************************************************************************/
/*  project_checker_scripts.cpp                                           */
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

#include "core/string/translation_server.h"

static bool _is_identifier_char(char32_t c) {
	return is_ascii_alphanumeric_char(c) || c == '_';
}

// True if `p_name(` appears in the line with p_name not being the end of a longer name. A dot before the name is fine.
// With p_plain_only, a dot before the name does not count (for names like "load" that other classes also have).
static bool _has_call(const String &p_line, const String &p_name, bool p_plain_only = false) {
	int from = 0;
	while (true) {
		const int pos = p_line.find(p_name, from);
		if (pos < 0) {
			return false;
		}
		from = pos + p_name.length();
		if (pos > 0) {
			const char32_t before = p_line[pos - 1];
			if (_is_identifier_char(before)) {
				continue;
			}
			if (before == '.') {
				if (p_plain_only && !(pos >= 15 && p_line.substr(pos - 15, 15) == "ResourceLoader.")) {
					continue;
				}
			}
		}
		int i = from;
		while (i < p_line.length() && (p_line[i] == ' ' || p_line[i] == '\t')) {
			i++;
		}
		if (i < p_line.length() && p_line[i] == '(') {
			return true;
		}
	}
}

// "$Node", "$"Path"" and "%UniqueName" are get_node() calls in disguise.
static bool _has_node_shorthand(const String &p_line) {
	for (int i = 0; i + 1 < p_line.length(); i++) {
		const char32_t c = p_line[i];
		const char32_t next = p_line[i + 1];
		const bool starts_name = is_ascii_alphabet_char(next) || next == '_' || next == '"' || next == '\'';
		if (c == '$' && starts_name) {
			return true;
		}
		if (c == '%' && starts_name) {
			// "a %b" is a modulo. A unique name follows an operator, an opening bracket, a comma or the start of the line.
			int k = i - 1;
			while (k >= 0 && (p_line[k] == ' ' || p_line[k] == '\t')) {
				k--;
			}
			if (k < 0 || p_line[k] == '(' || p_line[k] == ',' || p_line[k] == '=' || p_line[k] == '[' || p_line[k] == ':' || p_line[k] == '{' || p_line[k] == '>' || p_line[k] == '<') {
				return true;
			}
		}
	}
	return false;
}

static String _function_name(const String &p_trimmed) {
	String rest;
	if (p_trimmed.begins_with("func ")) {
		rest = p_trimmed.substr(5);
	} else if (p_trimmed.begins_with("static func ")) {
		rest = p_trimmed.substr(12);
	} else {
		return String();
	}
	rest = rest.strip_edges();
	int end = 0;
	while (end < rest.length() && _is_identifier_char(rest[end])) {
		end++;
	}
	return rest.substr(0, end);
}

static int _indent(const String &p_line) {
	int n = 0;
	while (n < p_line.length() && (p_line[n] == '\t' || p_line[n] == ' ')) {
		n++;
	}
	return n;
}

// "var name = value" with no type and no ":=" is a Variant: the VM can not use its typed fast paths for it.
static bool _is_untyped_var(const String &p_trimmed) {
	if (!p_trimmed.begins_with("var ")) {
		return false;
	}
	int i = 4;
	while (i < p_trimmed.length() && p_trimmed[i] == ' ') {
		i++;
	}
	const int name_start = i;
	while (i < p_trimmed.length() && _is_identifier_char(p_trimmed[i])) {
		i++;
	}
	if (i == name_start) {
		return false;
	}
	while (i < p_trimmed.length() && p_trimmed[i] == ' ') {
		i++;
	}
	return i < p_trimmed.length() && p_trimmed[i] == '=' && (i + 1 >= p_trimmed.length() || p_trimmed[i + 1] != '=');
}

void ProjectChecker::_check_scripts(Context &p_ctx) {
	const String category = TTR("Scripts");
	Vector<String> paths;
	for (const KeyValue<String, String> &kv : p_ctx.scripts) {
		if (!kv.key.begins_with("res://addons/")) {
			paths.push_back(kv.key);
		}
	}
	paths.sort();

	for (const String &path : paths) {
		const Vector<String> lines = p_ctx.scripts[path].split("\n");

		bool in_hot = false;
		int hot_indent = 0;
		int hot_line = 0;
		String hot_name;
		int first_call_line = -1;
		Vector<String> call_kinds;
		int untyped = 0;

		auto flush = [&]() {
			if (!in_hot) {
				return;
			}
			if (first_call_line > 0) {
				String kinds = String(", ").join(call_kinds);
				p_ctx.report("script_expensive_call", SEVERITY_WARNING, category, path, first_call_line,
						vformat(TTR("%s() looks things up or loads files on every call (%s)"), hot_name, kinds),
						vformat(TTR("%s runs every frame. Looking up a node by path, searching children or groups, or loading a resource there repeats the same work 60 or more times a second. Do it once instead: keep the node in an @onready variable, and use preload() or load it once in _ready()."), hot_name));
			}
			if (untyped >= 2) {
				p_ctx.report("script_untyped_variables", SEVERITY_INFO, category, path, hot_line,
						vformat(TTR("%s() has %d variables without a type"), hot_name, untyped),
						TTR("Variables written as \"var x = ...\" are untyped. Typed code (\"var x: float = ...\" or \"var x := ...\") runs on faster paths of the GDScript VM and lets the editor find mistakes early. In a function that runs every frame the difference adds up."));
			}
			in_hot = false;
			first_call_line = -1;
			call_kinds.clear();
			untyped = 0;
		};

		for (int i = 0; i < lines.size(); i++) {
			const String code = ProjectCheckerUtil::strip_gdscript_line(lines[i], true);
			const String trimmed = code.strip_edges();
			if (trimmed.is_empty()) {
				continue;
			}
			const int indent = _indent(code);
			if (in_hot && indent <= hot_indent) {
				flush();
			}
			const String func_name = _function_name(trimmed);
			if (!func_name.is_empty()) {
				if (func_name == "_process" || func_name == "_physics_process") {
					in_hot = true;
					hot_indent = indent;
					hot_line = i + 1;
					hot_name = func_name;
				}
				continue;
			}
			if (!in_hot) {
				continue;
			}
			Vector<String> found;
			if (_has_call(code, "get_node") || _has_call(code, "get_node_or_null")) {
				found.push_back("get_node");
			}
			if (_has_node_shorthand(code)) {
				found.push_back("$ / %");
			}
			if (_has_call(code, "find_child") || _has_call(code, "find_children")) {
				found.push_back("find_child");
			}
			if (_has_call(code, "get_nodes_in_group")) {
				found.push_back("get_nodes_in_group");
			}
			if (_has_call(code, "load", true)) {
				found.push_back("load");
			}
			for (const String &kind : found) {
				if (first_call_line < 0) {
					first_call_line = i + 1;
				}
				if (!call_kinds.has(kind)) {
					call_kinds.push_back(kind);
				}
			}
			if (_is_untyped_var(trimmed)) {
				untyped++;
			}
		}
		flush();
	}
}

#endif // TOOLS_ENABLED
