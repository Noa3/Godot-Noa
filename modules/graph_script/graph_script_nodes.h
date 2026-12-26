/**************************************************************************/
/*  graph_script_nodes.h                                                  */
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
#include "core/templates/vector.h"

// One entry of the graph's Add menu: a statement that can be inserted.
//
// Besides the built-in basics, every function of the project's own scripts can be used
// as a node: the functions of the script that is open, all functions of autoload scripts
// (called as `AutoloadName.function()`), and the static functions of scripts with a
// `class_name` (called as `ClassName.function()`). Nothing has to be registered. The
// description comes from the `##` doc comment above the function, and a line
// `@category Some/Path` in that comment chooses where it appears in the menu.
struct GraphScriptNodeEntry {
	String name; // Shown in the menu, the function name.
	String category; // "Gameplay/Health"; folders are separated by "/".
	String description; // From the doc comment, without the @category line.
	String signature; // "heal(target: Node, amount: int = 10) -> void"
	String code; // The statement that is inserted, with placeholder values.
	String source_path; // Script the function comes from, empty for built-in entries.
	bool custom = false; // "Custom Code...": the menu asks for the text.
};

class GraphScriptNodes {
public:
	// Functions of one script that can be called from a graph.
	// p_prefix is put in front of the call ("Stats." or ""), p_static_only keeps only
	// static functions. Functions that start with "_" are private and left out.
	static void read_functions(const String &p_source, const String &p_prefix, bool p_static_only, const String &p_default_category, Vector<GraphScriptNodeEntry> &r_entries);

	// The functions the open script, the autoloads and the global classes offer.
	static void collect_project(const String &p_current_path, const String &p_current_source, Vector<GraphScriptNodeEntry> &r_entries);

	// Print, Variable, If, ... and Custom Code.
	static Vector<GraphScriptNodeEntry> get_builtin_entries();

	// A value that is valid for a parameter of this type, used until a value is connected.
	static String get_placeholder(const String &p_type);
};
