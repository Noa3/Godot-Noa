/**************************************************************************/
/*  test_graph_script_nodes.h                                             */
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

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_GDSCRIPT_ENABLED

#include "../graph_script_nodes.h"

#include "tests/test_macros.h"

namespace TestGraphScriptNodes {

static const char *SOURCE =
		"class_name Healing\n"
		"extends Node\n"
		"\n"
		"## Heals the target.\n"
		"## It must have a health property.\n"
		"## @category Gameplay/Health\n"
		"static func heal(target: Node, amount: int, tint: Color = Color.RED) -> void:\n"
		"\tpass\n"
		"\n"
		"func instance_only(value: float, name: String, offset: Vector2):\n"
		"\tpass\n"
		"\n"
		"func _private():\n"
		"\tpass\n"
		"\n"
		"static func plain():\n"
		"\tpass\n";

static const GraphScriptNodeEntry *find_entry(const Vector<GraphScriptNodeEntry> &p_entries, const String &p_name) {
	for (const GraphScriptNodeEntry &e : p_entries) {
		if (e.name == p_name) {
			return &e;
		}
	}
	return nullptr;
}

TEST_CASE("[GraphScriptNodes] functions become menu entries with doc comment and category") {
	Vector<GraphScriptNodeEntry> entries;
	GraphScriptNodes::read_functions(SOURCE, "Healing.", true, "Classes/Healing", entries);

	// Only the public static functions of a class_name script.
	CHECK(entries.size() == 2);
	CHECK(find_entry(entries, "instance_only") == nullptr);
	CHECK(find_entry(entries, "_private") == nullptr);

	const GraphScriptNodeEntry *heal = find_entry(entries, "heal");
	REQUIRE(heal != nullptr);
	CHECK(heal->category == "Gameplay/Health");
	CHECK(heal->description == "Heals the target.\nIt must have a health property.");
	CHECK(heal->signature == "heal(target: Node, amount: int, tint: Color = Color.RED) -> void");
	// Parameters with a default value are left out of the inserted call.
	CHECK(heal->code == "Healing.heal(null, 0)");

	const GraphScriptNodeEntry *plain = find_entry(entries, "plain");
	REQUIRE(plain != nullptr);
	CHECK(plain->category == "Classes/Healing");
	CHECK(plain->description.is_empty());
	CHECK(plain->code == "Healing.plain()");
}

TEST_CASE("[GraphScriptNodes] instance functions of the open script and of autoloads are listed") {
	Vector<GraphScriptNodeEntry> entries;
	GraphScriptNodes::read_functions(SOURCE, "", false, "This Script", entries);
	const GraphScriptNodeEntry *instance_only = find_entry(entries, "instance_only");
	REQUIRE(instance_only != nullptr);
	CHECK(instance_only->code == "instance_only(0.0, \"\", Vector2.ZERO)");
	CHECK(instance_only->category == "This Script");
}

TEST_CASE("[GraphScriptNodes] placeholders fit the parameter type") {
	CHECK(GraphScriptNodes::get_placeholder("int") == "0");
	CHECK(GraphScriptNodes::get_placeholder("float") == "0.0");
	CHECK(GraphScriptNodes::get_placeholder("bool") == "false");
	CHECK(GraphScriptNodes::get_placeholder("Vector3") == "Vector3.ZERO");
	CHECK(GraphScriptNodes::get_placeholder("Array[int]") == "[]");
	CHECK(GraphScriptNodes::get_placeholder("PackedStringArray") == "PackedStringArray()");
	CHECK(GraphScriptNodes::get_placeholder("Node2D") == "null");
	CHECK(GraphScriptNodes::get_placeholder("") == "null");
}

TEST_CASE("[GraphScriptNodes] built-in entries end with Custom Code") {
	const Vector<GraphScriptNodeEntry> entries = GraphScriptNodes::get_builtin_entries();
	REQUIRE(entries.size() > 1);
	CHECK(entries[entries.size() - 1].custom);
	CHECK(entries[0].category == "Basics");
}

} // namespace TestGraphScriptNodes

#endif // MODULE_GDSCRIPT_ENABLED
