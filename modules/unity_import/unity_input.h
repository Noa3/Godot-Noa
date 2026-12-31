/**************************************************************************/
/*  unity_input.h                                                         */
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

#include "core/string/ustring.h"
#include "core/variant/array.h"

// Takes over the input settings of a Unity project: the old Input Manager axes ("ProjectSettings/InputManager.asset")
// become the project setting "input_manager/axes" of the input_system module, and an Input System asset
// (".inputactions", the same JSON layout) becomes the project action set.
class UnityInput {
public:
	struct Result {
		Array axes; // Dictionaries as the input_system module expects them (snake_case keys).
		Vector<String> warnings;
	};

	// Reads the text of an InputManager.asset. Returns ERR_PARSE_ERROR when it holds no InputManager document.
	static Error convert_axes_text(const String &p_text, Result &r_result);
	static Error convert_axes_file(const String &p_path, Result &r_result);

	// Looks for the action asset that Unity uses for the whole project: "Assets/InputSystem_Actions.inputactions", or
	// the only ".inputactions" file below "Assets". Returns a res:// path, or an empty string when there is none or
	// more than one.
	static String find_project_actions(const String &p_project_dir);

	// Lines for the project.godot of the converted project (without sections the caller writes itself).
	static Vector<String> make_project_settings(const String &p_project_dir, Vector<String> &r_warnings);
};
