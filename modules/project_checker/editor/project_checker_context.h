/**************************************************************************/
/*  project_checker_context.h                                             */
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

#ifdef TOOLS_ENABLED

#include "project_checker.h"

// What the checks share: the file list, what the scenes and scripts were found to use, and where findings go.
struct ProjectChecker::Context {
	Options opts;
	Vector<Finding> findings;
	HashMap<String, int> counts;
	HashMap<String, int> dropped;

	Vector<String> files; // "res://..." paths of all project files (hidden folders and nested projects left out).
	HashMap<String, int64_t> sizes;
	HashSet<String> dirs; // "res://dir/".
	HashMap<String, String> scripts; // .gd files that are not too large: path -> text.

	// Found by scanning scenes and resources.
	HashSet<String> textures_in_3d; // Used by a 3D material.
	HashSet<String> textures_in_3d_with_mipmaps; // ... of which the material filters with mipmaps.
	bool has_3d = false; // Anything that points to 3D content.
	bool maybe_3d = false; // Binary scenes or unreadable files: 3D content cannot be ruled out.

	String disk(const String &p_path) const;
	bool exists(const String &p_path) const;
	String read_text(const String &p_path, int64_t p_max_bytes = 16 * 1024 * 1024) const;
	bool enabled(const String &p_check) const { return !opts.disabled_checks.has(p_check); }
	void step(const String &p_step, int p_index, int p_count) const;

	void collect_files();
	void scan_usage();

	void report(const String &p_check, Severity p_severity, const String &p_category, const String &p_path, int p_line, const String &p_title, const String &p_explanation, int64_t p_saves = 0, const Fix &p_fix = Fix());
	void finish();
};

namespace ProjectCheckerUtil {
// Value of name="..." inside a [header line] of a scene or resource file (empty if absent).
String get_attribute(const String &p_line, const String &p_name);
bool is_image_extension(const String &p_ext);
// A line of GDScript without its comment. With p_blank_strings the text inside string literals is replaced by spaces
// (the quotes stay), so that searching it does not find names that are only text.
String strip_gdscript_line(const String &p_line, bool p_blank_strings);
String human_size(int64_t p_bytes);
} //namespace ProjectCheckerUtil

#endif // TOOLS_ENABLED
