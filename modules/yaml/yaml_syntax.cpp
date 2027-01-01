/**************************************************************************/
/*  yaml_syntax.cpp                                                       */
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

#include "yaml_syntax.h"

#include "core/templates/hash_map.h"
#include "core/templates/vector.h"
#include "core/variant/variant.h"

namespace YAMLImpl {

namespace {

inline bool is_blank(char32_t p_c) {
	return p_c == ' ' || p_c == '\t';
}

inline bool is_blank_or_break(char32_t p_c) {
	return p_c == ' ' || p_c == '\t' || p_c == '\n';
}

inline bool is_flow_indicator(char32_t p_c) {
	return p_c == ',' || p_c == '[' || p_c == ']' || p_c == '{' || p_c == '}';
}

inline bool is_hex_digit(char32_t p_c) {
	return (p_c >= '0' && p_c <= '9') || (p_c >= 'a' && p_c <= 'f') || (p_c >= 'A' && p_c <= 'F');
}

inline int hex_value(char32_t p_c) {
	if (p_c >= '0' && p_c <= '9') {
		return p_c - '0';
	}
	if (p_c >= 'a' && p_c <= 'f') {
		return p_c - 'a' + 10;
	}
	return p_c - 'A' + 10;
}

// The anchors, tag and the position of the properties in front of a node.
struct Props {
	bool has_anchor = false;
	String anchor;
	bool has_tag = false;
	String tag;
	int tag_line = 0;
	int tag_column = 0;

	bool any() const { return has_anchor || has_tag; }
};

enum PlainStop {
	STOP_END_OF_LINE,
	STOP_COLON,
	STOP_COMMENT,
	STOP_FLOW,
};

// Counts the collections that are open at this point.
struct DepthScope {
	int &depth;
	explicit DepthScope(int &p_depth) :
			depth(p_depth) {
		depth++;
	}
	~DepthScope() { depth--; }
};

class SyntaxParser {
	const char32_t *s;
	int n;
	LocalVector<int> line_starts;
	SyntaxStream &out;
	int max_depth;

	int depth = 0;
	int pos = 0;
	// Inside [ ] or { }: how many levels, and how far a continuation line has to be indented.
	int flow_depth = 0;
	int flow_min_indent = 0;
	HashMap<String, String> tag_handles;
	// The column of the block list that was parsed last, to explain indentation errors.
	int last_seq_column = -1;
	// The indentation of the block node that is being parsed (-1 at the top of a document).
	int current_block_indent = -1;

	bool failed = false;
	SyntaxError error;

	// ---- positions ----

	int line_index(int p_pos) const {
		int lo = 0;
		int hi = (int)line_starts.size() - 1;
		while (lo < hi) {
			const int mid = (lo + hi + 1) / 2;
			if (line_starts[mid] <= p_pos) {
				lo = mid;
			} else {
				hi = mid - 1;
			}
		}
		return lo;
	}
	int line_of(int p_pos) const { return line_index(p_pos) + 1; }
	int col0(int p_pos) const { return p_pos - line_starts[line_index(p_pos)]; }

	int fail(int p_pos, const String &p_message) {
		if (!failed) {
			failed = true;
			error.message = p_message;
			error.line = line_of(p_pos);
			error.column = col0(p_pos) + 1;
		}
		return -1;
	}

	// ---- characters ----

	char32_t at(int p_pos) const { return p_pos < n ? s[p_pos] : 0; }
	bool blank_or_end(int p_pos) const { return p_pos >= n || is_blank_or_break(s[p_pos]); }
	bool is_seq_entry(int p_pos) const { return at(p_pos) == '-' && blank_or_end(p_pos + 1); }

	// "---" or "..." at the start of a line, followed by a blank or the end.
	bool is_marker_at(int p_pos) const {
		if (p_pos + 3 > n) {
			return false;
		}
		if (!(p_pos == 0 || s[p_pos - 1] == '\n')) {
			return false;
		}
		const char32_t a = s[p_pos];
		if (!((a == '-' || a == '.') && s[p_pos + 1] == a && s[p_pos + 2] == a)) {
			return false;
		}
		return blank_or_end(p_pos + 3);
	}
	bool at_end_or_marker(int p_pos) const { return p_pos >= n || is_marker_at(p_pos); }

	// Is the token at p_pos the first thing on its line?
	bool first_on_line(int p_pos) const {
		int i = p_pos - 1;
		while (i >= 0 && is_blank(s[i])) {
			i--;
		}
		return i < 0 || s[i] == '\n';
	}

	// ---- nodes ----

	int new_node(SyntaxNode::Kind p_kind, int p_pos) {
		SyntaxNode node;
		node.kind = p_kind;
		node.line = line_of(p_pos);
		node.column = col0(p_pos) + 1;
		out.nodes.push_back(node);
		return (int)out.nodes.size() - 1;
	}

	void apply_props(int p_node, const Props &p_props) {
		if (p_node < 0) {
			return;
		}
		SyntaxNode &node = out.nodes[p_node];
		if (p_props.has_anchor) {
			node.anchor = p_props.anchor;
			node.has_anchor = true;
		}
		if (p_props.has_tag) {
			node.tag = p_props.tag;
			node.tag_line = p_props.tag_line;
			node.tag_column = p_props.tag_column;
		}
	}

	int empty_node(int p_pos, const Props &p_props) {
		const int node = new_node(SyntaxNode::SCALAR, p_pos);
		apply_props(node, p_props);
		return node;
	}

	// ---- whitespace and comments ----

	// Skips blanks, comments and line breaks. r_crossed tells whether a line break was passed.
	bool skip_separation(bool &r_crossed) {
		r_crossed = false;
		while (true) {
			const bool at_line_start = pos == 0 || s[pos - 1] == '\n';
			const int blank_start = pos;
			int tab_pos = -1;
			while (pos < n && is_blank(s[pos])) {
				if (s[pos] == '\t' && tab_pos < 0) {
					tab_pos = pos;
				}
				pos++;
			}
			if (pos >= n) {
				return true;
			}
			const char32_t c = s[pos];
			if (c == '#') {
				if (pos > blank_start || pos == 0 || is_blank_or_break(s[pos - 1])) {
					while (pos < n && s[pos] != '\n') {
						pos++;
					}
					continue;
				}
				return true; // glued to the text before it: not a comment
			}
			if (c == '\n') {
				pos++;
				r_crossed = true;
				continue;
			}
			if (tab_pos >= 0 && at_line_start && tab_pos == blank_start) {
				// A line that starts with a tab. After at least one space the tab only separates (a tab is not indentation),
				// and where nothing has to be indented (the top of a document, or a [ ] there) it is fine before a flow collection.
				const bool nothing_to_indent = flow_depth > 0 ? flow_min_indent <= 0 : (current_block_indent < 0 && (c == '[' || c == '{'));
				if (!nothing_to_indent) {
					fail(pos, "found a tab character in the indentation of this line; YAML indentation must use spaces");
					return false;
				}
			}
			return true;
		}
	}

	// Like skip_separation, inside [ ] and { }: continuation lines must be indented and can't hold a document marker.
	bool skip_flow_separation() {
		bool crossed;
		if (!skip_separation(crossed)) {
			return false;
		}
		if (pos < n && first_on_line(pos)) {
			if (is_marker_at(pos)) {
				fail(pos, "a document marker can't appear inside a [ ] or { } collection (is a closing bracket missing?)");
				return false;
			}
			if (col0(pos) < flow_min_indent && s[pos] != ']' && s[pos] != '}') {
				fail(pos, vformat("this line is inside [ ] or { } and must be indented more than the line that opened it (at least %d spaces)", flow_min_indent));
				return false;
			}
		}
		return true;
	}

	// A tab in the blanks in front of p_pos on its line: what starts a block list or mapping here would be indented with a tab.
	bool tab_before(int p_pos) const {
		for (int i = p_pos - 1; i >= 0 && is_blank(s[i]); i--) {
			if (s[i] == '\t') {
				return true;
			}
		}
		return false;
	}

	bool fail_block_tab(int p_pos) {
		fail(p_pos, "found a tab character before the start of a list or mapping; YAML indentation must use spaces");
		return false;
	}

	void skip_blanks() {
		while (pos < n && is_blank(s[pos])) {
			pos++;
		}
	}

	// ---- properties ----

	static String percent_decode(const String &p_text) {
		if (!p_text.contains("%")) {
			return p_text;
		}
		CharString bytes;
		const CharString utf8 = p_text.utf8();
		for (int i = 0; i < utf8.length(); i++) {
			if (utf8[i] == '%' && i + 2 < utf8.length() + 0 && is_hex_digit(utf8[i + 1]) && is_hex_digit(utf8[i + 2])) {
				bytes += (char)(hex_value(utf8[i + 1]) * 16 + hex_value(utf8[i + 2]));
				i += 2;
			} else {
				bytes += utf8[i];
			}
		}
		return String::utf8(bytes.get_data(), bytes.length());
	}

	// A tag suffix can't hold '!' and every '%' must start a two-digit escape.
	bool check_tag_suffix(const String &p_suffix, int p_start) {
		for (int i = 0; i < p_suffix.length(); i++) {
			if (p_suffix[i] == '!') {
				fail(p_start, "a tag can't contain '!' after its handle (write '!!name', '!name!suffix' or '!<verbatim>')");
				return false;
			}
			if (p_suffix[i] == '%' && !(i + 2 < p_suffix.length() + 0 && is_hex_digit(p_suffix[i + 1]) && is_hex_digit(p_suffix[i + 2]))) {
				fail(p_start, "invalid %-escape in tag (expected two hexadecimal digits)");
				return false;
			}
		}
		return true;
	}

	bool parse_tag(Props &r_props) {
		const int start = pos;
		r_props.tag_line = line_of(pos);
		r_props.tag_column = col0(pos) + 1;
		pos++; // '!'
		String tag;
		if (at(pos) == '<') {
			int e = pos + 1;
			while (e < n && s[e] != '>' && !is_blank_or_break(s[e])) {
				e++;
			}
			if (e >= n || s[e] != '>') {
				fail(start, "this verbatim tag '!<...>' is not closed");
				return false;
			}
			if (e == pos + 1) {
				fail(start, "this verbatim tag '!<>' is empty");
				return false;
			}
			tag = percent_decode(String::utf32(Span<char32_t>(s + pos + 1, e - pos - 1)));
			pos = e + 1;
		} else {
			int e = pos;
			int second_bang = -1;
			while (e < n && !is_blank_or_break(s[e]) && !is_flow_indicator(s[e])) {
				if (s[e] == '!' && second_bang < 0) {
					second_bang = e;
				}
				e++;
			}
			if (e == pos) {
				tag = "!"; // the non-specific tag
			} else if (s[pos] == '!') {
				const String suffix = String::utf32(Span<char32_t>(s + pos + 1, e - pos - 1));
				if (suffix.is_empty()) {
					fail(start, "a tag needs a name after '!!'");
					return false;
				}
				if (!check_tag_suffix(suffix, start)) {
					return false;
				}
				const String *prefix = tag_handles.getptr("!!");
				tag = (prefix ? *prefix : String("tag:yaml.org,2002:")) + percent_decode(suffix);
			} else if (second_bang >= 0) {
				const String handle = "!" + String::utf32(Span<char32_t>(s + pos, second_bang - pos + 1));
				const String *prefix = tag_handles.getptr(handle);
				if (!prefix) {
					fail(start, vformat("undefined tag handle '%s' (declare it with a %%TAG directive)", handle));
					return false;
				}
				const String suffix = String::utf32(Span<char32_t>(s + second_bang + 1, e - second_bang - 1));
				if (suffix.is_empty()) {
					fail(start, vformat("a tag needs a name after '%s'", handle));
					return false;
				}
				if (!check_tag_suffix(suffix, start)) {
					return false;
				}
				tag = *prefix + percent_decode(suffix);
			} else {
				const String suffix = String::utf32(Span<char32_t>(s + pos, e - pos));
				if (!check_tag_suffix(suffix, start)) {
					return false;
				}
				const String *prefix = tag_handles.getptr("!");
				tag = (prefix ? *prefix : String("!")) + percent_decode(suffix);
			}
			pos = e;
		}
		r_props.tag = tag;
		r_props.has_tag = true;
		return true;
	}

	// Whether the properties that start at p_pos (on a line below the ones parsed so far) repeat an anchor or a tag:
	// then they are the properties of a key below a mapping that got the first ones ("!!map" / "&a !!str key: v").
	bool props_repeat(int p_pos, const Props &p_props) const {
		bool anchor = p_props.has_anchor;
		bool tag = p_props.has_tag;
		int i = p_pos;
		while (i < n && (s[i] == '&' || s[i] == '!')) {
			bool &seen = s[i] == '&' ? anchor : tag;
			if (seen) {
				return true;
			}
			seen = true;
			while (i < n && !is_blank_or_break(s[i])) {
				i++;
			}
			while (i < n && is_blank(s[i])) {
				i++;
			}
		}
		return false;
	}

	// Anchors and tags in front of a node; they can be spread over several lines.
	bool parse_props(Props &r_props) {
		while (pos < n) {
			const char32_t c = s[pos];
			if (c == '&') {
				if (r_props.has_anchor) {
					fail(pos, "a node can have only one anchor");
					return false;
				}
				const int start = pos;
				pos++;
				int e = pos;
				while (e < n && !(blank_or_end(e) || is_flow_indicator(s[e]))) {
					e++;
				}
				if (e == pos) {
					fail(start, "an anchor needs a name after '&'");
					return false;
				}
				r_props.anchor = String::utf32(Span<char32_t>(s + pos, e - pos));
				r_props.has_anchor = true;
				pos = e;
			} else if (c == '!') {
				if (r_props.has_tag) {
					fail(pos, "a node can have only one tag");
					return false;
				}
				if (!parse_tag(r_props)) {
					return false;
				}
			} else {
				break;
			}
			if (pos < n && !is_blank_or_break(s[pos]) && !(flow_depth > 0 && (s[pos] == ',' || s[pos] == ']' || s[pos] == '}'))) {
				fail(pos, c == '&' ? "expected a space after the anchor name" : "expected a space after the tag");
				return false;
			}
			const int save = pos;
			skip_blanks();
			if (pos < n && ((s[pos] == '&' && !r_props.has_anchor) || (s[pos] == '!' && !r_props.has_tag))) {
				continue;
			}
			if (pos < n && (s[pos] == '\n' || s[pos] == '#')) {
				bool crossed;
				if (!skip_separation(crossed)) {
					return false;
				}
				if (crossed && pos < n && ((s[pos] == '&' && !r_props.has_anchor) || (s[pos] == '!' && !r_props.has_tag)) && !props_repeat(pos, r_props) && (flow_depth > 0 || col0(pos) > current_block_indent)) {
					continue;
				}
			}
			pos = save;
			break;
		}
		return true;
	}

	// ---- scalars ----

	bool can_start_plain(int p_pos, bool p_in_flow) const {
		const char32_t c = at(p_pos);
		if (p_pos >= n || is_blank_or_break(c)) {
			return false;
		}
		switch (c) {
			case ',':
			case '[':
			case ']':
			case '{':
			case '}':
			case '#':
			case '&':
			case '*':
			case '!':
			case '|':
			case '>':
			case '\'':
			case '"':
			case '%':
			case '@':
			case '`':
				return false;
			default:
				break;
		}
		if (c == '-' || c == '?' || c == ':') {
			const char32_t d = at(p_pos + 1);
			if (p_pos + 1 >= n || is_blank_or_break(d) || (p_in_flow && is_flow_indicator(d))) {
				return false;
			}
		}
		return true;
	}

	// One line of a plain scalar. r_end is the end of its text (without trailing blanks); r_next is where scanning stopped.
	void scan_plain_line(int p_start, bool p_in_flow, int &r_end, PlainStop &r_stop, int &r_next) const {
		int end = p_start;
		int i = p_start;
		r_stop = STOP_END_OF_LINE;
		while (i < n) {
			const char32_t c = s[i];
			if (c == '\n') {
				break;
			}
			if (c == ':') {
				const char32_t d = at(i + 1);
				if (i + 1 >= n || is_blank_or_break(d) || (p_in_flow && is_flow_indicator(d))) {
					r_stop = STOP_COLON;
					break;
				}
			} else if (c == '#' && (i == p_start || is_blank(s[i - 1]))) {
				r_stop = STOP_COMMENT;
				break;
			} else if (p_in_flow && is_flow_indicator(c)) {
				r_stop = STOP_FLOW;
				break;
			}
			if (!is_blank(c)) {
				end = i + 1;
			}
			i++;
		}
		r_end = end;
		r_next = i;
	}

	// A plain scalar. p_min_indent: continuation lines must be indented at least this much.
	int parse_plain(int p_min_indent, bool p_in_flow, bool &r_ended_at_colon) {
		const int start = pos;
		const int node = new_node(SyntaxNode::SCALAR, start);
		int end;
		PlainStop stop;
		int next;
		scan_plain_line(start, p_in_flow, end, stop, next);
		String text = String::utf32(Span<char32_t>(s + start, end - start));
		int i = next;
		while (stop == STOP_END_OF_LINE && i < n) {
			int q = i;
			int blank_lines = 0;
			int content = -1;
			int content_indent = 0;
			int content_line_start = 0;
			while (q < n && s[q] == '\n') {
				const int line_start = q + 1;
				int r = line_start;
				while (r < n && s[r] == ' ') {
					r++;
				}
				const int indent = r - line_start;
				int r2 = r;
				while (r2 < n && is_blank(s[r2])) {
					r2++;
				}
				if (r2 >= n) {
					q = n;
					break;
				}
				if (s[r2] == '\n') {
					blank_lines++;
					q = r2;
					continue;
				}
				content = r2;
				content_indent = indent;
				content_line_start = line_start;
				break;
			}
			if (content < 0 || is_marker_at(content_line_start)) {
				break;
			}
			if (content_indent < (p_in_flow ? flow_min_indent : p_min_indent) || s[content] == '#') {
				break;
			}
			int seg_end;
			PlainStop seg_stop;
			int seg_next;
			scan_plain_line(content, p_in_flow, seg_end, seg_stop, seg_next);
			if (seg_end == content) {
				break;
			}
			if (blank_lines == 0) {
				text += ' ';
			} else {
				text += String("\n").repeat(blank_lines);
			}
			text += String::utf32(Span<char32_t>(s + content, seg_end - content));
			i = seg_next;
			stop = seg_stop;
		}
		out.nodes[node].text = text;
		pos = i;
		r_ended_at_colon = stop == STOP_COLON;
		return node;
	}

	// The line break at p_pos inside a quoted scalar, and the blank lines that follow it.
	bool fold_quoted_break(int &r_pos, String &r_text, int &r_keep, int p_min_indent, bool p_escaped, int p_open) {
		if (!p_escaped) {
			r_text = r_text.substr(0, r_keep); // blanks before a line break are not part of the text
		}
		int breaks = 0;
		while (true) {
			r_pos++; // the line break
			breaks++;
			int r = r_pos;
			while (r < n && s[r] == ' ') {
				r++;
			}
			const int indent = r - r_pos;
			int r2 = r;
			while (r2 < n && is_blank(s[r2])) {
				r2++;
			}
			if (r2 < n && s[r2] == '\n') {
				r_pos = r2;
				continue;
			}
			if (r2 >= n) {
				fail(p_open, "the closing quote is missing: expected the quote before the end of the file");
				return false;
			}
			if (is_marker_at(r_pos)) {
				fail(r_pos, "the closing quote is missing: a document marker ('---' or '...') ended the text");
				return false;
			}
			if (indent < p_min_indent) {
				fail(r_pos, vformat("the closing quote is missing: this line isn't indented enough to continue the quoted text that starts on line %d (indent it, or close the quote)", line_of(p_open)));
				return false;
			}
			r_pos = r2;
			break;
		}
		if (p_escaped) {
			r_text += String("\n").repeat(breaks - 1);
		} else if (breaks == 1) {
			r_text += ' ';
		} else {
			r_text += String("\n").repeat(breaks - 1);
		}
		r_keep = r_text.length();
		return true;
	}

	bool parse_escape(int &r_pos, String &r_text) {
		const char32_t e = at(r_pos + 1);
		int len = 2;
		char32_t v = 0;
		switch (e) {
			case '0':
				fail(r_pos, "the escape \\0 (NUL) can't be stored in a text value");
				return false;
			case 'a':
				v = 7;
				break;
			case 'b':
				v = 8;
				break;
			case 't':
			case '\t':
				v = 9;
				break;
			case 'n':
				v = 10;
				break;
			case 'v':
				v = 11;
				break;
			case 'f':
				v = 12;
				break;
			case 'r':
				v = 13;
				break;
			case 'e':
				v = 27;
				break;
			case ' ':
				v = ' ';
				break;
			case '"':
				v = '"';
				break;
			case '/':
				v = '/';
				break;
			case '\\':
				v = '\\';
				break;
			case 'N':
				v = 0x85;
				break;
			case '_':
				v = 0xA0;
				break;
			case 'L':
				v = 0x2028;
				break;
			case 'P':
				v = 0x2029;
				break;
			case 'x':
			case 'u':
			case 'U': {
				const int digits = e == 'x' ? 2 : (e == 'u' ? 4 : 8);
				uint32_t code = 0;
				for (int k = 0; k < digits; k++) {
					const char32_t h = at(r_pos + 2 + k);
					if (r_pos + 2 + k >= n || !is_hex_digit(h)) {
						fail(r_pos, vformat("the escape '\\%c' needs %d hex digits", e, digits));
						return false;
					}
					code = code * 16 + hex_value(h);
				}
				if (code == 0) {
					fail(r_pos, "the escape for U+0000 (NUL) can't be stored in a text value");
					return false;
				}
				if (code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) {
					fail(r_pos, vformat("U+%X is not a valid character", code));
					return false;
				}
				v = code;
				len = 2 + digits;
				break;
			}
			default:
				fail(r_pos + 1, vformat("unknown escape sequence '\\%s' in a double-quoted string (use '\\\\' for a backslash)", e == 0 ? String("") : String::chr(e)));
				return false;
		}
		r_text += v;
		r_pos += len;
		return true;
	}

	int parse_quoted(bool p_double, int p_min_indent) {
		const int start = pos;
		const int node = new_node(SyntaxNode::SCALAR, start);
		out.nodes[node].style = p_double ? SyntaxNode::STYLE_DOUBLE_QUOTED : SyntaxNode::STYLE_SINGLE_QUOTED;
		String text;
		int keep = 0;
		int p = start + 1;
		while (true) {
			if (p >= n) {
				return fail(start, vformat("the closing quote is missing: expected %s before the end of the file", p_double ? "'\"'" : "\"'\""));
			}
			const char32_t c = s[p];
			if (!p_double && c == '\'') {
				if (at(p + 1) == '\'') {
					text += '\'';
					keep = text.length();
					p += 2;
					continue;
				}
				p++;
				break;
			}
			if (p_double && c == '"') {
				p++;
				break;
			}
			if (p_double && c == '\\') {
				if (at(p + 1) == '\n') {
					p++;
					if (!fold_quoted_break(p, text, keep, p_min_indent, true, start)) {
						return -1;
					}
					continue;
				}
				if (!parse_escape(p, text)) {
					return -1;
				}
				keep = text.length();
				continue;
			}
			if (c == '\n') {
				if (!fold_quoted_break(p, text, keep, p_min_indent, false, start)) {
					return -1;
				}
				continue;
			}
			text += c;
			if (!is_blank(c)) {
				keep = text.length();
			}
			p++;
		}
		out.nodes[node].text = text;
		pos = p;
		return node;
	}

	int parse_block_scalar(int p_parent_indent) {
		const int start = pos;
		const bool literal = s[pos] == '|';
		const int node = new_node(SyntaxNode::SCALAR, start);
		out.nodes[node].style = literal ? SyntaxNode::STYLE_LITERAL : SyntaxNode::STYLE_FOLDED;
		pos++;
		int indent_indicator = 0;
		int chomp = 0; // -1 strip, 0 clip, 1 keep
		bool chomp_given = false;
		for (int k = 0; k < 2; k++) {
			const char32_t c = at(pos);
			if (c == '+' || c == '-') {
				if (chomp_given) {
					return fail(pos, "a block scalar header can have only one '+' or '-'");
				}
				chomp_given = true;
				chomp = c == '+' ? 1 : -1;
				pos++;
			} else if (c >= '1' && c <= '9') {
				if (indent_indicator != 0) {
					return fail(pos, "a block scalar header can have only one indentation digit");
				}
				indent_indicator = c - '0';
				pos++;
			} else if (c == '0') {
				return fail(pos, "the indentation digit of a block scalar can't be 0");
			} else {
				break;
			}
		}
		const int blank_start = pos;
		skip_blanks();
		if (pos < n && s[pos] == '#') {
			if (pos == blank_start) {
				return fail(pos, "a comment needs a space before the '#'");
			}
			while (pos < n && s[pos] != '\n') {
				pos++;
			}
		}
		if (pos < n && s[pos] != '\n') {
			return fail(pos, "unexpected text after the block scalar header (only an indentation digit, '+' or '-' may follow '|' or '>')");
		}
		if (pos < n) {
			pos++;
		}

		const int min_indent = p_parent_indent + 1;
		int content_indent;
		if (indent_indicator > 0) {
			content_indent = (p_parent_indent < 0 ? 0 : p_parent_indent) + indent_indicator;
		} else {
			int max_blank = 0;
			int found = -1;
			int r = pos;
			while (r < n) {
				int spaces = 0;
				while (r < n && s[r] == ' ') {
					r++;
					spaces++;
				}
				if (r >= n) {
					if (spaces > max_blank) {
						max_blank = spaces;
					}
					break;
				}
				if (s[r] == '\n') {
					if (spaces > max_blank) {
						max_blank = spaces;
					}
					r++;
					continue;
				}
				found = spaces;
				break;
			}
			if (found >= 0 && found >= min_indent) {
				content_indent = found;
				if (max_blank > found) {
					return fail(pos, "a blank line before the text of this block scalar is indented more than the text itself (add an indentation digit such as '|2')");
				}
			} else {
				// No text line follows: lines with only spaces are empty lines, however far they are indented.
				content_indent = MAX(min_indent, max_blank);
			}
		}

		Vector<String> lines;
		Vector<bool> empty;
		int r = pos;
		while (r < n) {
			if (is_marker_at(r)) {
				break;
			}
			int t = r;
			int spaces = 0;
			while (t < n && s[t] == ' ') {
				t++;
				spaces++;
			}
			int le = t;
			while (le < n && s[le] != '\n') {
				le++;
			}
			if (t == le) {
				if (spaces <= content_indent) {
					lines.push_back(String());
					empty.push_back(true);
				} else {
					lines.push_back(String::utf32(Span<char32_t>(s + r + content_indent, spaces - content_indent)));
					empty.push_back(false);
				}
			} else {
				if (spaces < content_indent) {
					if (spaces > p_parent_indent && s[t] != '#') {
						return fail(t, vformat("bad indentation in block scalar: this line is at column %d but the text above starts at column %d", spaces + 1, content_indent + 1));
					}
					break;
				}
				lines.push_back(String::utf32(Span<char32_t>(s + r + content_indent, le - r - content_indent)));
				empty.push_back(false);
			}
			r = le < n ? le + 1 : n;
		}
		pos = r;

		int last_content = -1;
		for (int i = 0; i < lines.size(); i++) {
			if (!empty[i]) {
				last_content = i;
			}
		}
		String text;
		if (last_content >= 0) {
			if (literal) {
				for (int i = 0; i <= last_content; i++) {
					if (i > 0) {
						text += '\n';
					}
					text += lines[i];
				}
			} else {
				bool previous_more_indented = false;
				int pending_empty = 0;
				bool first = true;
				for (int i = 0; i <= last_content; i++) {
					if (empty[i]) {
						pending_empty++;
						continue;
					}
					const String &line = lines[i];
					const bool more_indented = !line.is_empty() && is_blank(line[0]);
					if (first) {
						text += String("\n").repeat(pending_empty);
					} else if (!previous_more_indented && !more_indented) {
						text += pending_empty == 0 ? String(" ") : String("\n").repeat(pending_empty);
					} else {
						text += String("\n").repeat(pending_empty + 1);
					}
					text += line;
					previous_more_indented = more_indented;
					pending_empty = 0;
					first = false;
				}
			}
		}
		// Line breaks after the last text line.
		const int line_count = lines.size();
		int breaks = line_count - (last_content + 1) + (last_content >= 0 ? 1 : 0);
		if (breaks < 0) {
			breaks = 0;
		}
		if (chomp == 1) {
			text += String("\n").repeat(breaks);
		} else if (chomp == 0 && last_content >= 0 && breaks >= 1) {
			text += '\n';
		}
		out.nodes[node].text = text;
		return node;
	}

	// ---- aliases ----

	int parse_alias() {
		const int start = pos;
		pos++;
		int e = pos;
		// Like an anchor name, an alias name can contain ':' (even at its end: "*a:" names the anchor "a:").
		while (e < n && !blank_or_end(e) && !is_flow_indicator(s[e])) {
			e++;
		}
		if (e == pos) {
			return fail(start, "an alias needs a name after '*'");
		}
		const int node = new_node(SyntaxNode::ALIAS, start);
		out.nodes[node].text = String::utf32(Span<char32_t>(s + pos, e - pos));
		pos = e;
		return node;
	}

	// ---- flow collections ----

	int parse_flow_node(bool &r_json_like) {
		r_json_like = false;
		return parse_flow_node_impl(r_json_like);
	}

	int parse_flow_node_impl(bool &r_json_like) {
		Props props;
		const int props_start = pos;
		if (pos < n && (s[pos] == '&' || s[pos] == '!')) {
			if (!parse_props(props)) {
				return -1;
			}
			if (!skip_flow_separation()) {
				return -1;
			}
		}
		if (pos >= n) {
			return fail(pos, "the data ends inside a [ ] or { } collection");
		}
		const char32_t c = s[pos];
		int node;
		switch (c) {
			case '[':
				node = parse_flow_sequence();
				r_json_like = true;
				break;
			case '{':
				node = parse_flow_mapping();
				r_json_like = true;
				break;
			case '*':
				if (props.any()) {
					return fail(props_start, "an alias can't have an anchor or a tag");
				}
				node = parse_alias();
				break;
			case '"':
				node = parse_quoted(true, flow_min_indent);
				r_json_like = true;
				break;
			case '\'':
				node = parse_quoted(false, flow_min_indent);
				r_json_like = true;
				break;
			default: {
				if (c == ',' || c == ']' || c == '}' || (c == ':' && (blank_or_end(pos + 1) || is_flow_indicator(at(pos + 1))))) {
					return empty_node(pos, props);
				}
				if (!can_start_plain(pos, true)) {
					return fail(pos, vformat("unexpected '%s' (put the value in quotes if it is meant as text)", String::chr(c)));
				}
				bool ended_at_colon;
				node = parse_plain(0, true, ended_at_colon);
				break;
			}
		}
		if (node >= 0) {
			apply_props(node, props);
		}
		return node;
	}

	// The "key: value" tail after a key inside [ ] or { }. Returns false when there is none.
	// In a { } mapping the ':' may also stand on a later line (p_next_lines); in a [ ] list a key must be on one line.
	bool flow_value_follows(bool p_json_like, bool p_next_lines = false) {
		const int save = pos;
		bool crossed = false;
		if (p_next_lines) {
			skip_separation(crossed); // inside [ ] and { } this never fails
		} else {
			skip_blanks();
		}
		if (pos < n && s[pos] == ':' && (p_json_like || blank_or_end(pos + 1) || is_flow_indicator(at(pos + 1)))) {
			if (!crossed || (col0(pos) >= flow_min_indent && !is_marker_at(pos))) {
				return true;
			}
		}
		pos = save;
		return false;
	}

	int parse_flow_value() {
		// pos is on ':'
		pos++;
		if (!skip_flow_separation()) {
			return -1;
		}
		if (pos >= n) {
			return fail(pos, "the data ends inside a [ ] or { } collection");
		}
		if (s[pos] == ',' || s[pos] == ']' || s[pos] == '}') {
			return empty_node(pos, Props());
		}
		bool json_like;
		return parse_flow_node(json_like);
	}

	int make_pair(int p_key, int p_value, int p_pos) {
		const int mapping = new_node(SyntaxNode::MAPPING, p_pos);
		out.nodes[mapping].style = SyntaxNode::STYLE_FLOW;
		out.nodes[mapping].children.push_back(p_key);
		out.nodes[mapping].children.push_back(p_value);
		return mapping;
	}

	int parse_flow_sequence() {
		DepthScope scope(depth);
		if (depth > max_depth) {
			return fail(pos, vformat("the data is nested deeper than max_depth (%d)", max_depth));
		}
		const int open = pos;
		const int old_min = flow_min_indent;
		const int node = new_node(SyntaxNode::SEQUENCE, open);
		out.nodes[node].style = SyntaxNode::STYLE_FLOW;
		pos++;
		flow_depth++;
		while (true) {
			if (!skip_flow_separation()) {
				return -1;
			}
			if (pos >= n) {
				return fail(pos, vformat("the list opened with '[' on line %d is never closed (expected ']')", line_of(open)));
			}
			if (s[pos] == ']') {
				pos++;
				break;
			}
			if (s[pos] == ',') {
				return fail(pos, "found an empty item in a [ ] list (two commas in a row?)");
			}
			int entry;
			const int entry_pos = pos;
			if (s[pos] == '?' && blank_or_end(pos + 1)) {
				pos++;
				if (!skip_flow_separation()) {
					return -1;
				}
				bool json_like;
				int key;
				if (pos < n && (s[pos] == ',' || s[pos] == ']' || (s[pos] == ':' && (blank_or_end(pos + 1) || is_flow_indicator(at(pos + 1)))))) {
					key = empty_node(pos, Props());
				} else {
					key = parse_flow_node(json_like);
				}
				if (key < 0) {
					return -1;
				}
				if (!skip_flow_separation()) {
					return -1;
				}
				int value;
				if (pos < n && s[pos] == ':' && (blank_or_end(pos + 1) || is_flow_indicator(at(pos + 1)))) {
					value = parse_flow_value();
					if (value < 0) {
						return -1;
					}
				} else {
					value = empty_node(pos, Props());
				}
				entry = make_pair(key, value, entry_pos);
			} else {
				bool json_like;
				const int start_line = line_of(pos);
				int key = -1;
				if (s[pos] == ':' && (blank_or_end(pos + 1) || is_flow_indicator(at(pos + 1)))) {
					key = empty_node(pos, Props());
					json_like = false;
					// "[: x]" is a pair with an empty key
					const int value = parse_flow_value();
					if (value < 0) {
						return -1;
					}
					entry = make_pair(key, value, entry_pos);
				} else {
					key = parse_flow_node(json_like);
					if (key < 0) {
						return -1;
					}
					if (flow_value_follows(json_like)) {
						if (line_of(pos) != start_line) {
							return fail(entry_pos, "a key in [ ] must be on one line");
						}
						const int value = parse_flow_value();
						if (value < 0) {
							return -1;
						}
						entry = make_pair(key, value, entry_pos);
					} else {
						entry = key;
					}
				}
			}
			out.nodes[node].children.push_back(entry);
			if (!skip_flow_separation()) {
				return -1;
			}
			if (pos >= n) {
				return fail(pos, vformat("the list opened with '[' on line %d is never closed (expected ']')", line_of(open)));
			}
			if (s[pos] == ',') {
				pos++;
			} else if (s[pos] != ']') {
				return fail(pos, vformat("expected ',' or ']' in the list that starts on line %d, but found '%s'", line_of(open), String::chr(s[pos])));
			}
		}
		flow_depth--;
		flow_min_indent = old_min;
		return node;
	}

	int parse_flow_mapping() {
		DepthScope scope(depth);
		if (depth > max_depth) {
			return fail(pos, vformat("the data is nested deeper than max_depth (%d)", max_depth));
		}
		const int open = pos;
		const int node = new_node(SyntaxNode::MAPPING, open);
		out.nodes[node].style = SyntaxNode::STYLE_FLOW;
		pos++;
		flow_depth++;
		while (true) {
			if (!skip_flow_separation()) {
				return -1;
			}
			if (pos >= n) {
				return fail(pos, vformat("the mapping opened with '{' on line %d is never closed (expected '}')", line_of(open)));
			}
			if (s[pos] == '}') {
				pos++;
				break;
			}
			if (s[pos] == ',') {
				return fail(pos, "found an empty entry in a { } mapping (two commas in a row?)");
			}
			int key;
			int value = -1;
			bool json_like = false;
			if (s[pos] == '?' && blank_or_end(pos + 1)) {
				pos++;
				if (!skip_flow_separation()) {
					return -1;
				}
				if (pos < n && (s[pos] == ',' || s[pos] == '}' || (s[pos] == ':' && (blank_or_end(pos + 1) || is_flow_indicator(at(pos + 1)))))) {
					key = empty_node(pos, Props());
				} else {
					key = parse_flow_node(json_like);
				}
				if (key < 0) {
					return -1;
				}
				if (!skip_flow_separation()) {
					return -1;
				}
				if (pos < n && s[pos] == ':' && (blank_or_end(pos + 1) || is_flow_indicator(at(pos + 1)))) {
					value = parse_flow_value();
					if (value < 0) {
						return -1;
					}
				}
			} else if (s[pos] == ':' && (blank_or_end(pos + 1) || is_flow_indicator(at(pos + 1)))) {
				key = empty_node(pos, Props());
				value = parse_flow_value();
				if (value < 0) {
					return -1;
				}
			} else {
				key = parse_flow_node(json_like);
				if (key < 0) {
					return -1;
				}
				if (flow_value_follows(json_like, true)) {
					value = parse_flow_value();
					if (value < 0) {
						return -1;
					}
				}
			}
			if (value < 0) {
				value = empty_node(pos, Props());
			}
			out.nodes[node].children.push_back(key);
			out.nodes[node].children.push_back(value);
			if (!skip_flow_separation()) {
				return -1;
			}
			if (pos >= n) {
				return fail(pos, vformat("the mapping opened with '{' on line %d is never closed (expected '}')", line_of(open)));
			}
			if (s[pos] == ',') {
				pos++;
			} else if (s[pos] != '}') {
				return fail(pos, vformat("expected ',' or '}' in the mapping that starts on line %d, but found '%s'", line_of(open), String::chr(s[pos])));
			}
		}
		flow_depth--;
		return node;
	}

	// A [ ] or { } collection that starts a block node (p_n: indentation of the block parent).
	int parse_flow_collection_in_block(int p_n) {
		const int old_min = flow_min_indent;
		const int old_depth = flow_depth;
		flow_min_indent = p_n + 1;
		flow_depth = 0;
		const int node = s[pos] == '[' ? parse_flow_sequence() : parse_flow_mapping();
		flow_min_indent = old_min;
		flow_depth = old_depth;
		return node;
	}

	// ---- block collections ----

	// The node at pos (without its properties) when it is not a block collection: a scalar, an alias or a flow collection.
	// r_is_key: it is followed by ':' and so starts a block mapping entry.
	int parse_block_inline(int p_n, bool &r_is_key, bool &r_multiline) {
		r_is_key = false;
		r_multiline = false;
		const int start = pos;
		const int start_line = line_of(pos);
		const char32_t c = s[pos];
		int node = -1;
		bool plain = false;
		bool ended_at_colon = false;
		switch (c) {
			case '|':
			case '>':
				return parse_block_scalar(p_n);
			case '*':
				node = parse_alias();
				break;
			case '"':
				node = parse_quoted(true, p_n + 1);
				break;
			case '\'':
				node = parse_quoted(false, p_n + 1);
				break;
			case '[':
			case '{':
				node = parse_flow_collection_in_block(p_n);
				break;
			default:
				if (!can_start_plain(pos, false)) {
					if (c == '%') {
						return fail(pos, "a '%' at the start of a value is not allowed (a directive can only appear before '---'; put the text in quotes)");
					}
					if (c == '@' || c == '`') {
						return fail(pos, vformat("'%s' is reserved and can't start a value (put the text in quotes)", String::chr(c)));
					}
					return fail(pos, vformat("unexpected '%s' (put the value in quotes if it is meant as text)", String::chr(c)));
				}
				node = parse_plain(p_n + 1, false, ended_at_colon);
				plain = true;
				break;
		}
		if (node < 0) {
			return -1;
		}
		r_multiline = line_of(pos > start ? pos - 1 : pos) != start_line;
		const int after = pos;
		skip_blanks();
		if (pos < n && s[pos] == ':' && blank_or_end(pos + 1)) {
			r_is_key = true;
			if (r_multiline) {
				return fail(plain ? pos : start, plain ? "a multi-line plain scalar can't be a mapping key, and mapping values are not allowed here (check the indentation of this line)" : "a multi-line value can't be a mapping key (use '? ' for a long key)");
			}
			if (pos - start > 1024) {
				return fail(start, "this mapping key is longer than 1024 characters (use '? ' for a long key)");
			}
		} else {
			pos = after;
		}
		return node;
	}

	int parse_block_sequence(int p_column, const Props &p_props, int p_start) {
		DepthScope scope(depth);
		if (depth > max_depth) {
			return fail(pos, vformat("the data is nested deeper than max_depth (%d)", max_depth));
		}
		const int node = new_node(SyntaxNode::SEQUENCE, p_start);
		out.nodes[node].style = SyntaxNode::STYLE_BLOCK;
		apply_props(node, p_props);
		while (true) {
			// pos is on '-'
			if (tab_before(pos)) {
				fail_block_tab(pos);
				return -1;
			}
			pos++;
			const int item = parse_block_node(p_column, true, false);
			if (item < 0) {
				return -1;
			}
			out.nodes[node].children.push_back(item);
			bool crossed;
			if (!skip_separation(crossed)) {
				return -1;
			}
			if (at_end_or_marker(pos)) {
				break;
			}
			if (!first_on_line(pos)) {
				return fail(pos, "unexpected text after this list item (a value can't be followed by more text on the same line)");
			}
			const int column = col0(pos);
			if (column < p_column) {
				break;
			}
			if (column > p_column) {
				if (is_seq_entry(pos)) {
					return fail(pos, vformat("bad indentation: this '-' is at column %d but the list above starts at column %d", column + 1, p_column + 1));
				}
				return fail(pos, vformat("bad indentation: this line is at column %d but the list above starts at column %d", column + 1, p_column + 1));
			}
			if (!is_seq_entry(pos)) {
				break; // a key of the mapping the list belongs to
			}
		}
		last_seq_column = p_column;
		return node;
	}

	int parse_block_mapping(int p_column, int p_first_key, const Props &p_props, int p_start) {
		DepthScope scope(depth);
		if (depth > max_depth) {
			return fail(pos, vformat("the data is nested deeper than max_depth (%d)", max_depth));
		}
		const int node = new_node(SyntaxNode::MAPPING, p_start);
		out.nodes[node].style = SyntaxNode::STYLE_BLOCK;
		apply_props(node, p_props);
		int first_key = p_first_key;
		while (true) {
			int key = -1;
			int value = -1;
			if (first_key < 0 && tab_before(pos)) {
				fail_block_tab(pos);
				return -1;
			}
			if (first_key >= 0) {
				key = first_key;
				first_key = -1;
				// pos is on ':'
				pos++;
				value = parse_block_node(p_column, false, true);
			} else if (s[pos] == '?' && blank_or_end(pos + 1)) {
				pos++;
				key = parse_block_node(p_column, true, true); // a list may start right below the '?'
				if (key < 0) {
					return -1;
				}
				bool crossed;
				if (!skip_separation(crossed)) {
					return -1;
				}
				if (!at_end_or_marker(pos) && first_on_line(pos) && col0(pos) == p_column && s[pos] == ':' && blank_or_end(pos + 1)) {
					pos++;
					value = parse_block_node(p_column, true, true);
				} else {
					value = empty_node(pos, Props());
				}
			} else if (s[pos] == ':' && blank_or_end(pos + 1)) {
				key = empty_node(pos, Props());
				pos++;
				value = parse_block_node(p_column, true, true);
			} else {
				// An implicit key: on one line, followed by ':'.
				Props key_props;
				const int key_start = pos;
				if (s[pos] == '&' || s[pos] == '!') {
					if (!parse_props(key_props)) {
						return -1;
					}
					skip_blanks();
					if (pos >= n || s[pos] == '\n' || s[pos] == '#') {
						return fail(pos, "the properties of a mapping key must be on the same line as the key");
					}
				}
				if (key_props.any() && s[pos] == ':' && blank_or_end(pos + 1)) {
					// "&a : value": an empty key that has properties
					key = empty_node(pos, key_props);
				} else {
					bool is_key;
					bool multiline;
					key = parse_block_inline(p_column, is_key, multiline);
					if (key < 0) {
						return -1;
					}
					if (!is_key) {
						return fail(key_start, vformat("expected ':' after this key: every line at this indentation inside the mapping that starts on line %d must be 'key: value'", line_of(p_start)));
					}
					apply_props(key, key_props);
				}
				pos++; // ':'
				value = parse_block_node(p_column, false, true);
			}
			if (key < 0 || value < 0) {
				return -1;
			}
			out.nodes[node].children.push_back(key);
			out.nodes[node].children.push_back(value);
			bool crossed;
			if (!skip_separation(crossed)) {
				return -1;
			}
			if (at_end_or_marker(pos)) {
				break;
			}
			if (!first_on_line(pos)) {
				return fail(pos, "unexpected text after this value (a value can't be followed by more text on the same line)");
			}
			const int column = col0(pos);
			if (column < p_column) {
				break;
			}
			if (column > p_column) {
				if (is_seq_entry(pos)) {
					if (last_seq_column >= 0 && last_seq_column > p_column) {
						return fail(pos, vformat("bad indentation: this '-' is at column %d but the list above starts at column %d", column + 1, last_seq_column + 1));
					}
					return fail(pos, vformat("bad indentation: this '-' is at column %d but the mapping above starts at column %d", column + 1, p_column + 1));
				}
				return fail(pos, vformat("bad indentation: this line is at column %d but the mapping above starts at column %d", column + 1, p_column + 1));
			}
		}
		return node;
	}

	// p_n: indentation of the parent block. p_compact_ok: a block collection may start on the line of the indicator
	// ("- a: b"). p_seq_same_ok: a block list may sit at the indentation of the parent mapping ("key:\n- a").
	int parse_block_node(int p_n, bool p_compact_ok, bool p_seq_same_ok) {
		const int saved = current_block_indent;
		current_block_indent = p_n;
		const int node = parse_block_node_impl(p_n, p_compact_ok, p_seq_same_ok);
		current_block_indent = saved;
		return node;
	}

	bool content_fits(int p_column, int p_n, bool p_seq_same_ok, int p_pos) const {
		return p_column > p_n || (p_seq_same_ok && p_column == p_n && is_seq_entry(p_pos));
	}

	int parse_block_node_impl(int p_n, bool p_compact_ok, bool p_seq_same_ok) {
		bool crossed = false;
		if (!skip_separation(crossed)) {
			return -1;
		}
		Props props;
		if (at_end_or_marker(pos)) {
			return empty_node(pos, props);
		}
		if (crossed && !content_fits(col0(pos), p_n, p_seq_same_ok, pos)) {
			return empty_node(pos, props);
		}
		int props_start = pos;
		bool props_own_line = false;
		if (s[pos] == '&' || s[pos] == '!') {
			if (!parse_props(props)) {
				return -1;
			}
			const int after_props = pos;
			bool crossed2;
			if (!skip_separation(crossed2)) {
				return -1;
			}
			if (at_end_or_marker(pos)) {
				return empty_node(after_props, props);
			}
			if (crossed2) {
				crossed = true;
				if (!content_fits(col0(pos), p_n, p_seq_same_ok, pos)) {
					return empty_node(after_props, props);
				}
				props_own_line = true;
			}
		}
		const bool can_collection = crossed || p_compact_ok;
		const int column = col0(pos);
		const char32_t c = s[pos];

		if (props_own_line && (c == '&' || c == '!')) {
			// The properties on the line above belong to the mapping whose first key has properties too.
			return parse_block_mapping(column, -1, props, pos);
		}

		// A tab in front of what starts a block list or mapping (but the properties of a node may be separated by one).
		const bool tab_matters = !(props.any() && !props_own_line);
		if (tab_matters && tab_before(pos) && (is_seq_entry(pos) || (c == '?' && blank_or_end(pos + 1)) || (c == ':' && blank_or_end(pos + 1)))) {
			fail_block_tab(pos);
			return -1;
		}
		if (is_seq_entry(pos)) {
			if (!can_collection) {
				return fail(pos, "a '-' list item can't start here: a list must start on its own line (put the value in quotes if the '-' is part of the text)");
			}
			if (props.any() && !props_own_line) {
				return fail(pos, "a list can't start on the same line as its tag or anchor (put the list on the next line)");
			}
			return parse_block_sequence(column, props, pos);
		}
		if (c == '?' && blank_or_end(pos + 1)) {
			if (!can_collection) {
				return fail(pos, "a '?' key can't start here: a mapping must start on its own line");
			}
			if (props.any() && !props_own_line) {
				return fail(pos, "a mapping can't start on the same line as its tag or anchor (put the mapping on the next line)");
			}
			return parse_block_mapping(column, -1, props, pos);
		}
		if (c == ':' && blank_or_end(pos + 1)) {
			if (!can_collection) {
				return fail(pos, "a ':' can't start here: a mapping must start on its own line");
			}
			if (props.any() && !props_own_line) {
				// "&a : value": the properties belong to an empty key.
				const int key = empty_node(pos, props);
				return parse_block_mapping(col0(props_start), key, Props(), props_start);
			}
			return parse_block_mapping(column, -1, props, pos);
		}

		const int token_start = pos;
		bool is_key;
		bool multiline;
		const int node = parse_block_inline(p_n, is_key, multiline);
		if (node < 0) {
			return -1;
		}
		if (!is_key) {
			apply_props(node, props);
			return node;
		}
		if (!can_collection) {
			return fail(pos, "mapping values are not allowed here (a key can't start on the same line as another key's value; check the indentation)");
		}
		if (tab_matters && tab_before(token_start)) {
			fail_block_tab(token_start);
			return -1;
		}
		if (props_own_line) {
			// The properties belong to the whole mapping.
			return parse_block_mapping(column, node, props, token_start);
		}
		apply_props(node, props);
		const int mapping_column = props.any() ? col0(props_start) : column;
		return parse_block_mapping(mapping_column, node, Props(), props.any() ? props_start : token_start);
	}

	// ---- directives and documents ----

	bool parse_directive(bool &r_have_yaml) {
		int e = pos + 1;
		while (e < n && !is_blank_or_break(s[e])) {
			e++;
		}
		const String name = String::utf32(Span<char32_t>(s + pos + 1, e - pos - 1));
		const int start = pos;
		pos = e;
		if (name == "YAML") {
			skip_blanks();
			int v = pos;
			while (v < n && !is_blank_or_break(s[v])) {
				v++;
			}
			const String version = String::utf32(Span<char32_t>(s + pos, v - pos));
			if (r_have_yaml) {
				fail(start, "a document can have only one %YAML directive");
				return false;
			}
			r_have_yaml = true;
			const PackedStringArray parts = version.split(".");
			if (parts.size() != 2 || !parts[0].is_valid_int() || !parts[1].is_valid_int()) {
				fail(pos, "a %YAML directive needs a version such as 1.2");
				return false;
			}
			if (parts[0].to_int() != 1) {
				fail(pos, vformat("YAML version %s is not supported (only 1.x)", version));
				return false;
			}
			pos = v;
		} else if (name == "TAG") {
			skip_blanks();
			int h = pos;
			while (h < n && !is_blank_or_break(s[h])) {
				h++;
			}
			const String handle = String::utf32(Span<char32_t>(s + pos, h - pos));
			bool valid = handle.length() >= 1 && handle[0] == '!';
			if (valid && handle.length() > 1) {
				valid = handle[handle.length() - 1] == '!';
				for (int i = 1; valid && i < handle.length() - 1; i++) {
					const char32_t ch = handle[i];
					valid = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '-';
				}
			}
			if (!valid) {
				fail(pos, "a %TAG directive needs a handle such as '!', '!!' or '!name!'");
				return false;
			}
			pos = h;
			skip_blanks();
			int pe = pos;
			while (pe < n && !is_blank_or_break(s[pe])) {
				pe++;
			}
			if (pe == pos) {
				fail(pos, "a %TAG directive needs a tag prefix after the handle");
				return false;
			}
			if (tag_handles.has(handle)) {
				fail(start, vformat("the tag handle '%s' is defined twice in this document", handle));
				return false;
			}
			tag_handles[handle] = percent_decode(String::utf32(Span<char32_t>(s + pos, pe - pos)));
			pos = pe;
		} else {
			while (pos < n && s[pos] != '\n') {
				pos++;
			}
		}
		skip_blanks();
		if (pos < n && s[pos] == '#') {
			while (pos < n && s[pos] != '\n') {
				pos++;
			}
		}
		if (pos < n && s[pos] != '\n') {
			fail(pos, "unexpected text after the directive");
			return false;
		}
		return true;
	}

	// The rest of a '...' line.
	bool finish_document_end() {
		skip_blanks();
		if (pos < n && s[pos] == '#') {
			while (pos < n && s[pos] != '\n') {
				pos++;
			}
		}
		if (pos < n && s[pos] != '\n') {
			fail(pos, "unexpected text after '...' (the line must hold nothing else)");
			return false;
		}
		return true;
	}

public:
	SyntaxParser(const char32_t *p_text, int p_length, SyntaxStream &p_out, int p_max_depth) :
			s(p_text), n(p_length), out(p_out), max_depth(p_max_depth) {
		line_starts.push_back(0);
		for (int i = 0; i < n; i++) {
			if (s[i] == '\n') {
				line_starts.push_back(i + 1);
			}
		}
	}

	bool run(SyntaxError &r_error) {
		while (!failed) {
			tag_handles.clear();
			flow_depth = 0;
			flow_min_indent = 0;
			bool crossed;
			if (!skip_separation(crossed)) {
				break;
			}
			if (pos >= n) {
				break;
			}
			bool have_directives = false;
			bool have_yaml = false;
			while (pos < n && s[pos] == '%' && (pos == 0 || s[pos - 1] == '\n')) {
				if (!parse_directive(have_yaml)) {
					break;
				}
				have_directives = true;
				if (!skip_separation(crossed)) {
					break;
				}
			}
			if (failed) {
				break;
			}
			if (pos >= n) {
				fail(pos, "a directive must be followed by a '---' line");
				break;
			}
			bool explicit_start = false;
			if (is_marker_at(pos) && s[pos] == '-') {
				explicit_start = true;
				pos += 3;
			} else if (have_directives) {
				fail(pos, "a directive must be followed by a '---' line");
				break;
			} else if (is_marker_at(pos) && s[pos] == '.') {
				pos += 3;
				if (!finish_document_end()) {
					break;
				}
				continue;
			}
			const int root = parse_block_node(-1, !explicit_start, false);
			if (root < 0) {
				break;
			}
			out.roots.push_back(root);
			if (!skip_separation(crossed)) {
				break;
			}
			if (pos >= n) {
				break;
			}
			if (is_marker_at(pos)) {
				if (s[pos] == '.') {
					pos += 3;
					if (!finish_document_end()) {
						break;
					}
				}
				continue;
			}
			fail(pos, "unexpected text after the value (a document holds one value; start a new document with '---')");
		}
		if (failed) {
			r_error = error;
		}
		return !failed;
	}
};

bool is_allowed_char(char32_t p_c) {
	if (p_c == '\t' || p_c == '\n') {
		return true;
	}
	if (p_c < 0x20 || p_c == 0x7F) {
		return false;
	}
	if (p_c >= 0x80 && p_c <= 0x9F) {
		return p_c == 0x85;
	}
	if (p_c >= 0xD800 && p_c <= 0xDFFF) {
		return false;
	}
	if (p_c == 0xFFFE || p_c == 0xFFFF || p_c > 0x10FFFF) {
		return false;
	}
	return true;
}

} // namespace

bool parse_syntax(const String &p_text, int p_max_depth, SyntaxStream &r_stream, SyntaxError &r_error) {
	const int length = p_text.length();
	const char32_t *source = p_text.get_data();
	// Line breaks become "\n" and a leading byte order mark goes, so every position below counts the same way.
	LocalVector<char32_t> buffer;
	buffer.reserve(length + 4);
	int i = 0;
	if (length > 0 && source[0] == 0xFEFF) {
		i = 1;
	}
	for (; i < length; i++) {
		char32_t c = source[i];
		if (c == '\r') {
			if (i + 1 < length && source[i + 1] == '\n') {
				i++;
			}
			c = '\n';
		}
		buffer.push_back(c);
	}
	const int n = (int)buffer.size();
	for (int k = 0; k < 4; k++) {
		buffer.push_back(0);
	}

	// Characters YAML doesn't allow in a text are reported with their position.
	int line = 1;
	int column = 1;
	for (int k = 0; k < n; k++) {
		const char32_t c = buffer[k];
		if (!is_allowed_char(c)) {
			r_error.message = vformat("control character U+%04X is not allowed here (write it as an escape such as \"\\x%02X\" inside a double-quoted string)", (int)c, (int)(c & 0xFF));
			r_error.line = line;
			r_error.column = column;
			return false;
		}
		if (c == '\n') {
			line++;
			column = 1;
		} else {
			column++;
		}
	}

	// Most documents hold about one node for every ten characters; asking for the room at once saves growing it step by step.
	r_stream.nodes.reserve(MIN(n / 10, 1 << 21) + 16);
	SyntaxParser parser(buffer.ptr(), n, r_stream, p_max_depth);
	return parser.run(r_error);
}

} // namespace YAMLImpl
