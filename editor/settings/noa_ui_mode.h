/**************************************************************************/
/*  noa_ui_mode.h                                                         */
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

#include "editor/settings/editor_settings.h"

// Godot-Noa: the editor has two looks. "Unity" is the rebuilt editor (square menus, flat buttons, Unity menus,
// Unity layout, Unity shortcuts, Hierarchy and Project window extras). "Godot" is the editor as upstream ships it.
// Selected with the editor setting "interface/ui_mode". Parts that build the window at start read it once,
// so they follow a change after the editor restarts; the theme, layout and shortcut settings follow at once.
namespace NoaUIMode {
enum Mode {
	MODE_UNITY,
	MODE_GODOT,
};

inline bool is_unity() {
	// Before the settings exist (project manager, tests) the default is the Unity mode.
	if (!EditorSettings::get_singleton()) {
		return true;
	}
	return int(EDITOR_GET("interface/ui_mode")) == MODE_UNITY;
}

// Each look keeps its own dock layout per project, so switching back restores the arrangement. The Unity look
// keeps the file name the editor has always used here, so existing layouts stay.
inline const char *get_layout_file_name() {
	return is_unity() ? "editor_layout.cfg" : "editor_layout_godot.cfg";
}
} // namespace NoaUIMode
