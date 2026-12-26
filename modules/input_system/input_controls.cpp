/**************************************************************************/
/*  input_controls.cpp                                                    */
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

#include "input_controls.h"

#include "input_manager.h"

#include "core/input/input.h"
#include "core/templates/hash_map.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

namespace {

HashMap<String, Key> &key_table() {
	static HashMap<String, Key> table;
	if (!table.is_empty()) {
		return table;
	}
	for (int i = 0; i < 26; i++) {
		table[String::chr('a' + i)] = (Key)((int)Key::A + i);
	}
	for (int i = 0; i < 10; i++) {
		table[String::num_int64(i)] = (Key)((int)Key::KEY_0 + i);
		table["numpad" + String::num_int64(i)] = (Key)((int)Key::KP_0 + i);
	}
	for (int i = 1; i <= 24; i++) {
		table["f" + String::num_int64(i)] = (Key)((int)Key::F1 + i - 1);
	}
	table["space"] = Key::SPACE;
	table["enter"] = Key::ENTER;
	table["tab"] = Key::TAB;
	table["escape"] = Key::ESCAPE;
	table["backspace"] = Key::BACKSPACE;
	table["delete"] = Key::KEY_DELETE;
	table["insert"] = Key::INSERT;
	table["home"] = Key::HOME;
	table["end"] = Key::END;
	table["pageup"] = Key::PAGEUP;
	table["pagedown"] = Key::PAGEDOWN;
	table["uparrow"] = Key::UP;
	table["downarrow"] = Key::DOWN;
	table["leftarrow"] = Key::LEFT;
	table["rightarrow"] = Key::RIGHT;
	table["capslock"] = Key::CAPSLOCK;
	table["numlock"] = Key::NUMLOCK;
	table["scrolllock"] = Key::SCROLLLOCK;
	table["pause"] = Key::PAUSE;
	table["printscreen"] = Key::PRINT;
	table["contextmenu"] = Key::MENU;
	table["numpadenter"] = Key::KP_ENTER;
	table["numpadplus"] = Key::KP_ADD;
	table["numpadminus"] = Key::KP_SUBTRACT;
	table["numpadmultiply"] = Key::KP_MULTIPLY;
	table["numpaddivide"] = Key::KP_DIVIDE;
	table["numpadperiod"] = Key::KP_PERIOD;
	table["backquote"] = Key::QUOTELEFT;
	table["minus"] = Key::MINUS;
	table["equals"] = Key::EQUAL;
	table["leftbracket"] = Key::BRACKETLEFT;
	table["rightbracket"] = Key::BRACKETRIGHT;
	table["semicolon"] = Key::SEMICOLON;
	table["quote"] = Key::APOSTROPHE;
	table["comma"] = Key::COMMA;
	table["period"] = Key::PERIOD;
	table["slash"] = Key::SLASH;
	table["backslash"] = Key::BACKSLASH;
	// Godot reports both sides of a modifier as one key.
	for (const char *name : { "shift", "leftshift", "rightshift" }) {
		table[name] = Key::SHIFT;
	}
	for (const char *name : { "ctrl", "leftctrl", "rightctrl" }) {
		table[name] = Key::CTRL;
	}
	for (const char *name : { "alt", "leftalt", "rightalt" }) {
		table[name] = Key::ALT;
	}
	for (const char *name : { "leftmeta", "rightmeta", "leftwindows", "rightwindows", "leftcommand", "rightcommand", "leftapple", "rightapple" }) {
		table[name] = Key::META;
	}
	return table;
}

bool take_part(const Vector<String> &p_parts, int p_index, InputControl &r_control, bool p_allow_direction) {
	if (p_index >= p_parts.size()) {
		return true;
	}
	const String p = p_parts[p_index].to_lower();
	if (p == "x") {
		r_control.part = InputControl::X;
	} else if (p == "y") {
		r_control.part = InputControl::Y;
	} else if (p_allow_direction && p == "up") {
		r_control.part = InputControl::UP;
	} else if (p_allow_direction && p == "down") {
		r_control.part = InputControl::DOWN;
	} else if (p_allow_direction && p == "left") {
		r_control.part = InputControl::LEFT;
	} else if (p_allow_direction && p == "right") {
		r_control.part = InputControl::RIGHT;
	} else {
		return false;
	}
	return p_index + 1 == p_parts.size();
}

// The part of a vector a control gives (whole, one axis or one half axis).
InputValue pick_part(const Vector2 &p_v, InputControl::Part p_part) {
	switch (p_part) {
		case InputControl::X:
			return InputValue::of_float(p_v.x);
		case InputControl::Y:
			return InputValue::of_float(p_v.y);
		case InputControl::UP:
			return InputValue::of_float(MAX(0.0f, p_v.y));
		case InputControl::DOWN:
			return InputValue::of_float(MAX(0.0f, -p_v.y));
		case InputControl::LEFT:
			return InputValue::of_float(MAX(0.0f, -p_v.x));
		case InputControl::RIGHT:
			return InputValue::of_float(MAX(0.0f, p_v.x));
		default:
			return InputValue::of_vector(p_v);
	}
}

// Dead zone of sticks: nothing below the inner radius, full at the outer one.
Vector2 stick_deadzone(const Vector2 &p_v, float p_min = 0.125f, float p_max = 0.925f) {
	const float len = p_v.length();
	if (len <= p_min) {
		return Vector2();
	}
	const float scaled = CLAMP((len - p_min) / (p_max - p_min), 0.0f, 1.0f);
	return p_v / len * scaled;
}

bool larger(const InputValue &p_a, const InputValue &p_b) {
	return p_a.magnitude() > p_b.magnitude();
}

} // namespace

Key InputControlLookup::key_from_name(const String &p_name) {
	HashMap<String, Key>::Iterator it = key_table().find(p_name.to_lower());
	return it ? it->value : Key::NONE;
}

String InputControlLookup::name_from_key(Key p_key) {
	// Unity-style spelling for the keys that are not a single character.
	static const struct {
		Key key;
		const char *name;
	} special[] = {
		{ Key::UP, "upArrow" },
		{ Key::DOWN, "downArrow" },
		{ Key::LEFT, "leftArrow" },
		{ Key::RIGHT, "rightArrow" },
		{ Key::PAGEUP, "pageUp" },
		{ Key::PAGEDOWN, "pageDown" },
		{ Key::CAPSLOCK, "capsLock" },
		{ Key::SHIFT, "shift" },
		{ Key::CTRL, "ctrl" },
		{ Key::ALT, "alt" },
		{ Key::META, "leftMeta" },
		{ Key::KEY_DELETE, "delete" },
		{ Key::KP_ENTER, "numpadEnter" },
		{ Key::QUOTELEFT, "backquote" },
		{ Key::APOSTROPHE, "quote" },
		{ Key::BRACKETLEFT, "leftBracket" },
		{ Key::BRACKETRIGHT, "rightBracket" },
		{ Key::EQUAL, "equals" },
	};
	for (const auto &entry : special) {
		if (entry.key == p_key) {
			return entry.name;
		}
	}
	for (const KeyValue<String, Key> &kv : key_table()) {
		if (kv.value == p_key && kv.key.length() > 0) {
			return kv.key;
		}
	}
	return String();
}

Vector<int> InputDevices::get_gamepads() const {
	Vector<int> out;
	Input *input = Input::get_singleton();
	if (!input) {
		return out;
	}
	TypedArray<int> pads = input->get_connected_joypads();
	for (int i = 0; i < pads.size(); i++) {
		const int id = pads[i];
		if (ids.is_empty() || ids.has(id)) {
			out.push_back(id);
		}
	}
	return out;
}

bool InputControl::is_vector() const {
	if (part != WHOLE) {
		return false;
	}
	switch (kind) {
		case MOUSE_DELTA:
		case MOUSE_SCROLL:
		case MOUSE_POSITION:
		case GAMEPAD_STICK:
		case GAMEPAD_DPAD:
		case TOUCH_POSITION:
		case TOUCH_DELTA:
		case POINTER_POSITION:
		case POINTER_DELTA:
			return true;
		default:
			return false;
	}
}

InputValue InputControl::read(const InputDevices &p_devices) const {
	Input *input = Input::get_singleton();
	InputManager *manager = InputManager::get_singleton();
	if (!input) {
		return InputValue::of_float(0);
	}
	switch (kind) {
		case KEY:
			return InputValue::of_float(p_devices.allows_keyboard_mouse() && input->is_physical_key_pressed(key) ? 1.0f : 0.0f);
		case KEY_ANY:
			return InputValue::of_float(p_devices.allows_keyboard_mouse() && manager && manager->is_any_key_pressed() ? 1.0f : 0.0f);
		case MOUSE_BUTTON:
			return InputValue::of_float(p_devices.allows_keyboard_mouse() && input->is_mouse_button_pressed(mouse) ? 1.0f : 0.0f);
		case MOUSE_DELTA: {
			// Moving the mouse up is positive.
			Vector2 d = p_devices.allows_keyboard_mouse() && manager ? manager->get_mouse_delta() : Vector2();
			return pick_part(Vector2(d.x, -d.y), part);
		}
		case MOUSE_SCROLL:
			return pick_part(p_devices.allows_keyboard_mouse() && manager ? manager->get_mouse_scroll_delta() : Vector2(), part);
		case MOUSE_POSITION: {
			SceneTree *tree = SceneTree::get_singleton();
			Vector2 p = p_devices.allows_keyboard_mouse() && tree && tree->get_root() ? tree->get_root()->get_mouse_position() : Vector2();
			return pick_part(p, part);
		}
		case GAMEPAD_BUTTON: {
			for (int pad : p_devices.get_gamepads()) {
				if (input->is_joy_button_pressed(pad, button)) {
					return InputValue::of_float(1);
				}
			}
			return InputValue::of_float(0);
		}
		case GAMEPAD_TRIGGER: {
			float best = 0;
			for (int pad : p_devices.get_gamepads()) {
				best = MAX(best, input->get_joy_axis(pad, side == 0 ? JoyAxis::TRIGGER_LEFT : JoyAxis::TRIGGER_RIGHT));
			}
			return InputValue::of_float(best);
		}
		case GAMEPAD_STICK: {
			InputValue best = InputValue::of_vector(Vector2());
			for (int pad : p_devices.get_gamepads()) {
				const Vector2 raw(input->get_joy_axis(pad, side == 0 ? JoyAxis::LEFT_X : JoyAxis::RIGHT_X), input->get_joy_axis(pad, side == 0 ? JoyAxis::LEFT_Y : JoyAxis::RIGHT_Y));
				// Up is positive.
				const InputValue v = InputValue::of_vector(stick_deadzone(Vector2(raw.x, -raw.y)));
				if (larger(v, best)) {
					best = v;
				}
			}
			return part == WHOLE ? best : pick_part(best.v, part);
		}
		case GAMEPAD_DPAD: {
			Vector2 best;
			for (int pad : p_devices.get_gamepads()) {
				Vector2 d;
				d.x = (input->is_joy_button_pressed(pad, JoyButton::DPAD_RIGHT) ? 1.0f : 0.0f) - (input->is_joy_button_pressed(pad, JoyButton::DPAD_LEFT) ? 1.0f : 0.0f);
				d.y = (input->is_joy_button_pressed(pad, JoyButton::DPAD_UP) ? 1.0f : 0.0f) - (input->is_joy_button_pressed(pad, JoyButton::DPAD_DOWN) ? 1.0f : 0.0f);
				if (d.length() > best.length()) {
					best = d;
				}
			}
			return pick_part(best, part);
		}
		case TOUCH_PRESS:
			return InputValue::of_float(p_devices.allows_touch() && manager && manager->is_touch_pressed() ? 1.0f : 0.0f);
		case TOUCH_POSITION:
			return pick_part(p_devices.allows_touch() && manager ? manager->get_touch_position() : Vector2(), part);
		case TOUCH_DELTA: {
			Vector2 d = p_devices.allows_touch() && manager ? manager->get_touch_delta() : Vector2();
			return pick_part(Vector2(d.x, -d.y), part);
		}
		case POINTER_PRESS: {
			const bool mouse_down = p_devices.allows_keyboard_mouse() && input->is_mouse_button_pressed(MouseButton::LEFT);
			const bool touch_down = p_devices.allows_touch() && manager && manager->is_touch_pressed();
			return InputValue::of_float(mouse_down || touch_down ? 1.0f : 0.0f);
		}
		case POINTER_POSITION: {
			InputControl c;
			c.kind = (p_devices.allows_touch() && manager && manager->is_touch_pressed()) ? TOUCH_POSITION : MOUSE_POSITION;
			c.part = part;
			return c.read(p_devices);
		}
		case POINTER_DELTA: {
			InputControl a;
			a.kind = MOUSE_DELTA;
			a.part = part;
			InputControl b;
			b.kind = TOUCH_DELTA;
			b.part = part;
			const InputValue va = a.read(p_devices);
			const InputValue vb = b.read(p_devices);
			return larger(vb, va) ? vb : va;
		}
		default:
			return InputValue::of_float(0);
	}
}

Vector<InputControl> InputControl::parse(const String &p_path) {
	Vector<InputControl> out;
	String path = p_path.strip_edges();
	if (path.is_empty()) {
		return out;
	}

	// Usages that stand for the same thing on several devices.
	if (path.begins_with("*/{")) {
		const String usage = path.substr(3, path.length() - 4).to_lower();
		Vector<String> paths;
		if (usage == "submit") {
			paths = Vector<String>({ "<Keyboard>/enter", "<Keyboard>/space", "<Gamepad>/buttonSouth" });
		} else if (usage == "cancel" || usage == "back") {
			paths = Vector<String>({ "<Keyboard>/escape", "<Gamepad>/buttonEast" });
		} else if (usage == "primaryaction") {
			paths = Vector<String>({ "<Mouse>/leftButton", "<Gamepad>/buttonSouth" });
		} else if (usage == "secondaryaction") {
			paths = Vector<String>({ "<Mouse>/rightButton", "<Gamepad>/buttonWest" });
		}
		for (const String &p : paths) {
			out.append_array(parse(p));
		}
		return out;
	}

	if (!path.begins_with("<")) {
		return out;
	}
	const int close = path.find_char('>');
	if (close < 0) {
		return out;
	}
	const String device = path.substr(1, close - 1).to_lower();
	String rest = path.substr(close + 1);
	// A usage in braces after the device ("<Gamepad>{LeftHand}/stick") is not supported and ignored.
	if (rest.begins_with("{")) {
		const int end = rest.find_char('}');
		if (end < 0) {
			return out;
		}
		rest = rest.substr(end + 1);
	}
	if (!rest.begins_with("/")) {
		return out;
	}
	const Vector<String> parts = rest.substr(1).split("/", false);
	if (parts.is_empty()) {
		return out;
	}
	const String control = parts[0].to_lower();
	InputControl c;

	if (device == "keyboard") {
		if (control == "anykey") {
			c.kind = KEY_ANY;
		} else {
			c.key = InputControlLookup::key_from_name(control);
			if (c.key == Key::NONE) {
				return out;
			}
			c.kind = KEY;
		}
		if (parts.size() == 1) {
			out.push_back(c);
		}
		return out;
	}

	if (device == "mouse" || device == "pointer") {
		const bool pointer = device == "pointer";
		if (control == "leftbutton" || (pointer && control == "press")) {
			c.kind = pointer ? POINTER_PRESS : MOUSE_BUTTON;
			c.mouse = MouseButton::LEFT;
		} else if (!pointer && control == "rightbutton") {
			c.kind = MOUSE_BUTTON;
			c.mouse = MouseButton::RIGHT;
		} else if (!pointer && control == "middlebutton") {
			c.kind = MOUSE_BUTTON;
			c.mouse = MouseButton::MIDDLE;
		} else if (!pointer && control == "backbutton") {
			c.kind = MOUSE_BUTTON;
			c.mouse = MouseButton::MB_XBUTTON1;
		} else if (!pointer && control == "forwardbutton") {
			c.kind = MOUSE_BUTTON;
			c.mouse = MouseButton::MB_XBUTTON2;
		} else if (control == "delta") {
			c.kind = pointer ? POINTER_DELTA : MOUSE_DELTA;
			if (!take_part(parts, 1, c, true)) {
				return out;
			}
			out.push_back(c);
			return out;
		} else if (control == "position") {
			c.kind = pointer ? POINTER_POSITION : MOUSE_POSITION;
			if (!take_part(parts, 1, c, false)) {
				return out;
			}
			out.push_back(c);
			return out;
		} else if (!pointer && control == "scroll") {
			c.kind = MOUSE_SCROLL;
			if (!take_part(parts, 1, c, true)) {
				return out;
			}
			out.push_back(c);
			return out;
		} else {
			return out;
		}
		if (parts.size() == 1) {
			out.push_back(c);
		}
		return out;
	}

	if (device == "gamepad") {
		static const struct {
			const char *name;
			JoyButton button;
		} buttons[] = {
			{ "buttonsouth", JoyButton::A },
			{ "a", JoyButton::A },
			{ "cross", JoyButton::A },
			{ "buttoneast", JoyButton::B },
			{ "b", JoyButton::B },
			{ "circle", JoyButton::B },
			{ "buttonwest", JoyButton::X },
			{ "x", JoyButton::X },
			{ "square", JoyButton::X },
			{ "buttonnorth", JoyButton::Y },
			{ "y", JoyButton::Y },
			{ "triangle", JoyButton::Y },
			{ "leftshoulder", JoyButton::LEFT_SHOULDER },
			{ "rightshoulder", JoyButton::RIGHT_SHOULDER },
			{ "leftstickpress", JoyButton::LEFT_STICK },
			{ "rightstickpress", JoyButton::RIGHT_STICK },
			{ "select", JoyButton::BACK },
			{ "start", JoyButton::START },
			{ "systembutton", JoyButton::GUIDE },
		};
		for (const auto &b : buttons) {
			if (control == b.name) {
				if (parts.size() != 1) {
					return out;
				}
				c.kind = GAMEPAD_BUTTON;
				c.button = b.button;
				out.push_back(c);
				return out;
			}
		}
		if (control == "lefttrigger" || control == "righttrigger") {
			c.kind = GAMEPAD_TRIGGER;
			c.side = control == "righttrigger" ? 1 : 0;
			if (parts.size() == 1) {
				out.push_back(c);
			}
			return out;
		}
		if (control == "leftstick" || control == "rightstick") {
			c.kind = GAMEPAD_STICK;
			c.side = control == "rightstick" ? 1 : 0;
			if (take_part(parts, 1, c, true)) {
				out.push_back(c);
			}
			return out;
		}
		if (control == "dpad") {
			c.kind = GAMEPAD_DPAD;
			if (take_part(parts, 1, c, true)) {
				out.push_back(c);
			}
			return out;
		}
		return out;
	}

	if (device == "touchscreen") {
		if (control != "primarytouch" || parts.size() < 2) {
			return out;
		}
		const String what = parts[1].to_lower();
		if (what == "press" && parts.size() == 2) {
			c.kind = TOUCH_PRESS;
		} else if (what == "position" || what == "delta") {
			c.kind = what == "position" ? TOUCH_POSITION : TOUCH_DELTA;
			if (!take_part(parts, 2, c, what == "delta")) {
				return out;
			}
		} else {
			return out;
		}
		out.push_back(c);
		return out;
	}
	return out;
}

String InputControl::get_display_name(const String &p_path) {
	const int slash = p_path.find_char('/');
	String name = slash >= 0 ? p_path.substr(slash + 1) : p_path;
	if (name.is_empty()) {
		return name;
	}
	return name.substr(0, 1).to_upper() + name.substr(1);
}
