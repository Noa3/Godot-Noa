/**************************************************************************/
/*  input_glyphs.cpp                                                      */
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

#include "input_glyphs.h"

#include "input_controls.h"

#include "core/input/input.h"
#include "core/object/class_db.h"

namespace {

struct PathParts {
	String device;
	String control;
	String part;
};

PathParts split_path(const String &p_path) {
	PathParts out;
	const int close = p_path.find_char('>');
	if (!p_path.begins_with("<") || close < 0) {
		return out;
	}
	out.device = p_path.substr(1, close - 1).to_lower();
	Vector<String> parts = p_path.substr(close + 1).split("/", false);
	if (!parts.is_empty()) {
		out.control = parts[0].to_lower();
	}
	if (parts.size() > 1) {
		out.part = parts[1].to_lower();
	}
	return out;
}

String capitalize_words(const String &p_text) {
	String out;
	bool upper = true;
	for (int i = 0; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		if (c == '_' || c == ' ') {
			out += " ";
			upper = true;
		} else {
			out += upper ? String::chr(c).to_upper() : String::chr(c);
			upper = false;
		}
	}
	return out;
}

String key_display(const String &p_control) {
	static const struct {
		const char *control;
		const char *name;
	} names[] = {
		{ "escape", "Esc" },
		{ "uparrow", "Up Arrow" },
		{ "downarrow", "Down Arrow" },
		{ "leftarrow", "Left Arrow" },
		{ "rightarrow", "Right Arrow" },
		{ "pageup", "Page Up" },
		{ "pagedown", "Page Down" },
		{ "capslock", "Caps Lock" },
		{ "numlock", "Num Lock" },
		{ "scrolllock", "Scroll Lock" },
		{ "printscreen", "Print Screen" },
		{ "contextmenu", "Menu" },
		{ "backquote", "`" },
		{ "minus", "-" },
		{ "equals", "=" },
		{ "leftbracket", "[" },
		{ "rightbracket", "]" },
		{ "semicolon", ";" },
		{ "quote", "'" },
		{ "comma", "," },
		{ "period", "." },
		{ "slash", "/" },
		{ "backslash", "\\" },
		{ "numpadenter", "Num Enter" },
		{ "numpadplus", "Num +" },
		{ "numpadminus", "Num -" },
		{ "numpadmultiply", "Num *" },
		{ "numpaddivide", "Num /" },
		{ "numpadperiod", "Num ." },
		{ "leftmeta", "Super" },
		{ "anykey", "Any Key" },
	};
	for (const auto &n : names) {
		if (p_control == n.control) {
			return n.name;
		}
	}
	if (p_control.begins_with("numpad") && p_control.length() == 7) {
		return "Num " + p_control.substr(6);
	}
	if (p_control.length() == 1) {
		return p_control.to_upper();
	}
	return capitalize_words(p_control);
}

String part_suffix(const String &p_part) {
	if (p_part.is_empty()) {
		return String();
	}
	return " " + capitalize_words(p_part);
}

String gamepad_display(const PathParts &p_parts, const String &p_style) {
	const String &c = p_parts.control;
	const bool ps = p_style == "playstation";
	const bool nin = p_style == "nintendo";
	if (c == "buttonsouth" || c == "a" || c == "cross") {
		return ps ? "Cross" : nin ? "B"
								  : "A";
	}
	if (c == "buttoneast" || c == "b" || c == "circle") {
		return ps ? "Circle" : nin ? "A"
								   : "B";
	}
	if (c == "buttonwest" || c == "x" || c == "square") {
		return ps ? "Square" : nin ? "Y"
								   : "X";
	}
	if (c == "buttonnorth" || c == "y" || c == "triangle") {
		return ps ? "Triangle" : nin ? "X"
									 : "Y";
	}
	if (c == "leftshoulder") {
		return ps ? "L1" : nin ? "L"
							   : "LB";
	}
	if (c == "rightshoulder") {
		return ps ? "R1" : nin ? "R"
							   : "RB";
	}
	if (c == "lefttrigger") {
		return ps ? "L2" : nin ? "ZL"
							   : "LT";
	}
	if (c == "righttrigger") {
		return ps ? "R2" : nin ? "ZR"
							   : "RT";
	}
	if (c == "select") {
		return ps ? "Create" : nin ? "-"
								   : "View";
	}
	if (c == "start") {
		return ps ? "Options" : nin ? "+"
									: "Menu";
	}
	if (c == "leftstickpress") {
		return ps ? "L3" : "Left Stick Press";
	}
	if (c == "rightstickpress") {
		return ps ? "R3" : "Right Stick Press";
	}
	if (c == "leftstick") {
		return "Left Stick" + part_suffix(p_parts.part);
	}
	if (c == "rightstick") {
		return "Right Stick" + part_suffix(p_parts.part);
	}
	if (c == "dpad") {
		return "D-Pad" + part_suffix(p_parts.part);
	}
	return capitalize_words(c);
}

} // namespace

void InputGlyphs::_bind_methods() {
	ClassDB::bind_static_method("InputGlyphs", D_METHOD("get_style_for_device", "device"), &InputGlyphs::get_style_for_device);
	ClassDB::bind_static_method("InputGlyphs", D_METHOD("get_display_name", "path", "style"), &InputGlyphs::get_display_name, DEFVAL("xbox"));
	ClassDB::bind_static_method("InputGlyphs", D_METHOD("get_glyph_id", "path", "style"), &InputGlyphs::get_glyph_id, DEFVAL("xbox"));
}

String InputGlyphs::get_style_for_device(int p_device) {
	if (p_device < 0 || !Input::get_singleton()) {
		return "keyboard";
	}
	const String name = Input::get_singleton()->get_joy_name(p_device).to_lower();
	if (name.contains("xbox") || name.contains("xinput")) {
		return "xbox";
	}
	if (name.contains("playstation") || name.contains("dualshock") || name.contains("dualsense") || name.contains("ps3") || name.contains("ps4") || name.contains("ps5") || name.contains("sony")) {
		return "playstation";
	}
	if (name.contains("nintendo") || name.contains("switch") || name.contains("joy-con") || name.contains("joycon") || name.contains("pro controller")) {
		return "nintendo";
	}
	return "generic";
}

String InputGlyphs::get_display_name(const String &p_path, const String &p_style) {
	const PathParts parts = split_path(p_path);
	if (parts.device.is_empty()) {
		return p_path;
	}
	if (parts.device == "keyboard") {
		return key_display(parts.control);
	}
	if (parts.device == "mouse" || parts.device == "pointer") {
		if (parts.control == "leftbutton" || parts.control == "press") {
			return "Left Mouse Button";
		}
		if (parts.control == "rightbutton") {
			return "Right Mouse Button";
		}
		if (parts.control == "middlebutton") {
			return "Middle Mouse Button";
		}
		if (parts.control == "backbutton") {
			return "Mouse Back";
		}
		if (parts.control == "forwardbutton") {
			return "Mouse Forward";
		}
		if (parts.control == "delta") {
			return "Mouse Movement";
		}
		if (parts.control == "scroll") {
			return "Mouse Wheel" + part_suffix(parts.part);
		}
		if (parts.control == "position") {
			return "Pointer Position";
		}
	}
	if (parts.device == "gamepad") {
		return gamepad_display(parts, p_style);
	}
	if (parts.device == "touchscreen") {
		return "Touch" + part_suffix(parts.part);
	}
	return capitalize_words(parts.control);
}

String InputGlyphs::get_glyph_id(const String &p_path, const String &p_style) {
	const PathParts parts = split_path(p_path);
	if (parts.device.is_empty()) {
		return String();
	}
	String id = parts.control;
	if (!parts.part.is_empty()) {
		id += "_" + parts.part;
	}
	// camelCase to snake_case, so "leftStick" and "buttonSouth" read like file names.
	String snake;
	const Vector<String> original = p_path.substr(p_path.find_char('>') + 2).split("/", false);
	for (int i = 0; i < original.size(); i++) {
		const String &piece = original[i];
		if (i > 0) {
			snake += "_";
		}
		for (int j = 0; j < piece.length(); j++) {
			const char32_t c = piece[j];
			if (c >= 'A' && c <= 'Z') {
				if (j > 0) {
					snake += "_";
				}
				snake += String::chr(c + 32);
			} else {
				snake += String::chr(c);
			}
		}
	}
	const String group = parts.device == "gamepad" ? (p_style.is_empty() ? "xbox" : p_style) : (parts.device == "pointer" ? "mouse" : parts.device);
	return group + "/" + snake;
}

void InputGlyphSet::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_glyphs", "glyphs"), &InputGlyphSet::set_glyphs);
	ClassDB::bind_method(D_METHOD("get_glyphs"), &InputGlyphSet::get_glyphs);
	ClassDB::bind_method(D_METHOD("get_glyph", "path", "style"), &InputGlyphSet::get_glyph, DEFVAL("xbox"));
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "glyphs"), "set_glyphs", "get_glyphs");
}

Ref<Texture2D> InputGlyphSet::get_glyph(const String &p_path, const String &p_style) const {
	const String id = InputGlyphs::get_glyph_id(p_path, p_style);
	if (glyphs.has(id)) {
		return glyphs[id];
	}
	const String generic = InputGlyphs::get_glyph_id(p_path, "generic");
	if (glyphs.has(generic)) {
		return glyphs[generic];
	}
	return Ref<Texture2D>();
}
