/**************************************************************************/
/*  unity_yaml.cpp                                                        */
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

#include "unity_yaml.h"

#include "core/io/file_access.h"
#include "core/math/color.h"
#include "core/math/quaternion.h"

namespace {

struct Line {
	int indent = 0;
	String text;
};

bool is_dec_digit(char32_t c) {
	return c >= '0' && c <= '9';
}

// Strict number detection. Hex GUIDs and names like "007" must stay strings.
Variant scalar_from_plain(const String &p_raw) {
	String t = p_raw.strip_edges();
	const int len = t.length();
	if (len == 0) {
		return String();
	}
	if (t == "inf" || t == ".inf") {
		return Math::INF;
	}
	if (t == "-inf" || t == "-.inf") {
		return -Math::INF;
	}
	if (t == "nan" || t == ".nan") {
		return Math::NaN;
	}

	int i = 0;
	if (t[0] == '-') {
		i = 1;
	}
	if (i >= len || !is_dec_digit(t[i])) {
		return t;
	}
	int digits_start = i;
	while (i < len && is_dec_digit(t[i])) {
		i++;
	}
	const int int_digits = i - digits_start;
	if (i == len) {
		if (int_digits > 18 || (int_digits > 1 && t[digits_start] == '0')) {
			return t;
		}
		return t.to_int();
	}
	bool is_float = false;
	if (t[i] == '.') {
		i++;
		int frac_start = i;
		while (i < len && is_dec_digit(t[i])) {
			i++;
		}
		if (i == frac_start) {
			return t;
		}
		is_float = true;
	}
	if (i < len && (t[i] == 'e' || t[i] == 'E')) {
		i++;
		if (i < len && (t[i] == '+' || t[i] == '-')) {
			i++;
		} else if (!is_float) {
			return t; // Plain "12e5" is more likely a GUID fragment.
		}
		int exp_start = i;
		while (i < len && is_dec_digit(t[i])) {
			i++;
		}
		if (i == exp_start) {
			return t;
		}
		is_float = true;
	}
	if (i != len || !is_float) {
		return t;
	}
	return t.to_float();
}

int hex_value(char32_t c) {
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	}
	return -1;
}

// Parses a quoted scalar starting at p_i (which points at the quote). Advances p_i past the closing quote.
// Returns false if the quote is not closed.
bool parse_quoted(const String &p_s, int &p_i, String &r_out) {
	const char32_t quote = p_s[p_i];
	const int len = p_s.length();
	p_i++;
	String out;
	while (p_i < len) {
		char32_t c = p_s[p_i];
		if (quote == '\'') {
			if (c == '\'') {
				if (p_i + 1 < len && p_s[p_i + 1] == '\'') {
					out += '\'';
					p_i += 2;
					continue;
				}
				p_i++;
				r_out = out;
				return true;
			}
			out += c;
			p_i++;
		} else {
			if (c == '"') {
				p_i++;
				r_out = out;
				return true;
			}
			if (c == '\\' && p_i + 1 < len) {
				char32_t n = p_s[p_i + 1];
				p_i += 2;
				switch (n) {
					case 'n':
						out += '\n';
						break;
					case 't':
						out += '\t';
						break;
					case 'r':
						out += '\r';
						break;
					case '0':
						out += (char32_t)0;
						break;
					case 'x':
					case 'u':
					case 'U': {
						int count = n == 'x' ? 2 : (n == 'u' ? 4 : 8);
						uint32_t v = 0;
						int got = 0;
						while (got < count && p_i < len && hex_value(p_s[p_i]) >= 0) {
							v = v * 16 + hex_value(p_s[p_i]);
							p_i++;
							got++;
						}
						out += (char32_t)v;
					} break;
					default:
						out += n;
						break;
				}
				continue;
			}
			out += c;
			p_i++;
		}
	}
	return false;
}

// Position of the key separator (": " or trailing ':') outside of quotes and flow collections, or -1.
int find_key_separator(const String &p_text) {
	const int len = p_text.length();
	int i = 0;
	if (len > 0 && (p_text[0] == '"' || p_text[0] == '\'')) {
		String ignored;
		int j = 0;
		if (!parse_quoted(p_text, j, ignored)) {
			return -1;
		}
		i = j;
	}
	int depth = 0;
	for (; i < len; i++) {
		char32_t c = p_text[i];
		if (c == '{' || c == '[') {
			depth++;
		} else if (c == '}' || c == ']') {
			depth--;
		} else if (c == ':' && depth == 0 && (i + 1 == len || p_text[i + 1] == ' ')) {
			return i;
		}
	}
	return -1;
}

bool is_seq_item(const String &p_text) {
	return p_text == "-" || p_text.begins_with("- ");
}

String unquote_key(const String &p_key) {
	String k = p_key.strip_edges();
	if (k.length() >= 2 && (k[0] == '"' || k[0] == '\'')) {
		int i = 0;
		String out;
		if (parse_quoted(k, i, out)) {
			return out;
		}
	}
	return k;
}

void skip_ws(const String &p_s, int &p_i) {
	while (p_i < p_s.length() && (p_s[p_i] == ' ' || p_s[p_i] == '\t')) {
		p_i++;
	}
}

Variant parse_flow(const String &p_s, int &p_i, bool p_in_flow) {
	skip_ws(p_s, p_i);
	const int len = p_s.length();
	if (p_i >= len) {
		return String();
	}
	const char32_t c = p_s[p_i];
	if (c == '{') {
		Dictionary d;
		p_i++;
		while (p_i < len) {
			skip_ws(p_s, p_i);
			if (p_i >= len) {
				break;
			}
			if (p_s[p_i] == '}') {
				p_i++;
				break;
			}
			if (p_s[p_i] == ',') {
				p_i++;
				continue;
			}
			// Key.
			String key;
			if (p_s[p_i] == '"' || p_s[p_i] == '\'') {
				if (!parse_quoted(p_s, p_i, key)) {
					break;
				}
			} else {
				int start = p_i;
				while (p_i < len && p_s[p_i] != ':' && p_s[p_i] != ',' && p_s[p_i] != '}') {
					p_i++;
				}
				key = p_s.substr(start, p_i - start).strip_edges();
			}
			skip_ws(p_s, p_i);
			Variant value = String();
			if (p_i < len && p_s[p_i] == ':') {
				p_i++;
				value = parse_flow(p_s, p_i, true);
			}
			d[key] = value;
		}
		return d;
	}
	if (c == '[') {
		Array a;
		p_i++;
		while (p_i < len) {
			skip_ws(p_s, p_i);
			if (p_i >= len) {
				break;
			}
			if (p_s[p_i] == ']') {
				p_i++;
				break;
			}
			if (p_s[p_i] == ',') {
				p_i++;
				continue;
			}
			const int before = p_i;
			a.push_back(parse_flow(p_s, p_i, true));
			if (p_i == before) {
				// A stray closing bracket of another kind ends the plain scalar without consuming it.
				p_i++;
			}
		}
		return a;
	}
	if (c == '"' || c == '\'') {
		String out;
		parse_quoted(p_s, p_i, out);
		return out;
	}
	int start = p_i;
	if (p_in_flow) {
		while (p_i < len && p_s[p_i] != ',' && p_s[p_i] != '}' && p_s[p_i] != ']') {
			p_i++;
		}
	} else {
		p_i = len;
	}
	return scalar_from_plain(p_s.substr(start, p_i - start));
}

void split_lines(const String &p_body, Vector<Line> &r_lines) {
	const Vector<String> raw = p_body.split("\n", false);
	for (const String &r : raw) {
		String line = r;
		if (line.ends_with("\r")) {
			line = line.substr(0, line.length() - 1);
		}
		int indent = 0;
		while (indent < line.length() && line[indent] == ' ') {
			indent++;
		}
		String text = line.substr(indent).strip_edges(false, true);
		if (text.is_empty() || text.begins_with("#")) {
			continue;
		}
		Line l;
		l.indent = indent;
		l.text = text;
		r_lines.push_back(l);
	}
}

bool quote_is_closed(const String &p_text) {
	int i = 0;
	String ignored;
	return parse_quoted(p_text, i, ignored);
}

// Parses the inline part of a value. Quoted scalars that continue over several lines are joined.
Variant parse_value_text(Vector<Line> &p_lines, int &p_pos, const String &p_value, int p_parent_indent) {
	String v = p_value;
	if (v.begins_with("\"") || v.begins_with("'")) {
		while (!quote_is_closed(v) && p_pos < p_lines.size()) {
			v += " " + p_lines[p_pos].text;
			p_pos++;
		}
		int i = 0;
		String out;
		if (parse_quoted(v, i, out)) {
			return out;
		}
		return v;
	}
	if (v.begins_with("{") || v.begins_with("[")) {
		// A long flow collection can continue on the next lines until its brackets are balanced.
		auto balance = [](const String &p_text) {
			int depth = 0;
			bool in_quote = false;
			for (int c = 0; c < p_text.length(); c++) {
				const char32_t ch = p_text[c];
				if (ch == '"') {
					in_quote = !in_quote;
				} else if (!in_quote && (ch == '{' || ch == '[')) {
					depth++;
				} else if (!in_quote && (ch == '}' || ch == ']')) {
					depth--;
				}
			}
			return depth;
		};
		while (balance(v) > 0 && p_pos < p_lines.size() && p_lines[p_pos].indent > p_parent_indent) {
			v += " " + p_lines[p_pos].text;
			p_pos++;
		}
		int i = 0;
		return parse_flow(v, i, false);
	}
	// A long plain scalar continues on the following, more indented lines (Unity wraps long strings); they are joined with a space.
	// Without this the continuation lines would end the enclosing block and everything after them would be lost.
	while (p_pos < p_lines.size() && p_lines[p_pos].indent > p_parent_indent && !p_value.is_empty()) {
		v += " " + p_lines[p_pos].text;
		p_pos++;
	}
	return scalar_from_plain(v);
}

Variant parse_block(Vector<Line> &p_lines, int &p_pos, int p_indent);

Variant parse_sequence(Vector<Line> &p_lines, int &p_pos, int p_indent) {
	Array result;
	while (p_pos < p_lines.size() && p_lines[p_pos].indent == p_indent && is_seq_item(p_lines[p_pos].text)) {
		const String text = p_lines[p_pos].text;
		int offset = 1;
		while (offset < text.length() && text[offset] == ' ') {
			offset++;
		}
		const String rest = text.substr(offset);
		if (rest.is_empty()) {
			p_pos++;
			if (p_pos < p_lines.size() && p_lines[p_pos].indent > p_indent) {
				result.push_back(parse_block(p_lines, p_pos, p_lines[p_pos].indent));
			} else {
				result.push_back(String());
			}
		} else if (!rest.begins_with("{") && !rest.begins_with("[") && !rest.begins_with("\"") && !rest.begins_with("'") && find_key_separator(rest) >= 0) {
			// Inline start of a block map: the following keys are indented to the column of the first key.
			p_lines.write[p_pos].indent = p_indent + offset;
			p_lines.write[p_pos].text = rest;
			result.push_back(parse_block(p_lines, p_pos, p_indent + offset));
		} else {
			p_pos++;
			result.push_back(parse_value_text(p_lines, p_pos, rest, p_indent));
		}
	}
	return result;
}

Variant parse_map(Vector<Line> &p_lines, int &p_pos, int p_indent) {
	Dictionary result;
	while (p_pos < p_lines.size() && p_lines[p_pos].indent == p_indent && !is_seq_item(p_lines[p_pos].text)) {
		const String text = p_lines[p_pos].text;
		const int sep = find_key_separator(text);
		if (sep < 0) {
			p_pos++;
			continue;
		}
		const String key = unquote_key(text.substr(0, sep));
		const String rest = text.substr(sep + 1).strip_edges();
		p_pos++;
		Variant value;
		if (rest.is_empty()) {
			if (p_pos < p_lines.size() && p_lines[p_pos].indent > p_indent) {
				value = parse_block(p_lines, p_pos, p_lines[p_pos].indent);
			} else if (p_pos < p_lines.size() && p_lines[p_pos].indent == p_indent && is_seq_item(p_lines[p_pos].text)) {
				value = parse_sequence(p_lines, p_pos, p_indent);
			} else {
				value = String();
			}
		} else if (rest == "|" || rest == ">" || rest == "|-" || rest == ">-") {
			String out;
			const String joiner = rest.begins_with("|") ? "\n" : " ";
			while (p_pos < p_lines.size() && p_lines[p_pos].indent > p_indent) {
				if (!out.is_empty()) {
					out += joiner;
				}
				out += p_lines[p_pos].text;
				p_pos++;
			}
			value = out;
		} else {
			value = parse_value_text(p_lines, p_pos, rest, p_indent);
		}
		result[key] = value;
	}
	return result;
}

Variant parse_block(Vector<Line> &p_lines, int &p_pos, int p_indent) {
	if (p_pos >= p_lines.size()) {
		return Variant();
	}
	if (is_seq_item(p_lines[p_pos].text)) {
		return parse_sequence(p_lines, p_pos, p_indent);
	}
	if (find_key_separator(p_lines[p_pos].text) >= 0) {
		return parse_map(p_lines, p_pos, p_indent);
	}
	const String text = p_lines[p_pos].text;
	p_pos++;
	return parse_value_text(p_lines, p_pos, text, p_indent - 1);
}

Variant parse_body(const String &p_body, int *r_unparsed = nullptr) {
	Vector<Line> lines;
	split_lines(p_body, lines);
	if (lines.is_empty()) {
		return Dictionary();
	}
	int pos = 0;
	Variant v = parse_block(lines, pos, lines[0].indent);
	if (r_unparsed) {
		*r_unparsed = lines.size() - pos;
	}
	return v;
}

} // namespace

Variant UnityYAML::parse_inline(const String &p_text) {
	int i = 0;
	return parse_flow(p_text, i, false);
}

Dictionary UnityYAML::parse_map(const String &p_text) {
	Variant v = parse_body(p_text);
	if (v.get_type() == Variant::DICTIONARY) {
		return v;
	}
	return Dictionary();
}

Dictionary UnityYAML::parse_map_file(const String &p_path) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ, &err);
	if (f.is_null()) {
		return Dictionary();
	}
	return parse_map(f->get_as_text());
}

Error UnityYAML::parse_documents(const String &p_text, Vector<Document> &r_docs) {
	const Vector<String> raw = p_text.split("\n", true);

	struct Pending {
		Document doc;
		String body;
		bool has_header = false;
	};
	Vector<Pending> pending;
	Pending current;
	bool started = false;

	for (const String &r : raw) {
		if (r.begins_with("---")) {
			if (started && (current.has_header || !current.body.strip_edges().is_empty())) {
				pending.push_back(current);
			}
			current = Pending();
			started = true;
			current.has_header = true;
			const Vector<String> tokens = r.split(" ", false);
			for (int i = 1; i < tokens.size(); i++) {
				const String &tok = tokens[i];
				if (tok.begins_with("!u!")) {
					current.doc.class_id = tok.substr(3).to_int();
				} else if (tok.begins_with("&")) {
					current.doc.file_id = tok.substr(1).to_int();
				} else if (tok == "stripped") {
					current.doc.stripped = true;
				}
			}
			continue;
		}
		if (r.begins_with("%")) {
			continue; // %YAML / %TAG directives.
		}
		started = true;
		current.body += r;
		current.body += "\n";
	}
	if (started && (current.has_header || !current.body.strip_edges().is_empty())) {
		pending.push_back(current);
	}

	for (const Pending &p : pending) {
		Document doc = p.doc;
		int unparsed = 0;
		Variant top = parse_body(p.body, &unparsed);
		doc.unparsed_lines = unparsed;
		if (top.get_type() == Variant::DICTIONARY) {
			Dictionary d = top;
			if (p.has_header && d.size() == 1) {
				doc.type_name = d.get_key_at_index(0);
				Variant inner = d.get_value_at_index(0);
				if (inner.get_type() == Variant::DICTIONARY) {
					doc.data = inner;
				}
			} else {
				doc.data = d;
			}
		}
		r_docs.push_back(doc);
	}
	return OK;
}

Error UnityYAML::parse_file(const String &p_path, Vector<Document> &r_docs) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ, &err);
	if (f.is_null()) {
		return err;
	}
	return parse_documents(f->get_as_text(), r_docs);
}

double UnityYAML::to_float(const Variant &p_value, double p_default) {
	switch (p_value.get_type()) {
		case Variant::INT:
		case Variant::FLOAT:
			return p_value;
		case Variant::STRING: {
			String s = p_value;
			return s.is_valid_float() ? s.to_float() : p_default;
		}
		default:
			return p_default;
	}
}

int64_t UnityYAML::to_int(const Variant &p_value, int64_t p_default) {
	switch (p_value.get_type()) {
		case Variant::INT:
			return p_value;
		case Variant::FLOAT:
			return (int64_t)(double)p_value;
		case Variant::STRING: {
			String s = p_value;
			return s.is_valid_int() ? s.to_int() : p_default;
		}
		default:
			return p_default;
	}
}

Vector3 UnityYAML::to_vector3(const Variant &p_value, const Vector3 &p_default) {
	if (p_value.get_type() != Variant::DICTIONARY) {
		return p_default;
	}
	Dictionary d = p_value;
	return Vector3(to_float(d.get("x", p_default.x), p_default.x), to_float(d.get("y", p_default.y), p_default.y), to_float(d.get("z", p_default.z), p_default.z));
}

Vector2 UnityYAML::to_vector2(const Variant &p_value, const Vector2 &p_default) {
	if (p_value.get_type() != Variant::DICTIONARY) {
		return p_default;
	}
	Dictionary d = p_value;
	return Vector2(to_float(d.get("x", p_default.x), p_default.x), to_float(d.get("y", p_default.y), p_default.y));
}

Quaternion UnityYAML::to_quaternion(const Variant &p_value) {
	if (p_value.get_type() != Variant::DICTIONARY) {
		return Quaternion();
	}
	Dictionary d = p_value;
	Quaternion q(to_float(d.get("x", 0.0)), to_float(d.get("y", 0.0)), to_float(d.get("z", 0.0)), to_float(d.get("w", 1.0)));
	if (q.length_squared() < CMP_EPSILON) {
		return Quaternion();
	}
	return q.normalized();
}

Color UnityYAML::to_color(const Variant &p_value, const Color &p_default) {
	if (p_value.get_type() != Variant::DICTIONARY) {
		return p_default;
	}
	Dictionary d = p_value;
	return Color(to_float(d.get("r", 1.0), 1.0), to_float(d.get("g", 1.0), 1.0), to_float(d.get("b", 1.0), 1.0), to_float(d.get("a", 1.0), 1.0));
}
