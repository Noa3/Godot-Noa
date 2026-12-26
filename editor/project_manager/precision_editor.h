/**************************************************************************/
/*  precision_editor.h                                                    */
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
#include "core/variant/variant.h"

// Godot-Noa: normal and double precision are two builds of the engine. A project that was saved by a double precision
// editor says so ("Double Precision" in config/features). This finds the editor with the other precision next to the
// running one (or from an editor setting), so the project manager can open each project with the matching editor.
class PrecisionEditor {
	static String _find_next_to_this_editor(bool p_double, String *r_looked_for = nullptr);

public:
	static bool is_double_build();
	static bool matching_enabled();

	// Does project.godot of this project say that it was saved with a double precision editor?
	static bool project_wants_double(const PackedStringArray &p_features);
	static bool project_path_wants_double(const String &p_project_path);

	// Path of the editor with the other precision than this one: the editor setting, else a file in the folder of the
	// running editor whose name is this editor's name with "double" added (or removed). Empty if there is none.
	// r_looked_for gets the name that was expected first, for messages.
	static String find_other_editor(String *r_looked_for = nullptr);

	// The editor that should open a project with these features: this editor, or the other one when the precision
	// differs and the other one exists. Empty means "this editor" is the only choice (r_missing is true when the project
	// needs the other precision but there is no such editor).
	static String get_editor_for_features(const PackedStringArray &p_features, bool *r_missing = nullptr, String *r_looked_for = nullptr);
	static String get_editor_for_project(const String &p_project_path, bool *r_missing = nullptr, String *r_looked_for = nullptr);
};
