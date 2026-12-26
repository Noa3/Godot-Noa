/**************************************************************************/
/*  input_names.h                                                         */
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
#include "core/os/keyboard.h"
#include "core/string/ustring.h"

// Turns the button names of the old-style axis definitions ("left shift", "mouse 1", "joystick button 0",
// "joystick 2 button 3", "[5]", "f3", ...) into something that can be asked from the input state.
struct InputButtonRef {
	enum Kind {
		NONE,
		KEY,
		MOUSE,
		JOY_BUTTON,
	};

	Kind kind = NONE;
	Key key = Key::NONE;
	MouseButton mouse = MouseButton::NONE;
	JoyButton joy_button = JoyButton::INVALID;
	// 0 means any gamepad, 1..16 a specific one (the device with id number-1).
	int joy_number = 0;

	bool is_valid() const { return kind != NONE; }

	// Unique number for edge tracking: the same button always gives the same id, whichever name was used.
	uint64_t get_id(int p_joy_number) const;

	static InputButtonRef parse(const String &p_name);
	static InputButtonRef from_key(Key p_key);
	// Maps the button numbers of a classic Xbox pad ("joystick button 0" is A) onto Godot's gamepad buttons.
	static JoyButton joy_button_from_number(int p_number);
};
