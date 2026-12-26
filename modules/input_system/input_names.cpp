/**************************************************************************/
/*  input_names.cpp                                                       */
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

#include "input_names.h"

#include "core/templates/hash_map.h"

namespace {

HashMap<String, Key> &get_key_names() {
	static HashMap<String, Key> names;
	if (!names.is_empty()) {
		return names;
	}
	for (int i = 0; i < 26; i++) {
		names[String::chr('a' + i)] = (Key)((int)Key::A + i);
	}
	for (int i = 0; i < 10; i++) {
		names[String::num_int64(i)] = (Key)((int)Key::KEY_0 + i);
		names["[" + String::num_int64(i) + "]"] = (Key)((int)Key::KP_0 + i);
	}
	for (int i = 1; i <= 15; i++) {
		names["f" + String::num_int64(i)] = (Key)((int)Key::F1 + i - 1);
	}
	names["[+]"] = Key::KP_ADD;
	names["[-]"] = Key::KP_SUBTRACT;
	names["[*]"] = Key::KP_MULTIPLY;
	names["[/]"] = Key::KP_DIVIDE;
	names["[.]"] = Key::KP_PERIOD;
	// "enter" is the keypad key, "return" the main one.
	names["enter"] = Key::KP_ENTER;
	names["keypad enter"] = Key::KP_ENTER;
	names["return"] = Key::ENTER;
	names["space"] = Key::SPACE;
	names["escape"] = Key::ESCAPE;
	names["backspace"] = Key::BACKSPACE;
	names["tab"] = Key::TAB;
	names["delete"] = Key::KEY_DELETE;
	names["insert"] = Key::INSERT;
	names["home"] = Key::HOME;
	names["end"] = Key::END;
	names["page up"] = Key::PAGEUP;
	names["page down"] = Key::PAGEDOWN;
	names["up"] = Key::UP;
	names["down"] = Key::DOWN;
	names["left"] = Key::LEFT;
	names["right"] = Key::RIGHT;
	names["caps lock"] = Key::CAPSLOCK;
	names["numlock"] = Key::NUMLOCK;
	names["scroll lock"] = Key::SCROLLLOCK;
	names["pause"] = Key::PAUSE;
	names["print screen"] = Key::PRINT;
	// Godot reports both sides of a modifier as one key.
	const char *sides[] = { "left ", "right ", "" };
	for (const char *side_text : sides) {
		const String side = side_text;
		names[side + "shift"] = Key::SHIFT;
		names[side + "ctrl"] = Key::CTRL;
		names[side + "alt"] = Key::ALT;
		names[side + "cmd"] = Key::META;
		names[side + "command"] = Key::META;
		names[side + "super"] = Key::META;
		names[side + "win"] = Key::META;
		names[side + "windows"] = Key::META;
		names[side + "apple"] = Key::META;
	}
	names["-"] = Key::MINUS;
	names["="] = Key::EQUAL;
	names["["] = Key::BRACKETLEFT;
	names["]"] = Key::BRACKETRIGHT;
	names["\\"] = Key::BACKSLASH;
	names[";"] = Key::SEMICOLON;
	names["'"] = Key::APOSTROPHE;
	names[","] = Key::COMMA;
	names["."] = Key::PERIOD;
	names["/"] = Key::SLASH;
	names["`"] = Key::QUOTELEFT;
	return names;
}

bool parse_int(const String &p_text, int &r_value) {
	if (p_text.is_empty() || !p_text.is_valid_int()) {
		return false;
	}
	r_value = p_text.to_int();
	return true;
}

} // namespace

JoyButton InputButtonRef::joy_button_from_number(int p_number) {
	switch (p_number) {
		case 0:
			return JoyButton::A;
		case 1:
			return JoyButton::B;
		case 2:
			return JoyButton::X;
		case 3:
			return JoyButton::Y;
		case 4:
			return JoyButton::LEFT_SHOULDER;
		case 5:
			return JoyButton::RIGHT_SHOULDER;
		case 6:
			return JoyButton::BACK;
		case 7:
			return JoyButton::START;
		case 8:
			return JoyButton::LEFT_STICK;
		case 9:
			return JoyButton::RIGHT_STICK;
		default:
			// Buttons beyond the classic ten keep their number.
			return p_number >= 0 && p_number < (int)JoyButton::MAX ? (JoyButton)p_number : JoyButton::INVALID;
	}
}

uint64_t InputButtonRef::get_id(int p_joy_number) const {
	switch (kind) {
		case KEY:
			return (1ULL << 40) | (uint64_t)(uint32_t)key;
		case MOUSE:
			return (2ULL << 40) | (uint64_t)(uint32_t)mouse;
		case JOY_BUTTON:
			return (3ULL << 40) | ((uint64_t)(p_joy_number & 0xFF) << 24) | (uint64_t)(uint32_t)joy_button;
		default:
			return 0;
	}
}

InputButtonRef InputButtonRef::from_key(Key p_key) {
	InputButtonRef ref;
	ref.kind = KEY;
	ref.key = p_key;
	return ref;
}

InputButtonRef InputButtonRef::parse(const String &p_name) {
	InputButtonRef ref;
	const String name = p_name.strip_edges().to_lower();
	if (name.is_empty()) {
		return ref;
	}

	if (name.begins_with("mouse ")) {
		int number = 0;
		if (parse_int(name.substr(6), number)) {
			switch (number) {
				case 0:
					ref.mouse = MouseButton::LEFT;
					break;
				case 1:
					ref.mouse = MouseButton::RIGHT;
					break;
				case 2:
					ref.mouse = MouseButton::MIDDLE;
					break;
				case 3:
					ref.mouse = MouseButton::MB_XBUTTON1;
					break;
				case 4:
					ref.mouse = MouseButton::MB_XBUTTON2;
					break;
				default:
					return ref;
			}
			ref.kind = MOUSE;
		}
		return ref;
	}

	if (name.begins_with("joystick ")) {
		// "joystick button 3" (any gamepad) or "joystick 2 button 3" (the second one).
		const Vector<String> parts = name.split(" ", false);
		int number = 0;
		int device = 0;
		if (parts.size() == 3 && parts[1] == "button" && parse_int(parts[2], number)) {
			ref.joy_number = 0;
		} else if (parts.size() == 4 && parts[2] == "button" && parse_int(parts[1], device) && parse_int(parts[3], number)) {
			ref.joy_number = device;
		} else {
			return ref;
		}
		const JoyButton button = joy_button_from_number(number);
		if (button == JoyButton::INVALID) {
			return ref;
		}
		ref.joy_button = button;
		ref.kind = JOY_BUTTON;
		return ref;
	}

	HashMap<String, Key> &keys = get_key_names();
	HashMap<String, Key>::Iterator it = keys.find(name);
	if (it) {
		ref.kind = KEY;
		ref.key = it->value;
		return ref;
	}
	// Anything else Godot knows by name ("Kp Enter", "Menu", ...).
	const Key found = find_keycode(p_name.strip_edges());
	if (found != Key::NONE) {
		ref.kind = KEY;
		ref.key = found;
	}
	return ref;
}
