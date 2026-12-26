/**************************************************************************/
/*  godot_noa_slim_template.h                                             */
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

class EditorExportPreset;
template <typename T>
class Ref;

class GodotNoaSlimTemplate {
public:
	static constexpr const char *OPTION_NAME = "godot_noa/slim_template";
	// Modules (comma separated, names as in modules/) that stay in the slim template whatever the scan finds, for classes
	// that the scan cannot see: created from strings, in .pck files, in C# code.
	static constexpr const char *KEEP_MODULES_OPTION_NAME = "godot_noa/keep_modules";

	// Returns true when the preset asks for a slim template.
	static bool is_enabled(const Ref<EditorExportPreset> &p_preset);

	// Checks that everything needed to build is present. Returns an empty string when OK,
	// otherwise a human readable explanation of what is missing.
	static String check_requirements();

	// Scans the project, builds (or reuses a cached) slim template for the preset and returns its path.
	// On failure returns an empty string and puts the reason in r_error.
	static String get_template(const Ref<EditorExportPreset> &p_preset, bool p_debug, String &r_error);
};
