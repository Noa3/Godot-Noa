/**************************************************************************/
/*  input_controls.h                                                      */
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

#pragma once

#include "core/input/input_enums.h"
#include "core/math/vector2.h"
#include "core/os/keyboard.h"
#include "core/string/ustring.h"
#include "core/templates/vector.h"
#include "core/variant/variant.h"

// A value read from a control: a number (button, axis) or a 2D vector (stick, D-pad, mouse movement).
// Vector values have y pointing up, as sticks and D-pads do in the input system this one follows.
struct InputValue {
	Vector2 v;
	bool vec = false;

	static InputValue of_float(float p_value) {
		InputValue r;
		r.v.x = p_value;
		return r;
	}
	static InputValue of_vector(const Vector2 &p_value) {
		InputValue r;
		r.v = p_value;
		r.vec = true;
		return r;
	}
	float magnitude() const { return vec ? v.length() : Math::abs(v.x); }
	float as_float() const { return vec ? v.length() : v.x; }
	Variant to_variant() const {
		return vec ? Variant(v) : Variant(v.x);
	}
};

// Which devices an action set reads from. Empty means all of them.
struct InputDevices {
	enum {
		KEYBOARD_MOUSE = -1,
		TOUCH = -2,
	};
	Vector<int> ids;

	bool allows_keyboard_mouse() const { return ids.is_empty() || ids.has(KEYBOARD_MOUSE); }
	bool allows_touch() const { return ids.is_empty() || ids.has(TOUCH); }
	// Gamepads (device ids of 0 or more) that may be read.
	Vector<int> get_gamepads() const;
};

// One physical control named by a path such as "<Keyboard>/space" or "<Gamepad>/leftStick/up".
struct InputControl {
	enum Kind {
		NONE,
		KEY,
		KEY_ANY,
		MOUSE_BUTTON,
		MOUSE_DELTA,
		MOUSE_SCROLL,
		MOUSE_POSITION,
		GAMEPAD_BUTTON,
		GAMEPAD_TRIGGER,
		GAMEPAD_STICK,
		GAMEPAD_DPAD,
		TOUCH_PRESS,
		TOUCH_POSITION,
		TOUCH_DELTA,
		POINTER_PRESS,
		POINTER_POSITION,
		POINTER_DELTA,
	};
	// Which part of a 2D control: the vector itself, one axis, or one direction.
	enum Part {
		WHOLE,
		X,
		Y,
		UP,
		DOWN,
		LEFT,
		RIGHT,
	};

	Kind kind = NONE;
	Part part = WHOLE;
	Key key = Key::NONE;
	MouseButton mouse = MouseButton::NONE;
	JoyButton button = JoyButton::INVALID;
	JoyAxis axis = JoyAxis::INVALID;
	// Left (0) or right (1) stick or trigger.
	int side = 0;

	bool is_vector() const;
	InputValue read(const InputDevices &p_devices) const;

	// A path can name several controls (usages such as "*/{Submit}"). Unknown paths give an empty list.
	static Vector<InputControl> parse(const String &p_path);
	// For messages: "<Keyboard>/space" gives "Space" style names. Used by the rebinding code later.
	static String get_display_name(const String &p_path);
};

namespace InputControlLookup {
// Key of the keyboard control name ("space", "leftShift", "numpad3"), NONE if unknown.
Key key_from_name(const String &p_name);
String name_from_key(Key p_key);
} // namespace InputControlLookup
