/**************************************************************************/
/*  uss_sheet.cpp                                                         */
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

#include "uss_sheet.h"

#include "core/io/resource_loader.h"
#include "core/object/class_db.h"

using namespace UITK;

int StyleSheet::import_depth = 0;

void StyleSheet::_report(const String &p_message, int p_line) {
	const String where = get_path().is_empty() ? String("USS") : get_path();
	const String text = vformat("%s:%d: %s", where, p_line, p_message);
	errors.push_back(text);
	WARN_PRINT(text);
}

static bool _is_ident_char(char32_t c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

bool StyleSheet::_parse_selector(const String &p_text, int p_line, Selector &r_selector) {
	const String text = p_text.strip_edges();
	if (text.is_empty()) {
		_report("Empty selector", p_line);
		return false;
	}

	int i = 0;
	const int n = text.length();
	char pending = 0; // combinator waiting for the next compound
	bool have_part = false;

	while (i < n) {
		// Whitespace and '>' between compounds.
		bool saw_space = false;
		while (i < n && (text[i] == ' ' || text[i] == '\t' || text[i] == '\n' || text[i] == '\r')) {
			saw_space = true;
			i++;
		}
		if (i >= n) {
			break;
		}
		if (text[i] == '>') {
			if (!have_part) {
				_report("Selector starts with '>'", p_line);
				return false;
			}
			pending = '>';
			i++;
			continue;
		}
		if (text[i] == '+' || text[i] == '~') {
			_report(vformat("Sibling selector '%c' is not supported", (char)text[i]), p_line);
			return false;
		}
		if (saw_space && have_part && pending == 0) {
			pending = ' ';
		}

		SelectorPart part;
		bool any = false;
		while (i < n && text[i] != ' ' && text[i] != '\t' && text[i] != '\n' && text[i] != '\r' && text[i] != '>') {
			const char32_t c = text[i];
			if (c == '*') {
				part.universal = true;
				i++;
				any = true;
			} else if (c == '.' || c == '#') {
				int j = i + 1;
				while (j < n && _is_ident_char(text[j])) {
					j++;
				}
				if (j == i + 1) {
					_report(vformat("Missing name after '%c' in selector '%s'", (char)c, text), p_line);
					return false;
				}
				const String ident = text.substr(i + 1, j - i - 1);
				if (c == '.') {
					part.classes.push_back(ident);
				} else {
					part.name = ident;
				}
				i = j;
				any = true;
			} else if (c == ':') {
				int j = i + 1;
				while (j < n && _is_ident_char(text[j])) {
					j++;
				}
				const String pseudo = text.substr(i + 1, j - i - 1);
				if (pseudo == "hover") {
					part.states |= STATE_HOVER;
				} else if (pseudo == "active") {
					part.states |= STATE_ACTIVE;
				} else if (pseudo == "inactive") {
					part.states |= STATE_INACTIVE;
				} else if (pseudo == "focus") {
					part.states |= STATE_FOCUS;
				} else if (pseudo == "disabled") {
					part.states |= STATE_DISABLED;
				} else if (pseudo == "checked") {
					part.states |= STATE_CHECKED;
				} else if (pseudo == "selected") {
					part.states |= STATE_SELECTED;
				} else if (pseudo == "enabled") {
					part.structural |= STRUCT_ENABLED;
				} else if (pseudo == "root") {
					part.structural |= STRUCT_ROOT;
				} else if (pseudo == "first-child") {
					part.structural |= STRUCT_FIRST_CHILD;
				} else if (pseudo == "last-child") {
					part.structural |= STRUCT_LAST_CHILD;
				} else {
					_report(vformat("Unknown pseudo-class ':%s'", pseudo), p_line);
					return false;
				}
				i = j;
				any = true;
			} else if (_is_ident_char(c)) {
				int j = i;
				while (j < n && _is_ident_char(text[j])) {
					j++;
				}
				if (!part.type.is_empty() || !part.classes.is_empty() || !part.name.is_empty() || part.universal) {
					_report(vformat("Type name must come first in selector '%s'", text), p_line);
					return false;
				}
				part.type = text.substr(i, j - i);
				i = j;
				any = true;
			} else {
				_report(vformat("Unexpected character '%c' in selector '%s'", (char)c, text), p_line);
				return false;
			}
		}
		if (!any) {
			_report("Empty selector part", p_line);
			return false;
		}
		if (have_part) {
			r_selector.combinators.push_back(pending == 0 ? ' ' : pending);
		}
		r_selector.parts.push_back(part);
		have_part = true;
		pending = 0;
	}
	if (pending == '>') {
		_report("Selector ends with '>'", p_line);
		return false;
	}

	int ids = 0, classes = 0, types = 0;
	for (const SelectorPart &part : r_selector.parts) {
		ids += part.name.is_empty() ? 0 : 1;
		classes += part.classes.size();
		for (int b = 0; b < 7; b++) {
			if (part.states & (1u << b)) {
				classes++;
			}
		}
		for (int b = 0; b < 4; b++) {
			if (part.structural & (1u << b)) {
				classes++;
			}
		}
		types += part.type.is_empty() ? 0 : 1;
	}
	r_selector.specificity = ids * 10000 + classes * 100 + types;
	return true;
}

bool StyleSheet::_parse_selector_list(const String &p_text, int p_line, Vector<Selector> &r_selectors) {
	for (const String &piece : p_text.split(",")) {
		Selector s;
		if (!_parse_selector(piece, p_line, s)) {
			return false; // The whole rule is dropped, like Unity does for an invalid selector.
		}
		r_selectors.push_back(s);
	}
	return !r_selectors.is_empty();
}

void StyleSheet::_parse_declarations(const String &p_text, int p_line, Vector<Declaration> &r_declarations) {
	Vector<String> pieces;
	{
		String current;
		int depth = 0;
		char32_t quote = 0;
		for (int i = 0; i < p_text.length(); i++) {
			const char32_t c = p_text[i];
			if (quote != 0) {
				current += c;
				if (c == quote) {
					quote = 0;
				}
			} else if (c == '"' || c == '\'') {
				quote = c;
				current += c;
			} else if (c == '(') {
				depth++;
				current += c;
			} else if (c == ')') {
				depth = MAX(0, depth - 1);
				current += c;
			} else if (c == ';' && depth == 0) {
				pieces.push_back(current);
				current = String();
			} else {
				current += c;
			}
		}
		pieces.push_back(current);
	}

	int line = p_line;
	for (const String &piece : pieces) {
		const int line_here = line;
		line += piece.count("\n");
		const String trimmed = piece.strip_edges();
		if (trimmed.is_empty()) {
			continue;
		}
		const int colon = trimmed.find_char(':');
		if (colon <= 0) {
			_report(vformat("Expected 'property: value', found '%s'", trimmed), line_here);
			continue;
		}
		Declaration d;
		d.line = line_here;
		d.property = trimmed.substr(0, colon).strip_edges();
		if (!d.property.begins_with("--")) {
			d.property = d.property.to_lower();
		}
		d.value = trimmed.substr(colon + 1).strip_edges();
		const int bang = d.value.find("!important");
		if (bang >= 0) {
			d.important = true;
			d.value = d.value.substr(0, bang).strip_edges();
		}
		if (d.value.is_empty()) {
			_report(vformat("Property '%s' has no value", d.property), line_here);
			continue;
		}
		if (is_ignored_property(d.property)) {
			_report(vformat("Property '%s' is valid in Unity but not applied by Godot-Noa yet", d.property), line_here);
			continue;
		}
		if (!is_known_property(d.property)) {
			_report(vformat("Unknown property '%s'", d.property), line_here);
			continue;
		}
		// Check the value now so the message carries file and line. Values with var() are only checked when applied.
		if (d.value.find("var(") < 0) {
			UIComputedStyle scratch;
			DeclarationContext ctx;
			ctx.base_dir = base_dir;
			String error;
			if (!apply_declaration(scratch, d.property, d.value, ctx, error)) {
				_report(error, line_here);
				continue;
			}
		}
		r_declarations.push_back(d);
	}
}

Error StyleSheet::parse(const String &p_text, const String &p_path) {
	rules.clear();
	imports.clear();
	errors.clear();
	source_text = p_text;
	base_dir = p_path.is_empty() ? String() : p_path.get_base_dir();

	// Blank out comments but keep newlines so line numbers stay right.
	String text;
	{
		const int n = p_text.length();
		for (int i = 0; i < n; i++) {
			if (p_text[i] == '/' && i + 1 < n && p_text[i + 1] == '*') {
				int j = i + 2;
				while (j + 1 < n && !(p_text[j] == '*' && p_text[j + 1] == '/')) {
					j++;
				}
				const int stop = MIN(n, j + 2);
				for (int k = i; k < stop; k++) {
					text += p_text[k] == '\n' ? U'\n' : U' ';
				}
				i = stop - 1;
			} else {
				text += p_text[i];
			}
		}
	}

	const int n = text.length();
	int i = 0;
	int line = 1;
	while (i < n) {
		if (text[i] == '\n') {
			line++;
			i++;
			continue;
		}
		if (text[i] == ' ' || text[i] == '\t' || text[i] == '\r') {
			i++;
			continue;
		}
		const int rule_line = line;
		if (text[i] == '@') {
			int j = i;
			while (j < n && text[j] != ';' && text[j] != '{') {
				j++;
			}
			const String at = text.substr(i, j - i).strip_edges();
			line += at.count("\n");
			if (at.begins_with("@import")) {
				String ref = at.substr(7).strip_edges();
				if (ref.begins_with("url(") && ref.ends_with(")")) {
					ref = ref.substr(4, ref.length() - 5).strip_edges();
				}
				if (ref.length() >= 2 && (ref.begins_with("\"") || ref.begins_with("'"))) {
					ref = ref.substr(1, ref.length() - 2);
				}
				if (ref.begins_with("unity-theme://")) {
					// Unity's built-in themes. A UIDocument always starts from the built-in default theme.
				} else {
					const String path = resolve_asset_path(ref, base_dir);
					if (import_depth < 8 && !path.is_empty() && ResourceLoader::exists(path)) {
						import_depth++;
						Ref<StyleSheet> imported = ResourceLoader::load(path, "StyleSheet");
						import_depth--;
						if (imported.is_valid()) {
							imports.push_back(imported);
						} else {
							_report(vformat("Cannot load imported style sheet '%s'", path), rule_line);
						}
					} else {
						_report(vformat("Imported style sheet '%s' not found", path), rule_line);
					}
				}
			} else {
				_report(vformat("Unsupported at-rule '%s'", at.get_slicec(' ', 0)), rule_line);
			}
			if (j < n && text[j] == '{') {
				// Skip the block of an unsupported at-rule.
				int depth = 0;
				while (j < n) {
					if (text[j] == '{') {
						depth++;
					} else if (text[j] == '}') {
						depth--;
						if (depth == 0) {
							break;
						}
					} else if (text[j] == '\n') {
						line++;
					}
					j++;
				}
			}
			i = j + 1;
			continue;
		}

		int j = i;
		while (j < n && text[j] != '{') {
			j++;
		}
		if (j >= n) {
			_report("Missing '{' after selector", rule_line);
			break;
		}
		const String prelude = text.substr(i, j - i);
		line += prelude.count("\n");
		int k = j + 1;
		while (k < n && text[k] != '}') {
			k++;
		}
		if (k >= n) {
			_report("Missing '}' at the end of the rule", rule_line);
		}
		const String body = text.substr(j + 1, k - j - 1);
		const int body_line = line;
		line += body.count("\n");

		Rule rule;
		rule.line = rule_line;
		rule.selector_text = prelude.strip_edges();
		if (_parse_selector_list(prelude, rule_line, rule.selectors)) {
			_parse_declarations(body, body_line, rule.declarations);
			if (!rule.declarations.is_empty()) {
				rules.push_back(rule);
			}
		}
		i = k + 1;
	}
	return OK;
}

Error StyleSheet::parse_text(const String &p_text) {
	return parse(p_text, get_path());
}

PackedStringArray StyleSheet::get_errors() const {
	PackedStringArray out;
	for (const String &e : errors) {
		out.push_back(e);
	}
	return out;
}

void StyleSheet::_bind_methods() {
	ClassDB::bind_method(D_METHOD("parse_text", "text"), &StyleSheet::parse_text);
	ClassDB::bind_method(D_METHOD("get_errors"), &StyleSheet::get_errors);
	ClassDB::bind_method(D_METHOD("get_rule_count"), &StyleSheet::get_rule_count);
	ClassDB::bind_method(D_METHOD("get_source_text"), &StyleSheet::get_source_text);
}
