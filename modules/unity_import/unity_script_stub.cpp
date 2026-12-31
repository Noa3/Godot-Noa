/**************************************************************************/
/*  unity_script_stub.cpp                                                 */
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

#include "unity_script_stub.h"

#include "core/templates/hash_set.h"
#include "core/templates/vector.h"

namespace {

bool _is_ident(char32_t c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '@' || c > 127;
}

bool _is_ws(char32_t c) {
	return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

// The directive lines of the preprocessor are evaluated in the simplest way that keeps one branch of every #if: code under
// UNITY_EDITOR is dropped, the first branch of any other condition is kept. Dropped lines stay as empty lines.
String _blank_code_only(const String &p_text);

String _preprocess(const String &p_text) {
	struct Level {
		bool parent_active = true;
		bool if_active = true;
		bool taken_other = false;
	};
	Vector<Level> stack;
	bool active = true;
	const Vector<String> lines = p_text.split("\n", true);
	// A line that starts with `#` inside a multi-line string or a comment is text, not a directive: look at the blanked code.
	const Vector<String> code_lines = _blank_code_only(p_text).split("\n", true);
	String out;
	for (int i = 0; i < lines.size(); i++) {
		const String t = lines[i].strip_edges();
		if (t.begins_with("#") && i < code_lines.size() && code_lines[i].strip_edges().begins_with("#")) {
			const String d = t.substr(1).strip_edges();
			const bool editor_positive = d.contains("UNITY_EDITOR") && !d.contains("!");
			if (d.begins_with("if")) {
				Level l;
				l.parent_active = active;
				l.if_active = !editor_positive;
				stack.push_back(l);
				active = l.parent_active && l.if_active;
			} else if (d.begins_with("elif") && !stack.is_empty()) {
				Level &l = stack.write[stack.size() - 1];
				const bool this_active = !l.if_active && !l.taken_other && !editor_positive;
				if (this_active) {
					l.taken_other = true;
				}
				active = l.parent_active && this_active;
			} else if (d.begins_with("else") && !stack.is_empty()) {
				Level &l = stack.write[stack.size() - 1];
				active = l.parent_active && !l.if_active && !l.taken_other;
			} else if (d.begins_with("endif") && !stack.is_empty()) {
				active = stack[stack.size() - 1].parent_active;
				stack.resize(stack.size() - 1);
			}
			out += "\n";
			continue;
		}
		out += (active ? lines[i] : String()) + (i + 1 < lines.size() ? "\n" : "");
	}
	return out;
}

struct Source {
	String clean; // Comments blanked, strings kept.
	String code; // Comments blanked and the inside of strings and chars blanked: safe to scan for structure.
};

Source _blank(const String &p_text) {
	Source s;
	const int n = p_text.length();
	String clean = p_text, code = p_text;
	char32_t *c = clean.ptrw();
	char32_t *k = code.ptrw();
	int i = 0;
	while (i < n) {
		const char32_t ch = p_text[i];
		if (ch == '/' && i + 1 < n && p_text[i + 1] == '/') {
			while (i < n && p_text[i] != '\n') {
				c[i] = ' ';
				k[i] = ' ';
				i++;
			}
		} else if (ch == '/' && i + 1 < n && p_text[i + 1] == '*') {
			while (i < n && !(p_text[i] == '*' && i + 1 < n && p_text[i + 1] == '/')) {
				if (p_text[i] != '\n') {
					c[i] = ' ';
					k[i] = ' ';
				}
				i++;
			}
			if (i < n) {
				c[i] = ' ';
				k[i] = ' ';
				c[i + 1] = ' ';
				k[i + 1] = ' ';
				i += 2;
			}
		} else if (ch == '"' || ch == '\'') {
			// A verbatim string (@"...") only escapes the quote by doubling it; the others use a backslash.
			bool verbatim = false;
			bool interpolated = false;
			for (int b = i - 1; b >= 0 && (p_text[b] == '@' || p_text[b] == '$'); b--) {
				verbatim = verbatim || p_text[b] == '@';
				interpolated = interpolated || p_text[b] == '$';
			}
			const char32_t q = ch;
			i++;
			while (i < n) {
				if (interpolated && q == '"' && p_text[i] == '{') {
					if (i + 1 < n && p_text[i + 1] == '{') {
						k[i] = ' ';
						k[i + 1] = ' ';
						i += 2;
						continue;
					}
					// A hole: an expression that can hold strings of its own; skip to the matching brace.
					int depth = 0;
					while (i < n) {
						const char32_t hc = p_text[i];
						if (hc == '{') {
							depth++;
						} else if (hc == '}') {
							depth--;
						} else if (hc == '"') {
							k[i] = ' ';
							i++;
							while (i < n && p_text[i] != '"') {
								if (p_text[i] == '\\' && i + 1 < n) {
									k[i] = ' ';
									i++;
								}
								k[i] = ' ';
								i++;
							}
						}
						if (p_text[i] != '\n' && i < n) {
							k[i] = ' ';
						}
						i++;
						if (depth == 0) {
							break;
						}
					}
					continue;
				}
				if (verbatim && p_text[i] == q && i + 1 < n && p_text[i + 1] == q) {
					k[i] = ' ';
					k[i + 1] = ' ';
					i += 2;
					continue;
				}
				if (!verbatim && p_text[i] == '\\' && i + 1 < n) {
					k[i] = ' ';
					if (p_text[i + 1] != '\n') {
						k[i + 1] = ' ';
					}
					i += 2;
					continue;
				}
				if (p_text[i] == q) {
					break;
				}
				if (p_text[i] == '\n' && !verbatim) {
					break; // An unterminated literal: stop at the end of the line.
				}
				if (p_text[i] != '\n') {
					k[i] = ' ';
				}
				i++;
			}
			i++;
		} else {
			i++;
		}
	}
	s.clean = clean;
	s.code = code;
	return s;
}

String _blank_code_only(const String &p_text) {
	return _blank(p_text).code;
}

// What Unity serializes: a few attributes survive on types.
const char *KEPT_ATTRIBUTES[] = { "Serializable", "System.Serializable", "Flags", "System.Flags" };

struct Container {
	String name;
	String path; // Dotted name for the warning text.
};

class Stubber {
	const Source &src;
	int n;

	int _match(int p_open) const {
		const char32_t open = src.code[p_open];
		const char32_t close = open == '(' ? ')' : (open == '[' ? ']' : '}');
		int depth = 0;
		for (int i = p_open; i < n; i++) {
			const char32_t c = src.code[i];
			if (c == open) {
				depth++;
			} else if (c == close) {
				depth--;
				if (depth == 0) {
					return i;
				}
			}
		}
		return n - 1;
	}

	int _skip_ws(int p_pos) const {
		while (p_pos < n && _is_ws(src.code[p_pos])) {
			p_pos++;
		}
		return p_pos;
	}

	static String _flatten(const String &p_text) {
		String out;
		bool space = false;
		for (int i = 0; i < p_text.length(); i++) {
			if (_is_ws(p_text[i])) {
				space = true;
			} else {
				if (space && !out.is_empty()) {
					out += " ";
				}
				space = false;
				out += String::chr(p_text[i]);
			}
		}
		return out;
	}

	String _clean(int p_from, int p_to) const {
		return _flatten(src.clean.substr(p_from, p_to - p_from));
	}

	// Words at depth zero of (), [] and <> in code[p_from, p_to).
	struct Word {
		int from;
		int to;
	};
	Vector<Word> _words(int p_from, int p_to) const {
		Vector<Word> words;
		int depth = 0;
		int start = -1;
		for (int i = p_from; i < p_to; i++) {
			const char32_t c = src.code[i];
			if (c == '(' || c == '[' || c == '<') {
				depth++;
			} else if (c == ')' || c == ']' || c == '>') {
				depth = MAX(0, depth - 1);
			}
			const bool ws = _is_ws(c) && depth == 0;
			if (ws) {
				if (start >= 0) {
					words.push_back({ start, i });
					start = -1;
				}
			} else if (start < 0) {
				start = i;
			}
		}
		if (start >= 0) {
			words.push_back({ start, p_to });
		}
		return words;
	}

	String _word(const Word &p_w) const {
		return src.code.substr(p_w.from, p_w.to - p_w.from);
	}

	static bool _in(const String &p_w, std::initializer_list<const char *> p_list) {
		for (const char *s : p_list) {
			if (p_w == s) {
				return true;
			}
		}
		return false;
	}

	// The attribute lists at the start of [p_from, p_to): returns the position after them; kept ones are appended to r_kept.
	int _skip_attributes(int p_from, int p_to, String *r_kept) const {
		int i = p_from;
		while (true) {
			while (i < p_to && _is_ws(src.code[i])) {
				i++;
			}
			if (i >= p_to || src.code[i] != '[') {
				return i;
			}
			const int close = _match(i);
			if (r_kept) {
				const String inner = src.code.substr(i + 1, close - i - 1).strip_edges();
				for (const char *k : KEPT_ATTRIBUTES) {
					if (inner == k) {
						*r_kept += "[" + String(k) + "] ";
					}
				}
			}
			i = close + 1;
		}
	}

	// The parenthesis that opens the parameter list of a method header in [p_from, p_to), or -1. It follows the name directly
	// (a tuple type before it is preceded by a space) and comes before a `where` clause.
	int _param_open(int p_from, int p_to) const {
		int limit = p_to;
		for (const Word &w : _words(p_from, p_to)) {
			if (_word(w) == "where") {
				limit = w.from;
				break;
			}
		}
		int found = -1;
		int i = p_from;
		while (i < limit) {
			const char32_t c = src.code[i];
			if (c == '[') {
				i = _match(i) + 1;
				continue;
			}
			if (c == ':') {
				break; // `: base(...)` of a constructor.
			}
			if (c == '(') {
				const char32_t prev = i > p_from ? src.code[i - 1] : 0;
				if (prev != 0 && !_is_ws(prev) && prev != '(' && prev != ',' && prev != '<') {
					found = i;
				}
				i = _match(i) + 1;
				continue;
			}
			i++;
		}
		return found;
	}

	// Parameters of a method: the text between the parentheses without attributes and with the names of out parameters.
	void _params(int p_open, int p_close, String &r_text, Vector<String> &r_out_names) const {
		Vector<String> parts;
		int depth = 0;
		int start = p_open + 1;
		for (int i = p_open + 1; i <= p_close; i++) {
			const char32_t c = i == p_close ? ',' : src.code[i];
			if (c == '(' || c == '[' || c == '<' || c == '{') {
				depth++;
			} else if (i < p_close && (c == ')' || c == ']' || c == '>' || c == '}')) {
				depth--;
			}
			if (c == ',' && depth <= 0 && (i == p_close || src.code[i] == ',')) {
				const int from = _skip_attributes(start, i, nullptr);
				const String part = _clean(from, i);
				if (!part.is_empty()) {
					parts.push_back(part);
				}
				const String code_part = _flatten(src.code.substr(from, i - from));
				if (code_part.begins_with("out ")) {
					// The name is the last identifier before an optional default value.
					String head = code_part;
					const int eq = head.find("=");
					if (eq > 0) {
						head = head.left(eq).strip_edges();
					}
					int e = head.length();
					int b = e;
					while (b > 0 && _is_ident(head[b - 1])) {
						b--;
					}
					if (b < e) {
						r_out_names.push_back(head.substr(b, e - b));
					}
				}
				start = i + 1;
			}
		}
		String joined;
		for (int i = 0; i < parts.size(); i++) {
			joined += (i ? ", " : "") + parts[i];
		}
		r_text = joined;
	}

public:
	Vector<String> lines;

	explicit Stubber(const Source &p_src) :
			src(p_src), n(p_src.code.length()) {}

	struct Chunk {
		int start = 0;
		int header_end = 0; // End of the header (before `{`, `=>`, `=` or `;`).
		int body_start = 0; // Inside the braces.
		int body_end = 0;
		int end = 0; // Position after the chunk.
		enum Kind { SEMI,
			INIT,
			BODY,
			ARROW,
			NONE } kind = NONE;
	};

	Chunk _chunk(int p_pos, int p_limit) const {
		Chunk ch;
		ch.start = p_pos;
		bool init = false;
		int i = p_pos;
		while (i < p_limit) {
			const char32_t c = src.code[i];
			if (c == '(' || c == '[') {
				i = _match(i) + 1;
				continue;
			}
			if (c == ';') {
				if (!init) {
					ch.header_end = i;
				}
				ch.kind = init ? Chunk::INIT : Chunk::SEMI;
				ch.end = i + 1;
				return ch;
			}
			if (c == '=' && !init) {
				const char32_t next = i + 1 < p_limit ? src.code[i + 1] : 0;
				const char32_t prev = i > p_pos ? src.code[i - 1] : 0;
				if (next == '>') {
					// Expression body: runs to the next semicolon at depth zero.
					ch.header_end = i;
					int j = i + 2;
					while (j < p_limit && src.code[j] != ';') {
						if (src.code[j] == '(' || src.code[j] == '[' || src.code[j] == '{') {
							j = _match(j);
						}
						j++;
					}
					ch.kind = Chunk::ARROW;
					ch.end = MIN(j + 1, p_limit);
					return ch;
				}
				if (next == '=' || prev == '=' || prev == '!' || prev == '<' || prev == '>') {
					i += next == '=' ? 2 : 1;
					continue;
				}
				ch.header_end = i;
				init = true;
				i++;
				continue;
			}
			if (c == '{') {
				if (init) {
					i = _match(i) + 1;
					continue;
				}
				const int close = _match(i);
				ch.header_end = i;
				ch.body_start = i + 1;
				ch.body_end = close;
				ch.kind = Chunk::BODY;
				int after = _skip_ws(close + 1);
				if (after < p_limit && src.code[after] == '=' && (after + 1 >= p_limit || src.code[after + 1] != '>')) {
					// `{ get; set; } = value;` the initializer of an auto property.
					while (after < p_limit && src.code[after] != ';') {
						if (src.code[after] == '(' || src.code[after] == '[' || src.code[after] == '{') {
							after = _match(after);
						}
						after++;
					}
					after++;
				} else {
					after = close + 1;
				}
				ch.end = after;
				return ch;
			}
			i++;
		}
		ch.end = p_limit;
		ch.kind = Chunk::NONE;
		return ch;
	}

	String _called(const Container &p_c, const String &p_member) const {
		return "UnityEngine.UnityStub.Called(\"" + (p_c.path.is_empty() ? p_c.name : p_c.path) + "." + p_member + "\");";
	}

	// One member of a class or struct body as a line of the stub; empty when nothing is kept.
	String _member(const Chunk &p_ch, const Container &p_c, bool p_is_struct) {
		int hs = _skip_attributes(p_ch.start, p_ch.header_end, nullptr);
		if (hs >= p_ch.header_end) {
			return String();
		}
		const Vector<Word> words = _words(hs, p_ch.header_end);
		if (words.is_empty()) {
			return String();
		}
		// A type nested in this one.
		for (int i = 0; i < words.size(); i++) {
			const String w = _word(words[i]);
			if (w.contains("(") || w == ":" || w == "where") {
				break;
			}
			if (_in(w, { "class", "struct", "interface", "enum", "record" })) {
				return String(); // Handled by the caller (types recurse).
			}
		}
		const int open = _param_open(hs, p_ch.header_end);
		const bool has_paren = open >= 0;
		bool is_delegate = false;
		bool is_event = false;
		bool is_const = false;
		for (int i = 0; i < words.size(); i++) {
			const String w = _word(words[i]);
			if (w.contains("(") && has_paren) {
				break;
			}
			is_delegate = is_delegate || w == "delegate";
			is_event = is_event || w == "event";
			is_const = is_const || w == "const";
		}
		if (is_delegate) {
			return _clean(hs, p_ch.header_end) + ";";
		}
		if (is_event) {
			if (p_ch.kind == Chunk::BODY) {
				return _clean(hs, p_ch.header_end) + " { add { } remove { } }";
			}
			return _clean(hs, p_ch.header_end) + ";";
		}
		if (has_paren) {
			return _method(p_ch, hs, open, p_c, p_is_struct);
		}
		if (p_ch.kind == Chunk::BODY || p_ch.kind == Chunk::ARROW) {
			// Property or indexer.
			const String head = _clean(hs, p_ch.header_end);
			if (p_ch.kind == Chunk::ARROW) {
				return head + " { get => default; }";
			}
			const String body = src.code.substr(p_ch.body_start, p_ch.body_end - p_ch.body_start);
			if (!body.contains("{")) {
				return head + " { " + _flatten(src.clean.substr(p_ch.body_start, p_ch.body_end - p_ch.body_start)) + " }";
			}
			String accessors;
			const String flat = _flatten(body);
			auto accessor = [&](const char *p_name, const String &p_body) {
				// Keep a narrower accessibility such as `private set`.
				String mod;
				for (const char *m : { "private", "protected internal", "private protected", "protected", "internal" }) {
					if (flat.contains(String(m) + " " + p_name)) {
						mod = String(m) + " ";
						break;
					}
				}
				accessors += mod + p_name + p_body + " ";
			};
			bool has_get = false, has_set = false, has_init = false;
			// An accessor keyword is a word of its own.
			for (const Word &w : _words(p_ch.body_start, p_ch.body_end)) {
				const String ws = _word(w);
				has_get = has_get || ws == "get" || ws.begins_with("get{");
				has_set = has_set || ws == "set" || ws.begins_with("set{");
				has_init = has_init || ws == "init" || ws.begins_with("init{");
			}
			has_get = has_get || flat.contains("get {") || flat.contains("get=>") || flat.contains("get =>") || flat.contains("get;");
			has_set = has_set || flat.contains("set {") || flat.contains("set=>") || flat.contains("set =>") || flat.contains("set;");
			has_init = has_init || flat.contains("init {") || flat.contains("init =>");
			if (has_get) {
				accessor("get", " => default;");
			}
			if (has_set) {
				accessor("set", " { }");
			}
			if (has_init) {
				accessor("init", " { }");
			}
			return head + " { " + accessors + "}";
		}
		// Field (or a method declaration without parenthesis, which cannot happen).
		if (is_const && p_ch.kind == Chunk::INIT) {
			return _clean(hs, p_ch.end);
		}
		return _clean(hs, p_ch.header_end) + ";";
	}

	String _method(const Chunk &p_ch, int p_hs, int p_open, const Container &p_c, bool p_is_struct) {
		const int close = _match(p_open);
		const Vector<Word> prefix = _words(p_hs, p_open);
		if (prefix.is_empty()) {
			return String();
		}
		Vector<String> tokens; // Clean text of the words before the parenthesis.
		Vector<String> code_tokens;
		for (const Word &w : prefix) {
			tokens.push_back(_flatten(src.clean.substr(w.from, w.to - w.from)));
			code_tokens.push_back(_flatten(src.code.substr(w.from, w.to - w.from)));
		}
		if (code_tokens[code_tokens.size() - 1].begins_with("~") || code_tokens[code_tokens.size() - 1] == "~") {
			return String(); // A finalizer.
		}
		int op = -1;
		for (int i = 0; i < code_tokens.size(); i++) {
			if (code_tokens[i] == "operator") {
				op = i;
			}
		}
		const int name_index = op >= 0 ? op : code_tokens.size() - 1;
		String name = tokens[name_index];
		if (op >= 0) {
			for (int i = op + 1; i < tokens.size(); i++) {
				name += " " + tokens[i];
			}
		}
		String return_type;
		bool conversion = false;
		Vector<String> kept_mods;
		for (int i = 0; i < name_index; i++) {
			const String &t = code_tokens[i];
			if (t == "ref") {
				// `ref` and `ref readonly` returns: both words belong to the return type.
				return_type += (return_type.is_empty() ? "" : " ") + tokens[i];
				if (i + 1 < name_index && code_tokens[i + 1] == "readonly") {
					return_type += " readonly";
					i++;
				}
				continue;
			}
			if (_in(t, { "async", "partial" })) {
				continue; // `async` is dropped (the body is not async any more); `partial` methods keep their declaration form below.
			}
			if (_in(t, { "public", "private", "protected", "internal", "static", "virtual", "override", "abstract", "sealed", "extern", "new", "unsafe", "readonly" })) {
				kept_mods.push_back(tokens[i]);
			} else if (_in(t, { "implicit", "explicit" })) {
				kept_mods.push_back(tokens[i]);
				conversion = true;
			} else {
				return_type += (return_type.is_empty() ? "" : " ") + tokens[i];
			}
		}
		const bool is_ctor = op < 0 && return_type.is_empty() && code_tokens[name_index] == p_c.name;
		String params;
		Vector<String> out_names;
		_params(p_open, close, params, out_names);
		String signature;
		for (const String &m : kept_mods) {
			signature += m + " ";
		}
		bool had_partial = false;
		for (const String &t : code_tokens) {
			had_partial = had_partial || t == "partial";
		}
		if (had_partial) {
			signature = "partial " + signature;
		}
		if (conversion) {
			signature += name + "(" + params + ")";
		} else {
			signature += (return_type.is_empty() ? String() : return_type + " ") + name + "(" + params + ")";
		}
		// Generic constraints follow the parenthesis.
		const String after = src.code.substr(close + 1, p_ch.header_end - close - 1);
		const int where = after.find("where ");
		if (where >= 0 && (where == 0 || _is_ws(after[where - 1]))) {
			signature += " " + _flatten(src.clean.substr(close + 1 + where, p_ch.header_end - (close + 1 + where)));
		}
		if (p_ch.kind == Chunk::SEMI) {
			// abstract, extern or a partial declaration: no body to replace.
			return signature + ";";
		}
		if (is_ctor) {
			return signature + " { }";
		}
		String body = "{ " + _called(p_c, name.replace(" ", "")) + " ";
		for (const String &o : out_names) {
			body += o + " = default; ";
		}
		const String rt = conversion ? name.get_slicec(' ', 1) : return_type;
		const String rt_flat = rt.replace(" ", "");
		if (rt_flat == "void" || rt_flat.is_empty()) {
			// nothing to return
		} else if (rt_flat.begins_with("ref")) {
			body += "throw new System.NotSupportedException(); ";
		} else if (rt_flat == "IEnumerator" || rt_flat == "System.Collections.IEnumerator" || rt_flat.begins_with("IEnumerator<") || rt_flat.begins_with("System.Collections.Generic.IEnumerator<") || rt_flat == "IEnumerable" || rt_flat == "System.Collections.IEnumerable" || rt_flat.begins_with("IEnumerable<") || rt_flat.begins_with("System.Collections.Generic.IEnumerable<")) {
			body += "yield break; ";
		} else if (rt_flat == "Task" || rt_flat == "System.Threading.Tasks.Task") {
			body += "return System.Threading.Tasks.Task.CompletedTask; ";
		} else if (rt_flat.begins_with("Task<") || rt_flat.begins_with("System.Threading.Tasks.Task<")) {
			const int lt = rt_flat.find("<");
			body += "return System.Threading.Tasks.Task.FromResult<" + rt_flat.substr(lt + 1, rt_flat.length() - lt - 2) + ">(default); ";
		} else {
			body += "return default; ";
		}
		(void)p_is_struct;
		return signature + " " + body + "}";
	}

	// The stub of the members of a type body [p_from, p_to), one line each.
	void _members(int p_from, int p_to, const Container &p_c, bool p_is_struct, int p_depth) {
		int pos = p_from;
		while (pos < p_to) {
			pos = _skip_ws(pos);
			if (pos >= p_to) {
				break;
			}
			if (src.code[pos] == ';') {
				pos++;
				continue;
			}
			const Chunk ch = _chunk(pos, p_to);
			if (ch.kind == Chunk::NONE) {
				break;
			}
			const int hs = _skip_attributes(ch.start, ch.header_end, nullptr);
			const Vector<Word> words = _words(hs, ch.header_end);
			bool type_decl = false;
			for (int i = 0; i < words.size() && !type_decl; i++) {
				const String w = _word(words[i]);
				if (w.contains("(") || w == ":" || w == "where") {
					break;
				}
				type_decl = _in(w, { "class", "struct", "interface", "enum", "record" });
			}
			if (type_decl) {
				_type(ch, p_c, p_depth + 1);
			} else {
				const String line = _member(ch, p_c, p_is_struct);
				if (!line.is_empty()) {
					lines.push_back(line);
				}
			}
			pos = MAX(ch.end, pos + 1);
		}
	}

	// A type declaration (class, struct, interface, enum or record), its members stubbed.
	void _type(const Chunk &p_ch, const Container &p_outer, int p_depth) {
		String kept_attrs;
		const int hs = _skip_attributes(p_ch.start, p_ch.header_end, &kept_attrs);
		const Vector<Word> words = _words(hs, p_ch.header_end);
		String kind;
		String name;
		for (int i = 0; i < words.size(); i++) {
			const String w = _word(words[i]);
			if (_in(w, { "class", "struct", "interface", "enum", "record" })) {
				kind = w;
				if (w == "record" && i + 1 < words.size() && _in(_word(words[i + 1]), { "class", "struct" })) {
					i++;
				}
				if (i + 1 < words.size()) {
					name = _word(words[i + 1]);
					// Strip generics and a primary constructor from the name.
					for (const char *cut : { "<", "(" }) {
						const int p = name.find(cut);
						if (p > 0) {
							name = name.left(p);
						}
					}
				}
				break;
			}
		}
		const String header = kept_attrs + _clean(hs, p_ch.header_end);
		if (p_ch.kind == Chunk::SEMI || p_ch.kind == Chunk::ARROW || p_ch.kind == Chunk::INIT) {
			lines.push_back(header + ";"); // `record R(int X);`
			return;
		}
		if (kind == "enum") {
			String body = src.clean.substr(p_ch.body_start, p_ch.body_end - p_ch.body_start);
			// Attributes on enum members do not matter for a stub.
			String stripped;
			int depth = 0;
			for (int i = 0; i < body.length(); i++) {
				if (body[i] == '[' && depth == 0) {
					depth = 1;
					continue;
				}
				if (depth > 0) {
					if (body[i] == '[') {
						depth++;
					} else if (body[i] == ']') {
						depth--;
					}
					continue;
				}
				stripped += String::chr(body[i]);
			}
			lines.push_back(header + " { " + _flatten(stripped) + " }");
			return;
		}
		if (kind == "interface") {
			lines.push_back(header + " { " + _flatten(src.clean.substr(p_ch.body_start, p_ch.body_end - p_ch.body_start)) + " }");
			return;
		}
		Container c;
		c.name = name;
		c.path = p_outer.path.is_empty() ? name : p_outer.path + "." + name;
		lines.push_back(header + " {");
		_members(p_ch.body_start, p_ch.body_end, c, kind == "struct" || header.contains(" struct "), p_depth);
		lines.push_back("}");
	}

	// Top level: usings, namespaces, types.
	void _top(int p_from, int p_to, const Container &p_c, int p_depth) {
		int pos = p_from;
		while (pos < p_to) {
			pos = _skip_ws(pos);
			if (pos >= p_to) {
				break;
			}
			if (src.code[pos] == ';') {
				pos++;
				continue;
			}
			const Chunk ch = _chunk(pos, p_to);
			if (ch.kind == Chunk::NONE) {
				break;
			}
			const int hs = _skip_attributes(ch.start, ch.header_end, nullptr);
			if (hs >= ch.header_end) {
				pos = MAX(ch.end, pos + 1);
				continue;
			}
			const String head = _flatten(src.code.substr(hs, ch.header_end - hs));
			if (head.begins_with("using ") || head.begins_with("global using ")) {
				// `using Alias = Type;` has an `=`: keep the whole directive.
				lines.push_back(ch.kind == Chunk::INIT ? _clean(hs, ch.end) : _clean(hs, ch.header_end) + ";");
			} else if (head.begins_with("namespace ")) {
				if (ch.kind == Chunk::BODY) {
					lines.push_back(_clean(hs, ch.header_end) + " {");
					_top(ch.body_start, ch.body_end, p_c, p_depth + 1);
					lines.push_back("}");
				} else {
					// A file scoped namespace covers the rest of the file.
					lines.push_back(_clean(hs, ch.header_end) + ";");
					_top(ch.end, p_to, p_c, p_depth + 1);
					return;
				}
			} else if (head.begins_with("delegate ") || head.contains(" delegate ")) {
				lines.push_back(_clean(hs, ch.header_end) + ";");
			} else {
				bool type_decl = false;
				const Vector<Word> words = _words(hs, ch.header_end);
				for (int i = 0; i < words.size() && !type_decl; i++) {
					const String w = _word(words[i]);
					if (w.contains("(") || w == ":" || w == "where") {
						break;
					}
					type_decl = _in(w, { "class", "struct", "interface", "enum", "record" });
				}
				if (type_decl) {
					_type(ch, p_c, p_depth);
				}
			}
			pos = MAX(ch.end, pos + 1);
		}
	}
};

} // namespace

String UnityScriptStub::make(const String &p_source) {
	const Source src = _blank(_preprocess(p_source));
	Stubber stubber(src);
	Container top;
	stubber._top(0, src.code.length(), top, 0);
	bool has_type = false;
	for (const String &l : stubber.lines) {
		if (l.contains(" class ") || l.contains(" struct ") || l.contains(" enum ") || l.contains(" interface ") || l.begins_with("class ") || l.begins_with("struct ") || l.begins_with("enum ") || l.begins_with("interface ") || l.contains(" record ") || l.begins_with("record ") || l.begins_with("public ") || l.begins_with("internal ")) {
			has_type = true;
		}
	}
	if (!has_type) {
		return String();
	}
	String out = "// [unity_import] stub: this script did not compile, its types and member signatures are kept, the members do nothing.\n";
	for (const String &l : stubber.lines) {
		out += l + "\n";
	}
	return out;
}
