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
// A parameter of a function that is offered as a node.
struct GraphScriptNodeParam {
	String name;
	String type; // As written, empty if untyped.
	String default_text; // Empty if the parameter has no default.
};

struct GraphScriptNodeEntry {
	String name; // Shown in the menu, the function name.
	String category; // "Gameplay/Health"; folders are separated by "/".
	String description; // From the doc comment, without the @category line.
	String signature; // "heal(target: Node, amount: int = 10) -> void"
	String code; // The statement that is inserted, with placeholder values.
	String source_path; // Script the function comes from, empty for built-in entries.
	bool custom = false; // "Custom Code...": the menu asks for the text.

	// For a call: what is in front of the name (`Stats.`), and the parameters. Used to put a
	// value that is dragged out of a node into a fitting parameter.
	String call_prefix;
	Vector<GraphScriptNodeParam> parameters;
	// For the basics that take one value (Print, Variable, ...): the statement with the
	// marker GraphScriptNodes::VALUE_MARKER where the value goes, and the type it needs
	// (empty: any).
	String value_template;
	String value_type;
	// Comes from the class database: a method or property of the type of a value. Such entries
	// keep the order they are generated in and are listed behind the basics.
	bool engine = false;
};

class GraphScriptNodes {
public:
	// Functions of one script that can be called from a graph.
	// p_prefix is put in front of the call ("Stats." or ""), p_static_only keeps only
	// static functions. Functions that start with "_" are private and left out.
	static void read_functions(const String &p_source, const String &p_prefix, bool p_static_only, const String &p_default_category, Vector<GraphScriptNodeEntry> &r_entries);

	// The variables of one script as "Set x" entries (`prefix x = placeholder`). Names that
	// start with "_" are left out.
	static void read_variables(const String &p_source, const String &p_prefix, const String &p_category, Vector<GraphScriptNodeEntry> &r_entries);

	// The members of a script class and of everything it extends. p_type is a `class_name` or a
	// script path; the chain ends with the engine class and its members from the class
	// database. p_value_text is the value the members are used on ("enemy"); empty for the
	// open script itself (`self`, calls without a prefix). The functions and variables of
	// p_current_path are left out, they are already in "This Script".
	static void collect_class_members(const String &p_type, const String &p_value_text, const String &p_current_path, Vector<GraphScriptNodeEntry> &r_entries);

	// The functions the open script, the autoloads and the global classes offer.
	static void collect_project(const String &p_current_path, const String &p_current_source, Vector<GraphScriptNodeEntry> &r_entries);

	// Print, Variable, If, ... and Custom Code.
	static Vector<GraphScriptNodeEntry> get_builtin_entries();

	// A value that is valid for a parameter of this type, used until a value is connected.
	static String get_placeholder(const String &p_type);

	// Where the value goes in GraphScriptNodeEntry::value_template.
	static const char *VALUE_MARKER;

	// Can a value of type p_value be given to something that takes p_param? Unknown types
	// (empty) fit everything; int fits float; classes fit their base classes.
	static bool types_compatible(const String &p_param, const String &p_value);

	// The entry as it would be inserted with p_value_text (an expression of type p_value_type)
	// as its argument: the first parameter that takes it, or the value of a basic. Returns
	// false when the entry has no place for such a value.
	static bool make_entry_for_value(const GraphScriptNodeEntry &p_entry, const String &p_value_type, const String &p_value_text, GraphScriptNodeEntry &r_entry);

	// The entry as a value that can be put into an input that takes p_wanted_type (empty: any):
	// a function that returns something becomes its call, a variable or property its name. The
	// expression is in r_entry.code. Returns false for entries that give no value (statements,
	// functions that return void, Custom Code) or whose type does not fit.
	static bool make_value_entry(const GraphScriptNodeEntry &p_entry, const String &p_wanted_type, GraphScriptNodeEntry &r_entry);
};
