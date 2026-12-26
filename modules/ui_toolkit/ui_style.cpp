/**************************************************************************/
/*  ui_style.cpp                                                          */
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

#include "ui_style.h"

#include "core/string/string_name.h"

namespace UITK {

UIComputedStyle::UIComputedStyle() {
	for (int i = 0; i < 4; i++) {
		margin[i] = Length::px(0);
		padding[i] = Length::px(0);
		border_color[i] = Color(0, 0, 0, 1);
	}
}

void UIComputedStyle::inherit_from(const UIComputedStyle *p_parent) {
	if (p_parent == nullptr) {
		return;
	}
	color = p_parent->color;
	font = p_parent->font;
	font_size = p_parent->font_size;
	font_style = p_parent->font_style;
	text_align = p_parent->text_align;
	white_space_nowrap = p_parent->white_space_nowrap;
	visible = p_parent->visible;
	letter_spacing = p_parent->letter_spacing;
	word_spacing = p_parent->word_spacing;
	variables = p_parent->variables;
}

String resolve_asset_path(const String &p_reference, const String &p_base_dir) {
	String ref = p_reference.strip_edges();
	if (ref.is_empty()) {
		return String();
	}
	// Drop query and fragment (`?fileID=...&guid=...#Sprite`).
	int cut = ref.find_char('?');
	if (cut >= 0) {
		ref = ref.substr(0, cut);
	}
	cut = ref.find_char('#');
	if (cut >= 0) {
		ref = ref.substr(0, cut);
	}
	if (ref.begins_with("project://database/")) {
		ref = ref.substr(String("project://database/").length());
		return "res://" + ref;
	}
	if (ref.begins_with("project:/")) {
		ref = ref.substr(String("project:/").length()).lstrip("/");
		return "res://" + ref;
	}
	if (ref.begins_with("res://") || ref.begins_with("user://") || ref.begins_with("uid://")) {
		return ref;
	}
	if (ref.begins_with("/")) {
		return "res://" + ref.lstrip("/");
	}
	if (ref.begins_with("Assets/") || ref.begins_with("Packages/")) {
		return "res://" + ref;
	}
	String base = p_base_dir;
	if (base.is_empty()) {
		base = "res://";
	}
	if (!base.ends_with("/")) {
		base += "/";
	}
	return (base + ref).simplify_path();
}

Vector<String> split_values(const String &p_value) {
	Vector<String> out;
	String current;
	int depth = 0;
	char32_t quote = 0;
	for (int i = 0; i < p_value.length(); i++) {
		const char32_t c = p_value[i];
		if (quote != 0) {
			current += c;
			if (c == quote) {
				quote = 0;
			}
			continue;
		}
		if (c == '"' || c == '\'') {
			quote = c;
			current += c;
		} else if (c == '(') {
			depth++;
			current += c;
		} else if (c == ')') {
			depth = MAX(0, depth - 1);
			current += c;
		} else if ((c == ' ' || c == '\t' || c == '\n' || c == '\r') && depth == 0) {
			if (!current.is_empty()) {
				out.push_back(current);
				current = String();
			}
		} else {
			current += c;
		}
	}
	if (!current.is_empty()) {
		out.push_back(current);
	}
	return out;
}

bool parse_length(const String &p_text, Length &r_length) {
	const String t = p_text.strip_edges().to_lower();
	if (t == "auto" || t == "initial") {
		r_length = Length();
		return true;
	}
	if (t == "none") {
		r_length = Length::none();
		return true;
	}
	if (t.ends_with("px")) {
		const String number = t.substr(0, t.length() - 2);
		if (!number.is_valid_float()) {
			return false;
		}
		r_length = Length::px(number.to_float());
		return true;
	}
	if (t.ends_with("%")) {
		const String number = t.substr(0, t.length() - 1);
		if (!number.is_valid_float()) {
			return false;
		}
		r_length = Length::percent(number.to_float());
		return true;
	}
	// A bare number is only valid as 0 in CSS; accept any bare number as pixels, as Unity does for 0.
	if (t.is_valid_float()) {
		r_length = Length::px(t.to_float());
		return true;
	}
	return false;
}

static bool _parse_unit_number(const String &p_text, float &r_value) {
	const String t = p_text.strip_edges().to_lower();
	if (t.ends_with("px")) {
		const String n = t.substr(0, t.length() - 2);
		if (!n.is_valid_float()) {
			return false;
		}
		r_value = n.to_float();
		return true;
	}
	if (!t.is_valid_float()) {
		return false;
	}
	r_value = t.to_float();
	return true;
}

bool parse_color(const String &p_text, Color &r_color) {
	const String t = p_text.strip_edges();
	const String lower = t.to_lower();
	if (lower == "transparent") {
		r_color = Color(0, 0, 0, 0);
		return true;
	}
	if (lower.begins_with("rgb")) {
		const int open = lower.find_char('(');
		const int close = lower.rfind_char(')');
		if (open < 0 || close < open) {
			return false;
		}
		const Vector<String> parts = lower.substr(open + 1, close - open - 1).split(",");
		if (parts.size() < 3 || parts.size() > 4) {
			return false;
		}
		float c[4] = { 0, 0, 0, 1 };
		for (int i = 0; i < parts.size(); i++) {
			const String part = parts[i].strip_edges();
			if (!part.is_valid_float()) {
				return false;
			}
			c[i] = part.to_float();
		}
		r_color = Color(c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, c[3]);
		return true;
	}
	if (t.begins_with("#")) {
		if (!Color::html_is_valid(t)) {
			return false;
		}
		r_color = Color::html(t);
		return true;
	}
	// Named colors. `named` prints an error for unknown names, so check the name first.
	const Color probe_a = Color::named(lower, Color(0.1234f, 0.5f, 0.25f, 0.5f));
	const Color probe_b = Color::named(lower, Color(0.9f, 0.1f, 0.75f, 0.25f));
	if (probe_a == probe_b) {
		r_color = probe_a;
		return true;
	}
	return false;
}

static const char *const KNOWN_PROPERTIES[] = {
	"width", "height", "min-width", "min-height", "max-width", "max-height",
	"margin", "margin-left", "margin-top", "margin-right", "margin-bottom",
	"padding", "padding-left", "padding-top", "padding-right", "padding-bottom",
	"border-width", "border-left-width", "border-top-width", "border-right-width", "border-bottom-width",
	"flex", "flex-grow", "flex-shrink", "flex-basis", "flex-direction", "flex-wrap",
	"align-self", "align-items", "align-content", "justify-content",
	"position", "left", "top", "right", "bottom",
	"background-color", "background-image", "-unity-background-image-tint-color", "-unity-background-scale-mode",
	"-unity-slice-left", "-unity-slice-top", "-unity-slice-right", "-unity-slice-bottom",
	"border-color", "border-left-color", "border-top-color", "border-right-color", "border-bottom-color",
	"border-radius", "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius",
	"overflow", "-unity-overflow-clip-box", "opacity", "visibility", "display",
	"color", "-unity-font", "-unity-font-definition", "font-size", "-unity-font-style", "-unity-text-align",
	"white-space", "letter-spacing", "word-spacing", "cursor",
	// Extensions of this fork. Unity's USS has no equivalent yet.
	"gap", "row-gap", "column-gap", "z-index",
	nullptr
};

// Valid in Unity, accepted here, but without effect yet. They are reported once when a style sheet loads.
static const char *const IGNORED_PROPERTIES[] = {
	"transition", "transition-property", "transition-duration", "transition-delay", "transition-timing-function",
	"translate", "rotate", "scale", "transform-origin",
	"text-shadow", "-unity-text-outline", "-unity-text-outline-color", "-unity-text-outline-width",
	"-unity-paragraph-spacing", "-unity-text-overflow-position", "text-overflow", "-unity-text-generator",
	"-unity-editor-text-rendering-mode", "-unity-text-auto-size",
	nullptr
};

bool is_known_property(const String &p_name) {
	if (p_name.begins_with("--")) {
		return true;
	}
	for (int i = 0; KNOWN_PROPERTIES[i] != nullptr; i++) {
		if (p_name == KNOWN_PROPERTIES[i]) {
			return true;
		}
	}
	return false;
}

bool is_ignored_property(const String &p_name) {
	for (int i = 0; IGNORED_PROPERTIES[i] != nullptr; i++) {
		if (p_name == IGNORED_PROPERTIES[i]) {
			return true;
		}
	}
	return false;
}

bool substitute_variables(const String &p_value, const HashMap<String, String> &p_variables, String &r_result, String &r_error) {
	r_result = p_value;
	// Variables may refer to other variables; bounded so a cycle ends in an error.
	for (int round = 0; round < 8; round++) {
		const int start = r_result.find("var(");
		if (start < 0) {
			return true;
		}
		int depth = 0;
		int end = -1;
		for (int i = start + 3; i < r_result.length(); i++) {
			if (r_result[i] == '(') {
				depth++;
			} else if (r_result[i] == ')') {
				depth--;
				if (depth == 0) {
					end = i;
					break;
				}
			}
		}
		if (end < 0) {
			r_error = "Unclosed var(...)";
			return false;
		}
		const String inner = r_result.substr(start + 4, end - start - 4);
		const int comma = inner.find_char(',');
		const String name = (comma >= 0 ? inner.substr(0, comma) : inner).strip_edges();
		String replacement;
		const HashMap<String, String>::ConstIterator it = p_variables.find(name);
		if (it != p_variables.end()) {
			replacement = it->value;
		} else if (comma >= 0) {
			replacement = inner.substr(comma + 1).strip_edges();
		} else {
			r_error = vformat("Unknown variable '%s'", name);
			return false;
		}
		r_result = r_result.substr(0, start) + replacement + r_result.substr(end + 1);
	}
	r_error = "Variables refer to each other in a cycle";
	return false;
}

// Expands the CSS shorthand order (top, right, bottom, left) into our order (left, top, right, bottom).
template <typename T>
static bool _expand_sides(const Vector<String> &p_parts, T (&r_out)[4], bool (*p_parse)(const String &, T &)) {
	if (p_parts.is_empty() || p_parts.size() > 4) {
		return false;
	}
	T v[4];
	for (int i = 0; i < p_parts.size(); i++) {
		if (!p_parse(p_parts[i], v[i])) {
			return false;
		}
	}
	T top, right, bottom, left;
	switch (p_parts.size()) {
		case 1:
			top = right = bottom = left = v[0];
			break;
		case 2:
			top = bottom = v[0];
			right = left = v[1];
			break;
		case 3:
			top = v[0];
			right = left = v[1];
			bottom = v[2];
			break;
		default:
			top = v[0];
			right = v[1];
			bottom = v[2];
			left = v[3];
			break;
	}
	r_out[0] = left;
	r_out[1] = top;
	r_out[2] = right;
	r_out[3] = bottom;
	return true;
}

static bool _parse_length_value(const String &p_text, Length &r_length) {
	return parse_length(p_text, r_length);
}

static bool _parse_color_value(const String &p_text, Color &r_color) {
	return parse_color(p_text, r_color);
}

static bool _parse_px_value(const String &p_text, float &r_value) {
	return _parse_unit_number(p_text, r_value);
}

static String _unquote(const String &p_text) {
	String t = p_text.strip_edges();
	if (t.length() >= 2 && ((t.begins_with("\"") && t.ends_with("\"")) || (t.begins_with("'") && t.ends_with("'")))) {
		t = t.substr(1, t.length() - 2);
	}
	return t;
}

// Reads url("...") or resource("...") and returns the resolved path. Returns false for `none`.
static bool _parse_resource(const String &p_text, const DeclarationContext &p_context, String &r_path, bool &r_none) {
	const String t = p_text.strip_edges();
	r_none = false;
	if (t == "none" || t == "initial") {
		r_none = true;
		r_path = String();
		return true;
	}
	const bool is_url = t.begins_with("url(");
	const bool is_resource = t.begins_with("resource(");
	if (!is_url && !is_resource) {
		return false;
	}
	const int open = t.find_char('(');
	const int close = t.rfind_char(')');
	if (close < open) {
		return false;
	}
	const String inner = _unquote(t.substr(open + 1, close - open - 1));
	if (is_resource) {
		// resource("name") looks into a Resources folder; keep the name as written, it is probed when loaded.
		r_path = "resource://" + inner;
	} else {
		r_path = resolve_asset_path(inner, p_context.base_dir);
	}
	return true;
}

static bool _parse_align(const String &p_text, AlignItems &r_align) {
	const String t = p_text.strip_edges().to_lower();
	if (t == "auto") {
		r_align = ALIGN_AUTO;
	} else if (t == "flex-start" || t == "start") {
		r_align = ALIGN_FLEX_START;
	} else if (t == "flex-end" || t == "end") {
		r_align = ALIGN_FLEX_END;
	} else if (t == "center") {
		r_align = ALIGN_CENTER;
	} else if (t == "stretch") {
		r_align = ALIGN_STRETCH;
	} else {
		return false;
	}
	return true;
}

bool apply_declaration(UIComputedStyle &r_style, const String &p_property, const String &p_value, const DeclarationContext &p_context, String &r_error) {
	const String &p = p_property;
	const String value = p_value.strip_edges();
	const Vector<String> parts = split_values(value);
	const String lower = value.to_lower();

	if (p.begins_with("--")) {
		r_style.variables[p] = value;
		return true;
	}

	auto fail = [&](const String &p_message) {
		r_error = vformat("Invalid value '%s' for '%s'%s", value, p, p_message.is_empty() ? String() : (": " + p_message));
		return false;
	};

	// Sizes.
	if (p == "width" || p == "height" || p == "min-width" || p == "min-height" || p == "max-width" || p == "max-height") {
		Length len;
		if (parts.size() != 1 || !parse_length(parts[0], len)) {
			return fail(String());
		}
		if (p == "width") {
			r_style.width = len;
		} else if (p == "height") {
			r_style.height = len;
		} else if (p == "min-width") {
			r_style.min_width = len;
		} else if (p == "min-height") {
			r_style.min_height = len;
		} else if (p == "max-width") {
			r_style.max_width = len;
		} else {
			r_style.max_height = len;
		}
		return true;
	}

	// Box model shorthands and sides.
	if (p == "margin") {
		if (!_expand_sides<Length>(parts, r_style.margin, _parse_length_value)) {
			return fail(String());
		}
		return true;
	}
	if (p == "padding") {
		if (!_expand_sides<Length>(parts, r_style.padding, _parse_length_value)) {
			return fail(String());
		}
		return true;
	}
	if (p == "border-width") {
		if (!_expand_sides<float>(parts, r_style.border_width, _parse_px_value)) {
			return fail(String());
		}
		return true;
	}
	if (p == "border-color") {
		if (!_expand_sides<Color>(parts, r_style.border_color, _parse_color_value)) {
			return fail(String());
		}
		return true;
	}
	{
		static const char *const SIDES[] = { "left", "top", "right", "bottom" };
		for (int i = 0; i < 4; i++) {
			const String side = SIDES[i];
			if (p == "margin-" + side || p == "padding-" + side) {
				Length len;
				if (parts.size() != 1 || !parse_length(parts[0], len)) {
					return fail(String());
				}
				(p.begins_with("margin") ? r_style.margin : r_style.padding)[i] = len;
				return true;
			}
			if (p == "border-" + side + "-width") {
				float v;
				if (parts.size() != 1 || !_parse_unit_number(parts[0], v)) {
					return fail(String());
				}
				r_style.border_width[i] = MAX(0.0f, v);
				return true;
			}
			if (p == "border-" + side + "-color") {
				Color c;
				if (!parse_color(value, c)) {
					return fail(String());
				}
				r_style.border_color[i] = c;
				return true;
			}
			if (p == side) {
				Length len;
				if (parts.size() != 1 || !parse_length(parts[0], len)) {
					return fail(String());
				}
				r_style.inset[i] = len;
				return true;
			}
			if (p == "-unity-slice-" + side) {
				if (parts.size() != 1 || !parts[0].is_valid_int()) {
					return fail(String());
				}
				r_style.slice[i] = MAX(0, parts[0].to_int());
				return true;
			}
		}
	}

	// Flex.
	if (p == "flex-grow" || p == "flex-shrink") {
		if (parts.size() != 1 || !parts[0].is_valid_float()) {
			return fail(String());
		}
		(p == "flex-grow" ? r_style.flex_grow : r_style.flex_shrink) = MAX(0.0f, parts[0].to_float());
		return true;
	}
	if (p == "flex-basis") {
		Length len;
		if (parts.size() != 1 || !parse_length(parts[0], len)) {
			return fail(String());
		}
		r_style.flex_basis = len;
		return true;
	}
	if (p == "flex") {
		// flex: none | auto | <grow> [<shrink>] [<basis>]
		if (lower == "none") {
			r_style.flex_grow = 0;
			r_style.flex_shrink = 0;
			r_style.flex_basis = Length();
			return true;
		}
		if (lower == "auto") {
			r_style.flex_grow = 1;
			r_style.flex_shrink = 1;
			r_style.flex_basis = Length();
			return true;
		}
		if (parts.is_empty() || parts.size() > 3 || !parts[0].is_valid_float()) {
			return fail(String());
		}
		r_style.flex_grow = MAX(0.0f, parts[0].to_float());
		r_style.flex_shrink = 1;
		r_style.flex_basis = Length::px(0);
		if (parts.size() >= 2) {
			if (parts[1].is_valid_float()) {
				r_style.flex_shrink = MAX(0.0f, parts[1].to_float());
				if (parts.size() == 3 && !parse_length(parts[2], r_style.flex_basis)) {
					return fail(String());
				}
			} else if (!parse_length(parts[1], r_style.flex_basis)) {
				return fail(String());
			}
		}
		return true;
	}
	if (p == "flex-direction") {
		if (lower == "row") {
			r_style.flex_direction = DIR_ROW;
		} else if (lower == "row-reverse") {
			r_style.flex_direction = DIR_ROW_REVERSE;
		} else if (lower == "column") {
			r_style.flex_direction = DIR_COLUMN;
		} else if (lower == "column-reverse") {
			r_style.flex_direction = DIR_COLUMN_REVERSE;
		} else {
			return fail(String());
		}
		return true;
	}
	if (p == "flex-wrap") {
		if (lower == "nowrap") {
			r_style.flex_wrap = WRAP_NONE;
		} else if (lower == "wrap") {
			r_style.flex_wrap = WRAP_WRAP;
		} else if (lower == "wrap-reverse") {
			r_style.flex_wrap = WRAP_WRAP_REVERSE;
		} else {
			return fail(String());
		}
		return true;
	}
	if (p == "align-self" || p == "align-items" || p == "align-content") {
		AlignItems a;
		if (!_parse_align(lower, a)) {
			return fail(String());
		}
		if (p == "align-self") {
			r_style.align_self = a;
		} else if (p == "align-items") {
			r_style.align_items = a == ALIGN_AUTO ? ALIGN_STRETCH : a;
		} else {
			r_style.align_content = a == ALIGN_AUTO ? ALIGN_FLEX_START : a;
		}
		return true;
	}
	if (p == "justify-content") {
		if (lower == "flex-start" || lower == "start") {
			r_style.justify_content = JUSTIFY_FLEX_START;
		} else if (lower == "flex-end" || lower == "end") {
			r_style.justify_content = JUSTIFY_FLEX_END;
		} else if (lower == "center") {
			r_style.justify_content = JUSTIFY_CENTER;
		} else if (lower == "space-between") {
			r_style.justify_content = JUSTIFY_SPACE_BETWEEN;
		} else if (lower == "space-around") {
			r_style.justify_content = JUSTIFY_SPACE_AROUND;
		} else if (lower == "space-evenly") {
			r_style.justify_content = JUSTIFY_SPACE_EVENLY;
		} else {
			return fail(String());
		}
		return true;
	}
	if (p == "position") {
		if (lower == "relative") {
			r_style.position = POSITION_RELATIVE;
		} else if (lower == "absolute") {
			r_style.position = POSITION_ABSOLUTE;
		} else {
			return fail(String());
		}
		return true;
	}
	if (p == "gap" || p == "row-gap" || p == "column-gap") {
		float row, col;
		if (p == "gap" && parts.size() == 2) {
			if (!_parse_unit_number(parts[0], row) || !_parse_unit_number(parts[1], col)) {
				return fail(String());
			}
		} else if (parts.size() == 1 && _parse_unit_number(parts[0], row)) {
			col = row;
		} else {
			return fail(String());
		}
		if (p == "gap") {
			r_style.row_gap = MAX(0.0f, row);
			r_style.column_gap = MAX(0.0f, col);
		} else if (p == "row-gap") {
			r_style.row_gap = MAX(0.0f, row);
		} else {
			r_style.column_gap = MAX(0.0f, row);
		}
		return true;
	}
	if (p == "z-index") {
		if (parts.size() != 1 || !parts[0].is_valid_int()) {
			return fail(String());
		}
		r_style.z_index = CLAMP(parts[0].to_int(), -4096, 4096);
		return true;
	}

	// Painting.
	if (p == "background-color") {
		if (!parse_color(value, r_style.background_color)) {
			return fail(String());
		}
		return true;
	}
	if (p == "-unity-background-image-tint-color") {
		if (!parse_color(value, r_style.background_tint)) {
			return fail(String());
		}
		return true;
	}
	if (p == "background-image") {
		bool none = false;
		String path;
		if (!_parse_resource(value, p_context, path, none)) {
			return fail("expected url(\"...\") or resource(\"...\")");
		}
		r_style.background_image = path;
		return true;
	}
	if (p == "-unity-background-scale-mode") {
		if (lower == "stretch-to-fill") {
			r_style.background_scale = BG_STRETCH_TO_FILL;
		} else if (lower == "scale-and-crop") {
			r_style.background_scale = BG_SCALE_AND_CROP;
		} else if (lower == "scale-to-fit") {
			r_style.background_scale = BG_SCALE_TO_FIT;
		} else {
			return fail(String());
		}
		return true;
	}
	if (p == "border-radius") {
		// Same order as margin: top-left, top-right, bottom-right, bottom-left (CSS corners go clockwise from top-left).
		float v[4];
		if (parts.is_empty() || parts.size() > 4) {
			return fail(String());
		}
		for (int i = 0; i < parts.size(); i++) {
			if (!_parse_unit_number(parts[i], v[i])) {
				return fail(String());
			}
		}
		float tl, tr, br, bl;
		switch (parts.size()) {
			case 1:
				tl = tr = br = bl = v[0];
				break;
			case 2:
				tl = br = v[0];
				tr = bl = v[1];
				break;
			case 3:
				tl = v[0];
				tr = bl = v[1];
				br = v[2];
				break;
			default:
				tl = v[0];
				tr = v[1];
				br = v[2];
				bl = v[3];
				break;
		}
		r_style.border_radius[0] = MAX(0.0f, tl);
		r_style.border_radius[1] = MAX(0.0f, tr);
		r_style.border_radius[2] = MAX(0.0f, br);
		r_style.border_radius[3] = MAX(0.0f, bl);
		return true;
	}
	{
		static const char *const CORNERS[] = { "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius" };
		for (int i = 0; i < 4; i++) {
			if (p == CORNERS[i]) {
				float v;
				if (parts.size() != 1 || !_parse_unit_number(parts[0], v)) {
					return fail(String());
				}
				r_style.border_radius[i] = MAX(0.0f, v);
				return true;
			}
		}
	}
	if (p == "overflow") {
		if (lower == "hidden") {
			r_style.overflow_hidden = true;
		} else if (lower == "visible") {
			r_style.overflow_hidden = false;
		} else {
			return fail(String());
		}
		return true;
	}
	if (p == "-unity-overflow-clip-box") {
		return true; // Only padding-box vs content-box; the layout always clips at the padding box.
	}
	if (p == "opacity") {
		if (parts.size() != 1 || !parts[0].is_valid_float()) {
			return fail(String());
		}
		r_style.opacity = CLAMP(parts[0].to_float(), 0.0f, 1.0f);
		return true;
	}
	if (p == "visibility") {
		if (lower == "visible") {
			r_style.visible = true;
		} else if (lower == "hidden") {
			r_style.visible = false;
		} else {
			return fail(String());
		}
		return true;
	}
	if (p == "display") {
		if (lower == "flex") {
			r_style.display_none = false;
		} else if (lower == "none") {
			r_style.display_none = true;
		} else {
			return fail(String());
		}
		return true;
	}

	// Text.
	if (p == "color") {
		if (!parse_color(value, r_style.color)) {
			return fail(String());
		}
		return true;
	}
	if (p == "-unity-font" || p == "-unity-font-definition") {
		bool none = false;
		String path;
		if (!_parse_resource(value, p_context, path, none)) {
			return fail("expected url(\"...\") or resource(\"...\")");
		}
		r_style.font = path;
		return true;
	}
	if (p == "font-size") {
		float v;
		if (parts.size() != 1 || !_parse_unit_number(parts[0], v) || v <= 0) {
			return fail(String());
		}
		r_style.font_size = v;
		return true;
	}
	if (p == "-unity-font-style") {
		if (lower == "normal") {
			r_style.font_style = FONT_NORMAL;
		} else if (lower == "italic") {
			r_style.font_style = FONT_ITALIC;
		} else if (lower == "bold") {
			r_style.font_style = FONT_BOLD;
		} else if (lower == "bold-and-italic") {
			r_style.font_style = FONT_BOLD_ITALIC;
		} else {
			return fail(String());
		}
		return true;
	}
	if (p == "-unity-text-align") {
		static const char *const NAMES[] = {
			"upper-left", "upper-center", "upper-right",
			"middle-left", "middle-center", "middle-right",
			"lower-left", "lower-center", "lower-right"
		};
		for (int i = 0; i < 9; i++) {
			if (lower == NAMES[i]) {
				r_style.text_align = (TextAlign)i;
				return true;
			}
		}
		return fail(String());
	}
	if (p == "white-space") {
		if (lower == "normal") {
			r_style.white_space_nowrap = false;
		} else if (lower == "nowrap") {
			r_style.white_space_nowrap = true;
		} else {
			return fail(String());
		}
		return true;
	}
	if (p == "letter-spacing" || p == "word-spacing") {
		float v;
		if (parts.size() != 1 || !_parse_unit_number(parts[0], v)) {
			return fail(String());
		}
		(p == "letter-spacing" ? r_style.letter_spacing : r_style.word_spacing) = v;
		return true;
	}
	if (p == "cursor") {
		return true; // Accepted; mouse cursors are not mapped yet.
	}

	r_error = vformat("Unknown property '%s'", p);
	return false;
}

} //namespace UITK
