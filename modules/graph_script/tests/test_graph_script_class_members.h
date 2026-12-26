/**************************************************************************/
/*  test_graph_script_class_members.h                                     */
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

#include "tests/test_macros.h"

#ifdef MODULE_GDSCRIPT_ENABLED

#include "modules/graph_script/graph_script_class_members.h"
#include "modules/graph_script/graph_script_reader.h"

namespace TestGraphScriptClassMembers {

static const GraphScriptNodeEntry *find_entry(const Vector<GraphScriptNodeEntry> &p_entries, const String &p_category, const String &p_name) {
	for (const GraphScriptNodeEntry &e : p_entries) {
		if (e.category == p_category && e.name == p_name) {
			return &e;
		}
	}
	return nullptr;
}

TEST_CASE("[GraphScriptClassMembers] an engine class offers its methods and properties") {
	CHECK(GraphScriptClassMembers::has_members("Label"));
	CHECK(GraphScriptClassMembers::has_members("Vector3"));
	CHECK(GraphScriptClassMembers::has_members("Array[int]"));
	CHECK_FALSE(GraphScriptClassMembers::has_members("Enemy"));
	CHECK_FALSE(GraphScriptClassMembers::has_members(""));
	CHECK(GraphScriptClassMembers::get_base_type("Array[int]") == "Array");

	Vector<GraphScriptNodeEntry> entries;
	GraphScriptClassMembers::collect("Label", "lbl", entries);
	REQUIRE(entries.size() > 50);
	for (const GraphScriptNodeEntry &e : entries) {
		CHECK(e.engine);
	}

	// The common ones come first, in the order of the list.
	REQUIRE(entries[0].category == "Common");
	CHECK(entries[0].name == "queue_free");
	CHECK(entries[1].name == "add_child");
	const GraphScriptNodeEntry *queue_free = find_entry(entries, "Common", "queue_free");
	REQUIRE(queue_free != nullptr);
	CHECK(queue_free->code == "lbl.queue_free()");

	// A method of the class itself, a property, and a method of a base class.
	const GraphScriptNodeEntry *set_text = find_entry(entries, "Label", "set_text");
	REQUIRE(set_text != nullptr);
	CHECK(set_text->code == "lbl.set_text(\"\")");
	const GraphScriptNodeEntry *text_property = find_entry(entries, "Label", "Set text");
	REQUIRE(text_property != nullptr);
	CHECK(text_property->code == "lbl.text = \"\"");
	const GraphScriptNodeEntry *get_node = find_entry(entries, "Node", "get_node");
	REQUIRE(get_node != nullptr);
	CHECK(get_node->code == "var node = lbl.get_node(NodePath())");

	// Virtual and private methods are left out.
	CHECK(find_entry(entries, "Node", "_ready") == nullptr);
	CHECK(find_entry(entries, "Node", "_process") == nullptr);

	// Own class before base classes.
	int label_index = -1;
	int node_index = -1;
	for (int i = 0; i < entries.size(); i++) {
		if (label_index < 0 && entries[i].category == "Label") {
			label_index = i;
		}
		if (node_index < 0 && entries[i].category == "Node") {
			node_index = i;
		}
	}
	CHECK(label_index >= 0);
	CHECK(label_index < node_index);
}

TEST_CASE("[GraphScriptClassMembers] built-in types offer their methods") {
	Vector<GraphScriptNodeEntry> entries;
	GraphScriptClassMembers::collect("Vector3", "v", entries);
	const GraphScriptNodeEntry *normalized = find_entry(entries, "Vector3", "normalized");
	REQUIRE(normalized != nullptr);
	CHECK(normalized->code == "var normalized = v.normalized()");
	const GraphScriptNodeEntry *set_x = find_entry(entries, "Vector3", "Set x");
	REQUIRE(set_x != nullptr);
	CHECK(set_x->code == "v.x = 0.0");

	entries.clear();
	GraphScriptClassMembers::collect("Array[int]", "list", entries);
	const GraphScriptNodeEntry *append = find_entry(entries, "Array", "append");
	REQUIRE(append != nullptr);
	CHECK(append->code == "list.append(null)");
}

TEST_CASE("[GraphScriptReader] a variable gets the type of its plain initializer") {
	const String source = "extends Node\n\nfunc go():\n\tvar a = Label.new()\n\tvar b := Vector3(1, 2, 3)\n\tvar c = 5\n\tvar d = \"x\"\n\tvar e = foo()\n\tvar f: Node = Label.new()\n\tvar g = []\n";
	GraphScriptResult result;
	GraphScriptReader::read(source, "res://infer.gd", result);
	const GraphScriptFunction *func = nullptr;
	for (const GraphScriptFunction &f : result.functions) {
		if (f.name == "go") {
			func = &f;
		}
	}
	REQUIRE(func != nullptr);
	HashMap<String, String> types;
	for (const GraphScriptNode &n : func->nodes) {
		if (n.category == "Variable") {
			for (const GraphScriptPort &out : n.outputs) {
				if (out.is_variable) {
					types[out.name] = out.type;
				}
			}
		}
	}
	CHECK(types["a"] == "Label");
	CHECK(types["b"] == "Vector3");
	CHECK(types["c"] == "int");
	CHECK(types["d"] == "String");
	CHECK(types["e"] == "");
	CHECK(types["f"] == "Node");
	CHECK(types["g"] == "Array");
}

} // namespace TestGraphScriptClassMembers

#endif // MODULE_GDSCRIPT_ENABLED
