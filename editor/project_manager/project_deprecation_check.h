/**************************************************************************/
/*  project_deprecation_check.h                                           */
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

#include "editor/project_manager/project_compat_check.h"

// Looks for calls and properties that the engine documentation marks as deprecated, in the scripts (.gd, .cs) and
// text scenes of a project. Read-only. The scripts are only read as text, so the result is a hint: a name is
// reported when the file also names the class that declares it (or a class derived from it), and text scenes are
// checked by node type.
class ProjectDeprecationCheck {
public:
	struct Member {
		String class_name;
		String name; // As documented (snake_case).
		String kind; // "method", "property", "signal" or "constant".
		String message; // The deprecation note with the BBCode removed. Can be empty.
	};

	struct Input {
		String project_path;
		Vector<String> scripts; // Project-relative paths of .gd and .cs files.
		Vector<String> text_resources; // Project-relative paths of .tscn and .tres files.
	};

	// The members the built-in documentation marks as deprecated. Loaded once from the compressed class reference.
	static const Vector<Member> &get_deprecated_members();

	// Adds one info finding per deprecated member that is used. p_members is what get_deprecated_members() returns,
	// or a list made for a test.
	static void check(const Input &p_input, const Vector<Member> &p_members, Vector<ProjectCompatCheck::Finding> &r_findings);

	// "[member format]" -> "format", "[b]x[/b]" -> "x".
	static String strip_bbcode(const String &p_text);
	// "set_suffix" -> "SetSuffix", "scaling_3d_mode" -> "Scaling3DMode".
	static String snake_to_pascal(const String &p_name);

private:
	static const int MAX_SCRIPT_SIZE = 4 * 1024 * 1024;
	static const int MAX_PLACES_SHOWN = 3;
};
