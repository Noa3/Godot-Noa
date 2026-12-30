/**************************************************************************/
/*  test_graph_script.h                                                   */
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

#include "../graph_script_reader.h"

#include "tests/test_macros.h"

namespace TestGraphScript {

static const GraphScriptNode *find_node(const GraphScriptFunction &p_func, const String &p_title) {
	for (const GraphScriptNode &n : p_func.nodes) {
		if (n.title == p_title) {
			return &n;
		}
	}
	return nullptr;
}

static const GraphScriptFunction *find_function(const GraphScriptResult &p_result, const String &p_name) {
	for (const GraphScriptFunction &f : p_result.functions) {
		if (f.name == p_name) {
			return &f;
		}
	}
	return nullptr;
}

static bool has_edge(const GraphScriptFunction &p_func, int p_from, int p_to, bool p_exec) {
	for (const GraphScriptEdge &e : p_func.edges) {
		if (e.from_node == p_from && e.to_node == p_to && e.exec == p_exec) {
			return true;
		}
	}
	return false;
}

static const char *SAMPLE =
		"extends Node2D\n"
		"\n"
		"@export var speed: float = 200.0\n"
		"signal hit\n"
		"\n"
		"func _ready() -> void:\n"
		"\tprint(\"hello\") # a comment\n"
		"\tvar x: int = 3\n"
		"\tif x > 2:\n"
		"\t\tspeed += 1.0\n"
		"\telse:\n"
		"\t\tpass\n"
		"\n"
		"func move(dir: Vector2) -> Vector2:\n"
		"\treturn dir * speed\n"
		"\n"
		"func weird():\n"
		"\tmatch 1:\n"
		"\t\t1:\n"
		"\t\t\tprint(\"one\")\n";

TEST_CASE("[GraphScript] reads functions and members of a script") {
	GraphScriptResult result;
	const Error err = GraphScriptReader::read(SAMPLE, "res://sample.gd", result);
	CHECK(err == OK);
	CHECK(result.errors.is_empty());
	CHECK(result.extends_class == "Node2D");
	CHECK(result.functions.size() == 3);
	CHECK(find_function(result, "_ready") != nullptr);
	CHECK(find_function(result, "move") != nullptr);
	CHECK(find_function(result, "weird") != nullptr);

	bool has_speed = false;
	bool has_hit = false;
	for (const GraphScriptMember &m : result.members) {
		has_speed = has_speed || (m.kind == "variable" && m.name == "speed");
		has_hit = has_hit || (m.kind == "signal" && m.name == "hit");
	}
	CHECK(has_speed);
	CHECK(has_hit);
}

TEST_CASE("[GraphScript] statements become connected execution nodes") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://sample.gd", result);
	const GraphScriptFunction *func = find_function(result, "_ready");
	REQUIRE(func != nullptr);

	const GraphScriptNode *entry = find_node(*func, "_ready");
	const GraphScriptNode *print_call = find_node(*func, "print()");
	const GraphScriptNode *var_x = find_node(*func, "var x");
	const GraphScriptNode *if_node = find_node(*func, "If");
	const GraphScriptNode *set_speed = find_node(*func, "Set speed +=");
	REQUIRE(entry != nullptr);
	REQUIRE(print_call != nullptr);
	REQUIRE(var_x != nullptr);
	REQUIRE(if_node != nullptr);
	REQUIRE(set_speed != nullptr);

	CHECK(entry->kind == GraphScriptNode::KIND_ENTRY);
	CHECK(has_edge(*func, entry->id, print_call->id, true));
	CHECK(has_edge(*func, print_call->id, var_x->id, true));
	CHECK(has_edge(*func, var_x->id, if_node->id, true));
	CHECK(has_edge(*func, if_node->id, set_speed->id, true));

	// `x > 2` reads the local variable `x` directly from its declaring node.
	const GraphScriptNode *compare = find_node(*func, ">");
	REQUIRE(compare != nullptr);
	CHECK(has_edge(*func, var_x->id, compare->id, false));
	CHECK(has_edge(*func, compare->id, if_node->id, false));

	// The literal keeps the exact text of the source.
	const GraphScriptNode *hello = find_node(*func, "\"hello\"");
	REQUIRE(hello != nullptr);
	const Vector<String> lines = String(SAMPLE).split("\n", true);
	CHECK(GraphScriptReader::get_range_text(lines, hello->range) == "\"hello\"");
	CHECK(hello->range.start_line == 7);
}

TEST_CASE("[GraphScript] parameters and values are connected as data") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://sample.gd", result);
	const GraphScriptFunction *func = find_function(result, "move");
	REQUIRE(func != nullptr);

	const GraphScriptNode *entry = find_node(*func, "move");
	const GraphScriptNode *ret = find_node(*func, "Return");
	const GraphScriptNode *times = find_node(*func, "*");
	REQUIRE(entry != nullptr);
	REQUIRE(ret != nullptr);
	REQUIRE(times != nullptr);
	REQUIRE(entry->outputs.size() == 2);
	CHECK(entry->outputs[1].name == "dir");
	CHECK(entry->outputs[1].type == "Vector2");
	CHECK(has_edge(*func, entry->id, times->id, false));
	CHECK(has_edge(*func, times->id, ret->id, false));
}

TEST_CASE("[GraphScript] code without a matching node is kept as a code block") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://sample.gd", result);
	const GraphScriptFunction *func = find_function(result, "weird");
	REQUIRE(func != nullptr);

	bool found = false;
	for (const GraphScriptNode &n : func->nodes) {
		if (n.is_code_block) {
			found = true;
			CHECK(n.detail.begins_with("match 1:"));
			CHECK(n.detail.contains("print(\"one\")"));
		}
	}
	CHECK(found);
}

TEST_CASE("[GraphScript] automatic layout runs left to right") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://sample.gd", result);
	const GraphScriptFunction *func = find_function(result, "_ready");
	REQUIRE(func != nullptr);

	const GraphScriptNode *entry = find_node(*func, "_ready");
	const GraphScriptNode *print_call = find_node(*func, "print()");
	const GraphScriptNode *var_x = find_node(*func, "var x");
	CHECK(entry->position.x < print_call->position.x);
	CHECK(print_call->position.x < var_x->position.x);
}

static const char *FOLD_SAMPLE = R"(extends Node

var speed := 3.0
var body: Node2D

func go(delta: float):
	print("hi", body.rotation)
	body.position = Vector2(1, 2)
	var local = speed * delta
	print(local.x, Vector2(speed, delta))
	if local > 1.0 and body.visible:
		pass
)";

TEST_CASE("[GraphScript] simple values fold into the node that uses them") {
	GraphScriptResult plain;
	GraphScriptReader::read(FOLD_SAMPLE, "res://fold.gd", plain);
	GraphScriptResult folded;
	GraphScriptReader::read(FOLD_SAMPLE, "res://fold.gd", folded, true);
	const GraphScriptFunction *p = find_function(plain, "go");
	const GraphScriptFunction *f = find_function(folded, "go");
	REQUIRE(p != nullptr);
	REQUIRE(f != nullptr);
	CHECK(f->nodes.size() < p->nodes.size());

	// print("hi", body.rotation): both arguments are text now, there is nothing to wire.
	const GraphScriptNode *print_call = find_node(*f, "print()");
	REQUIRE(print_call != nullptr);
	REQUIRE(print_call->inputs.size() == 3);
	CHECK(print_call->inputs[1].inline_text == "\"hi\"");
	CHECK(print_call->inputs[2].inline_text == "body.rotation");
	CHECK(print_call->inputs[2].range.is_valid());
	CHECK(find_node(*f, ".rotation") == nullptr);
	CHECK(find_node(*p, ".rotation") != nullptr);

	// A constructor of plain values is folded, `speed * delta` is not (delta is a parameter).
	CHECK(find_node(*f, "*") != nullptr);
	const GraphScriptNode *set_position = find_node(*f, "Set .position =");
	REQUIRE(set_position != nullptr);
	CHECK(set_position->inputs[set_position->inputs.size() - 1].inline_text == "Vector2(1, 2)");
	// Local variables stay wires: `local.x` is a property node fed by the variable.
	CHECK(find_node(*f, ".x") != nullptr);
}

TEST_CASE("[GraphScript] values sit below the flow row and never in it") {
	GraphScriptResult result;
	GraphScriptReader::read(FOLD_SAMPLE, "res://fold.gd", result);
	const GraphScriptFunction *func = find_function(result, "go");
	REQUIRE(func != nullptr);

	// All statements of the main flow share one row. No value node is in that row.
	float row_y = -1.0f;
	float row_bottom = 0.0f;
	for (const GraphScriptNode &n : func->nodes) {
		if (n.kind == GraphScriptNode::KIND_VALUE) {
			continue;
		}
		if (row_y < 0.0f) {
			row_y = n.position.y;
		}
		if (n.position.y == row_y) {
			row_bottom = MAX(row_bottom, n.position.y + 44.0f);
		}
	}
	int values = 0;
	for (const GraphScriptNode &n : func->nodes) {
		if (n.kind == GraphScriptNode::KIND_VALUE) {
			values++;
			CHECK(n.position.y >= row_bottom);
		}
	}
	CHECK(values > 0);

	// A value is left of the statement it feeds.
	for (const GraphScriptEdge &e : func->edges) {
		const GraphScriptNode &from = func->nodes[func->find_node(e.from_node)];
		const GraphScriptNode &to = func->nodes[func->find_node(e.to_node)];
		if (!e.exec && from.kind == GraphScriptNode::KIND_VALUE) {
			CHECK(from.position.x < to.position.x);
		}
	}
}

TEST_CASE("[GraphScript] parse errors are reported and the rest is still read") {
	GraphScriptResult result;
	const Error err = GraphScriptReader::read("func ok():\n\tpass\n\nfunc broken(:\n\tpass\n", "res://broken.gd", result);
	CHECK(err != OK);
	CHECK(!result.errors.is_empty());
}

} // namespace TestGraphScript

#endif // MODULE_GDSCRIPT_ENABLED
