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

#include "core/io/dir_access.h"
#include "core/string/string_name.h"

namespace UITK {

UIComputedStyle::UIComputedStyle() {
	for (int i = 0; i < 4; i++) {
		margin[i] = Length::px(0);
		padding[i] = Length::px(0);
		border_color[i] = Color(0, 0, 0, 1);
	}
	translate[0] = Length::px(0);
	translate[1] = Length::px(0);
}

void UIComputedStyle::copy_from(const UIComputedStyle &p_other) {
	width = p_other.width;
	height = p_other.height;
	min_width = p_other.min_width;
	min_height = p_other.min_height;
	max_width = p_other.max_width;
	max_height = p_other.max_height;
	for (int i = 0; i < 4; i++) {
		margin[i] = p_other.margin[i];
		padding[i] = p_other.padding[i];
		border_width[i] = p_other.border_width[i];
		inset[i] = p_other.inset[i];
		slice[i] = p_other.slice[i];
		slice_tiled = p_other.slice_tiled;
		border_color[i] = p_other.border_color[i];
		border_radius[i] = p_other.border_radius[i];
	}
	flex_grow = p_other.flex_grow;
	flex_shrink = p_other.flex_shrink;
	flex_basis = p_other.flex_basis;
	align_self = p_other.align_self;
	align_items = p_other.align_items;
	align_content = p_other.align_content;
	justify_content = p_other.justify_content;
	flex_direction = p_other.flex_direction;
	flex_wrap = p_other.flex_wrap;
	position = p_other.position;
	row_gap = p_other.row_gap;
	column_gap = p_other.column_gap;
	z_index = p_other.z_index;
	display_none = p_other.display_none;
	overflow_hidden = p_other.overflow_hidden;
	background_color = p_other.background_color;
	background_tint = p_other.background_tint;
	background_image = p_other.background_image;
	background_is_sprite = p_other.background_is_sprite;
	background_scale = p_other.background_scale;
	background_size_mode = p_other.background_size_mode;
	background_position_set = p_other.background_position_set;
	for (int i = 0; i < 2; i++) {
		background_size[i] = p_other.background_size[i];
		background_position[i] = p_other.background_position[i];
		background_repeat[i] = p_other.background_repeat[i];
	}
	opacity = p_other.opacity;
	for (int i = 0; i < 2; i++) {
		translate[i] = p_other.translate[i];
		scale[i] = p_other.scale[i];
		transform_origin[i] = p_other.transform_origin[i];
	}
	rotate = p_other.rotate;
	transition_property = p_other.transition_property;
	transition_duration = p_other.transition_duration;
	transition_delay = p_other.transition_delay;
	transition_easing = p_other.transition_easing;
	text_shadow_color = p_other.text_shadow_color;
	text_shadow_offset = p_other.text_shadow_offset;
	text_outline_color = p_other.text_outline_color;
	text_outline_width = p_other.text_outline_width;
	text_overflow_ellipsis = p_other.text_overflow_ellipsis;
	color = p_other.color;
	font = p_other.font;
	font_size = p_other.font_size;
	font_style = p_other.font_style;
	text_align = p_other.text_align;
	white_space_nowrap = p_other.white_space_nowrap;
	visible = p_other.visible;
	letter_spacing = p_other.letter_spacing;
	word_spacing = p_other.word_spacing;
	variables = p_other.variables;
}

Vector<Transition> UIComputedStyle::get_transitions() const {
	Vector<Transition> out;
	for (int i = 0; i < transition_property.size(); i++) {
		Transition t;
		t.property = transition_property[i];
		if (!transition_duration.is_empty()) {
			t.duration = transition_duration[i % transition_duration.size()];
		}
		if (!transition_delay.is_empty()) {
			t.delay = transition_delay[i % transition_delay.size()];
		}
		if (!transition_easing.is_empty()) {
			t.easing = transition_easing[i % transition_easing.size()];
		}
		out.push_back(t);
	}
	return out;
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
	// Unity writes a space or a non-ASCII letter in a file name as %20 and so on.
	if (ref.contains("%")) {
		ref = ref.uri_decode();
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

static void _scan_resources(const String &p_dir, bool p_inside, HashMap<String, String> &r_found) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	const String root = p_dir.ends_with("/") ? p_dir : p_dir + "/";
	for (const String &d : da->get_directories()) {
		if (d.begins_with(".")) {
			continue;
		}
		_scan_resources(root + d, p_inside || d == "Resources", r_found);
	}
	if (!p_inside) {
		return;
	}
	for (String f : da->get_files()) {
		if (f.ends_with(".import") || f.ends_with(".meta") || f.ends_with(".uid")) {
			continue;
		}
		const String rel = (root + f).get_basename();
		const int at = rel.find("/Resources/");
		const String key = at >= 0 ? rel.substr(at + 11) : rel.get_file();
		if (!r_found.has(key.to_lower())) {
			r_found[key.to_lower()] = root + f;
		}
	}
}

String resolve_resource_name(const String &p_reference) {
	static HashMap<String, String> found;
	static bool scanned = false;
	if (!scanned) {
		scanned = true;
		_scan_resources("res://", false, found);
	}
	String name = p_reference;
	if (name.begins_with("resource://")) {
		name = name.substr(11);
	}
	if (!name.get_extension().is_empty()) {
		name = name.get_basename();
	}
	const String *hit = found.getptr(name.to_lower());
	return hit ? *hit : String();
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
	"-unity-slice-left", "-unity-slice-top", "-unity-slice-right", "-unity-slice-bottom", "-unity-slice-type",
	"border-color", "border-left-color", "border-top-color", "border-right-color", "border-bottom-color",
	"border-radius", "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius",
	"overflow", "-unity-overflow-clip-box", "opacity", "visibility", "display",
	"color", "-unity-font", "-unity-font-definition", "font-size", "-unity-font-style", "-unity-text-align",
	"white-space", "letter-spacing", "word-spacing", "cursor",
	"background-size", "background-position", "background-position-x", "background-position-y", "background-repeat",
	"translate", "rotate", "scale", "transform-origin",
	"transition", "transition-property", "transition-duration", "transition-delay", "transition-timing-function",
	"text-shadow", "-unity-text-outline", "-unity-text-outline-color", "-unity-text-outline-width", "text-overflow",
	// Extensions of this fork. Unity's USS has no equivalent yet.
	"gap", "row-gap", "column-gap", "z-index",
	nullptr
};

// Valid in Unity, accepted here, but without effect yet. They are reported once when a style sheet loads.
static const char *const IGNORED_PROPERTIES[] = {
	"-unity-paragraph-spacing", "-unity-text-overflow-position", "-unity-text-generator",
	"-unity-editor-text-rendering-mode", "-unity-text-auto-size",
	nullptr
};

const char *const *get_known_properties() {
	return KNOWN_PROPERTIES;
}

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

// "0.3s", "300ms".
static bool _parse_time(const String &p_text, float &r_seconds) {
	const String t = p_text.strip_edges().to_lower();
	if (t.ends_with("ms") && t.substr(0, t.length() - 2).is_valid_float()) {
		r_seconds = t.substr(0, t.length() - 2).to_float() / 1000.0f;
		return true;
	}
	if (t.ends_with("s") && t.substr(0, t.length() - 1).is_valid_float()) {
		r_seconds = t.substr(0, t.length() - 1).to_float();
		return true;
	}
	return false;
}

// "45deg", "0.25turn", "1rad", "100grad".
static bool _parse_angle(const String &p_text, float &r_degrees) {
	const String t = p_text.strip_edges().to_lower();
	struct Unit {
		const char *suffix;
		float factor;
	};
	static const Unit units[] = { { "deg", 1.0f }, { "grad", 0.9f }, { "rad", 57.29577951f }, { "turn", 360.0f } };
	for (const Unit &u : units) {
		if (t.ends_with(u.suffix)) {
			const String n = t.substr(0, t.length() - String(u.suffix).length());
			if (n.is_valid_float()) {
				r_degrees = n.to_float() * u.factor;
				return true;
			}
		}
	}
	return t == "0";
}

// Splits at commas that are not inside brackets: "opacity 1s, cubic-bezier(0, 1, 1, 0) 2s".
static Vector<String> _split_commas(const String &p_text) {
	Vector<String> out;
	String current;
	int depth = 0;
	for (int i = 0; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		if (c == '(') {
			depth++;
		} else if (c == ')') {
			depth = MAX(0, depth - 1);
		}
		if (c == ',' && depth == 0) {
			out.push_back(current.strip_edges());
			current = String();
		} else {
			current += c;
		}
	}
	if (!current.strip_edges().is_empty()) {
		out.push_back(current.strip_edges());
	}
	return out;
}

static bool _is_easing(const String &p_text) {
	static const char *const NAMES[] = {
		"ease", "linear", "ease-in", "ease-out", "ease-in-out",
		"ease-in-sine", "ease-out-sine", "ease-in-out-sine", "ease-in-cubic", "ease-out-cubic", "ease-in-out-cubic",
		"ease-in-circ", "ease-out-circ", "ease-in-out-circ", "ease-in-elastic", "ease-out-elastic", "ease-in-out-elastic",
		"ease-in-back", "ease-out-back", "ease-in-out-back", "ease-in-bounce", "ease-out-bounce", "ease-in-out-bounce",
		nullptr
	};
	const String t = p_text.to_lower();
	if (t.begins_with("cubic-bezier(") && t.ends_with(")")) {
		return true;
	}
	for (int i = 0; NAMES[i] != nullptr; i++) {
		if (t == NAMES[i]) {
			return true;
		}
	}
	return false;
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

	if (p == "-unity-slice-type") {
		if (lower != "sliced" && lower != "tiled") {
			return fail(String());
		}
		r_style.slice_tiled = lower == "tiled";
		return true;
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
		r_style.background_is_sprite = !path.is_empty() && value.contains("fileID=21300000");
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
	if (p == "background-size") {
		if (lower == "auto") {
			r_style.background_size_mode = BGSIZE_AUTO;
		} else if (lower == "contain") {
			r_style.background_size_mode = BGSIZE_CONTAIN;
		} else if (lower == "cover") {
			r_style.background_size_mode = BGSIZE_COVER;
		} else {
			Length a, b;
			if (parts.is_empty() || parts.size() > 2 || !parse_length(parts[0], a) || (parts.size() == 2 && !parse_length(parts[1], b))) {
				return fail(String());
			}
			if (parts.size() == 1) {
				b = Length(); // auto: keeps the aspect ratio
			}
			r_style.background_size_mode = BGSIZE_LENGTH;
			r_style.background_size[0] = a;
			r_style.background_size[1] = b;
		}
		return true;
	}
	if (p == "background-position" || p == "background-position-x" || p == "background-position-y") {
		const bool only_x = p == "background-position-x";
		const bool only_y = p == "background-position-y";
		if (parts.is_empty() || parts.size() > 4) {
			return fail(String());
		}
		Length out[2] = { Length::percent(50), Length::percent(50) };
		bool set[2] = { false, false };
		for (int i = 0; i < parts.size(); i++) {
			const String k = parts[i].to_lower();
			Length l;
			int axis = -1;
			bool from_far_edge = false;
			if (k == "left" || k == "right") {
				axis = 0;
				from_far_edge = k == "right";
				l = Length::percent(from_far_edge ? 100 : 0);
			} else if (k == "top" || k == "bottom") {
				axis = 1;
				from_far_edge = k == "bottom";
				l = Length::percent(from_far_edge ? 100 : 0);
			} else if (k == "center") {
				l = Length::percent(50);
			} else if (!parse_length(k, l) || !l.is_definite()) {
				return fail(String());
			}
			const bool keyword = k == "left" || k == "right" || k == "top" || k == "bottom" || k == "center";
			// Unity writes a keyword with an offset from that edge, such as "left 0" or "top 12px".
			if (keyword && k != "center" && i + 1 < parts.size()) {
				Length offset;
				const String next = parts[i + 1].to_lower();
				if (next != "left" && next != "right" && next != "top" && next != "bottom" && next != "center" && parse_length(next, offset) && offset.is_definite()) {
					i++;
					if (from_far_edge) {
						if (offset.value != 0) {
							return fail("an offset from the right or bottom edge is not supported");
						}
					} else {
						l = offset;
					}
				}
			}
			if (only_x) {
				axis = 0;
			} else if (only_y) {
				axis = 1;
			} else if (axis < 0) {
				axis = set[0] ? 1 : 0;
			}
			if (set[axis]) {
				return fail(String());
			}
			out[axis] = l;
			set[axis] = true;
		}
		if (!only_x && !only_y) {
			// A single keyword or length sets one axis and centers the other (a single length sets x).
			r_style.background_position[0] = out[0];
			r_style.background_position[1] = out[1];
		} else if (only_x) {
			r_style.background_position[0] = out[0];
		} else {
			r_style.background_position[1] = out[1];
		}
		r_style.background_position_set = true;
		if (r_style.background_size_mode == BGSIZE_NONE) {
			r_style.background_size_mode = BGSIZE_AUTO;
		}
		return true;
	}
	if (p == "background-repeat") {
		if (lower == "repeat") {
			r_style.background_repeat[0] = r_style.background_repeat[1] = true;
		} else if (lower == "no-repeat") {
			r_style.background_repeat[0] = r_style.background_repeat[1] = false;
		} else if (lower == "repeat-x") {
			r_style.background_repeat[0] = true;
			r_style.background_repeat[1] = false;
		} else if (lower == "repeat-y") {
			r_style.background_repeat[0] = false;
			r_style.background_repeat[1] = true;
		} else if (parts.size() == 2 && (parts[0].to_lower() == "repeat" || parts[0].to_lower() == "no-repeat") && (parts[1].to_lower() == "repeat" || parts[1].to_lower() == "no-repeat")) {
			r_style.background_repeat[0] = parts[0].to_lower() == "repeat";
			r_style.background_repeat[1] = parts[1].to_lower() == "repeat";
		} else {
			return fail(String());
		}
		if (r_style.background_size_mode == BGSIZE_NONE) {
			r_style.background_size_mode = BGSIZE_AUTO;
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
	if (p == "translate") {
		if (parts.size() < 1 || parts.size() > 2) {
			return fail(String());
		}
		Length x, y = Length::px(0);
		if (!parse_length(parts[0], x) || (parts.size() == 2 && !parse_length(parts[1], y))) {
			return fail(String());
		}
		r_style.translate[0] = x;
		r_style.translate[1] = y;
		return true;
	}
	if (p == "rotate") {
		float deg;
		if (lower == "none" || lower == "initial") {
			deg = 0.0f;
		} else if (parts.size() != 1 || !_parse_angle(parts[0], deg)) {
			return fail("expected an angle such as 45deg");
		}
		r_style.rotate = deg;
		return true;
	}
	if (p == "scale") {
		if (lower == "none" || lower == "initial") {
			r_style.scale[0] = r_style.scale[1] = 1.0f;
			return true;
		}
		if (parts.size() < 1 || parts.size() > 2 || !parts[0].is_valid_float() || (parts.size() == 2 && !parts[1].is_valid_float())) {
			return fail(String());
		}
		r_style.scale[0] = parts[0].to_float();
		r_style.scale[1] = parts.size() == 2 ? parts[1].to_float() : r_style.scale[0];
		return true;
	}
	if (p == "transform-origin") {
		if (parts.is_empty() || parts.size() > 2) {
			return fail(String());
		}
		Length out[2] = { Length::percent(50), Length::percent(50) };
		bool x_set = false, y_set = false;
		for (int i = 0; i < parts.size(); i++) {
			const String k = parts[i].to_lower();
			Length l;
			int axis = -1;
			if (k == "left" || k == "right") {
				axis = 0;
				l = Length::percent(k == "left" ? 0 : 100);
			} else if (k == "top" || k == "bottom") {
				axis = 1;
				l = Length::percent(k == "top" ? 0 : 100);
			} else if (k == "center") {
				l = Length::percent(50);
			} else if (!parse_length(k, l) || !l.is_definite()) {
				return fail(String());
			}
			if (axis < 0) {
				axis = (i == 0 && !x_set) ? 0 : 1;
				if (axis == 0 && x_set) {
					axis = 1;
				}
			}
			if ((axis == 0 && x_set) || (axis == 1 && y_set)) {
				return fail(String());
			}
			out[axis] = l;
			(axis == 0 ? x_set : y_set) = true;
		}
		r_style.transform_origin[0] = out[0];
		r_style.transform_origin[1] = out[1];
		return true;
	}
	if (p == "transition") {
		r_style.transition_property.clear();
		r_style.transition_duration.clear();
		r_style.transition_delay.clear();
		r_style.transition_easing.clear();
		if (lower == "none" || lower == "initial") {
			return true;
		}
		for (const String &item : _split_commas(value)) {
			String property = "all", easing = "ease";
			float duration = 0.0f, delay = 0.0f;
			bool have_duration = false;
			for (const String &token : split_values(item)) {
				float t;
				if (_parse_time(token, t)) {
					(have_duration ? delay : duration) = t;
					have_duration = true;
				} else if (_is_easing(token)) {
					easing = token.to_lower();
				} else {
					property = token.to_lower();
				}
			}
			r_style.transition_property.push_back(property);
			r_style.transition_duration.push_back(duration);
			r_style.transition_delay.push_back(delay);
			r_style.transition_easing.push_back(easing);
		}
		return true;
	}
	if (p == "transition-property") {
		r_style.transition_property.clear();
		if (lower != "none" && lower != "initial") {
			for (const String &item : _split_commas(value)) {
				r_style.transition_property.push_back(item.to_lower());
			}
		}
		return true;
	}
	if (p == "transition-duration" || p == "transition-delay") {
		Vector<float> times;
		for (const String &item : _split_commas(value)) {
			float t;
			if (!_parse_time(item, t)) {
				return fail("expected a time such as 0.3s or 300ms");
			}
			times.push_back(t);
		}
		(p == "transition-duration" ? r_style.transition_duration : r_style.transition_delay) = times;
		return true;
	}
	if (p == "transition-timing-function") {
		Vector<String> easings;
		for (const String &item : _split_commas(value)) {
			if (!_is_easing(item)) {
				return fail(String());
			}
			easings.push_back(item.to_lower());
		}
		r_style.transition_easing = easings;
		return true;
	}
	if (p == "text-shadow") {
		if (lower == "none" || lower == "initial") {
			r_style.text_shadow_color = Color(0, 0, 0, 0);
			return true;
		}
		Vector<float> numbers;
		Color shadow = Color(0, 0, 0, 0.5f);
		for (const String &token : parts) {
			float n;
			Color c;
			if (_parse_unit_number(token, n)) {
				numbers.push_back(n);
			} else if (parse_color(token, c)) {
				shadow = c;
			} else {
				return fail(String());
			}
		}
		if (numbers.size() < 2 || numbers.size() > 3) {
			return fail("expected offset-x offset-y [blur] [color]");
		}
		r_style.text_shadow_offset = Vector2(numbers[0], numbers[1]); // The blur radius is not drawn.
		r_style.text_shadow_color = shadow;
		return true;
	}
	if (p == "-unity-text-outline") {
		float n;
		Color c;
		if (lower == "none" || lower == "initial") {
			r_style.text_outline_width = 0.0f;
			return true;
		}
		if (parts.size() != 2 || !_parse_unit_number(parts[0], n) || !parse_color(parts[1], c)) {
			return fail("expected width color");
		}
		r_style.text_outline_width = n;
		r_style.text_outline_color = c;
		return true;
	}
	if (p == "-unity-text-outline-width") {
		float n;
		if (parts.size() != 1 || !_parse_unit_number(parts[0], n)) {
			return fail(String());
		}
		r_style.text_outline_width = n;
		return true;
	}
	if (p == "-unity-text-outline-color") {
		if (!parse_color(value, r_style.text_outline_color)) {
			return fail(String());
		}
		return true;
	}
	if (p == "text-overflow") {
		if (lower == "clip") {
			r_style.text_overflow_ellipsis = false;
		} else if (lower == "ellipsis") {
			r_style.text_overflow_ellipsis = true;
		} else {
			return fail(String());
		}
		return true;
	}
	if (p == "cursor") {
		return true; // Accepted; mouse cursors are not mapped yet.
	}

	r_error = vformat("Unknown property '%s'", p);
	return false;
}

} //namespace UITK
