/**************************************************************************/
/*  graph_script_class_members.h                                          */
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

#include "graph_script_nodes.h"

// Menu entries for the methods and properties of the type of a value, taken from the class
// database (engine classes) and the Variant types (Vector3, String, Array, ...). Used by the
// Add menu when a wire is pulled out of a value whose type is known.
class GraphScriptClassMembers {
public:
	// "Array[int]" -> "Array".
	static String get_base_type(const String &p_type);

	// Whether this type has members to offer.
	static bool has_members(const String &p_type);

	// Entries that use p_value_text (an expression of type p_type). Methods become calls
	// (`value.method(...)`, with `var result = ` in front when the method returns something),
	// properties become assignments (`value.property = ...`). With an empty p_value_text they
	// are used on the script itself (`method()`, `property = ...`). The entries are in the order they
	// should be shown: the common ones first, then the class itself, then its base classes.
	static void collect(const String &p_type, const String &p_value_text, Vector<GraphScriptNodeEntry> &r_entries);

	// The names that are offered first, for the type (only those the type has).
	static Vector<String> get_common_names();
};
