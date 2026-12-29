/**************************************************************************/
/*  test_graph_script_edit.h                                              */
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

#include "../graph_script_edit.h"
#include "../graph_script_reader.h"

#include "tests/test_macros.h"

namespace TestGraphScriptEdit {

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

static const char *SAMPLE =
		"extends Node\n"
		"\n"
		"# Keep this comment.\n"
		"func run(a: int, b: int) -> int:\n"
		"\tprint(\"hello\") # trailing comment\n"
		"\tvar x: int = a + 1\n"
		"\tif x > 2:\n"
		"\t\tx += b\n"
		"\n"
		"\t# before return\n"
		"\treturn x * 2\n"
		"\n"
		"func other():\n"
		"\tpass\n";

// Lines of the text, for comparing what changed.
static Vector<String> lines_of(const String &p_text) {
	return p_text.split("\n", true);
}

TEST_CASE("[GraphScriptEdit] block ranges end at the last character") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "run");
	REQUIRE(func != nullptr);
	const GraphScriptNode *if_node = find_node(*func, "If");
	REQUIRE(if_node != nullptr);
	CHECK(if_node->range.start_line == 7);
	CHECK(if_node->range.end_line == 8);
	CHECK(if_node->range.end_column == String("\t\tx += b").length() + 1);

	const GraphScriptFunction *other = find_function(result, "other");
	REQUIRE(other != nullptr);
	CHECK(other->range.end_line == 14);
	CHECK(other->range.end_column == String("\tpass").length() + 1);
}

TEST_CASE("[GraphScriptEdit] replacing a literal changes only that text") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "run");
	const GraphScriptNode *two = find_node(*func, "2");
	REQUIRE(two != nullptr);

	GraphScriptChange change;
	String error;
	REQUIRE(GraphScriptEdit::plan_replace(SAMPLE, two->range, "10", change, error));
	String new_source;
	REQUIRE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error));

	const Vector<String> before = lines_of(SAMPLE);
	const Vector<String> after = lines_of(new_source);
	REQUIRE(before.size() == after.size());
	for (int i = 0; i < before.size(); i++) {
		if (i == 6) {
			CHECK(after[i] == "\tif x > 10:");
		} else {
			CHECK(after[i] == before[i]);
		}
	}
}

TEST_CASE("[GraphScriptEdit] an edit that breaks the script is rejected") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "run");
	const GraphScriptNode *two = find_node(*func, "2");
	GraphScriptChange change;
	String error;
	REQUIRE(GraphScriptEdit::plan_replace(SAMPLE, two->range, "(", change, error));
	String new_source;
	CHECK_FALSE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error));
	CHECK(!error.is_empty());
	CHECK(new_source.is_empty());
}

TEST_CASE("[GraphScriptEdit] a script that already has errors is not edited") {
	const String broken = "func a():\n\tprint(\n";
	GraphScriptChange change;
	change.text = "x";
	String new_source;
	String error;
	CHECK_FALSE(GraphScriptEdit::check_change(broken, change, new_source, error));
	CHECK(error.contains("errors"));
}

TEST_CASE("[GraphScriptEdit] deleting a statement removes its lines and keeps other comments") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "run");
	const GraphScriptNode *print_call = find_node(*func, "print()");
	REQUIRE(print_call != nullptr);

	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::delete_statement(SAMPLE, *print_call, change, new_source, error));
	CHECK(new_source.contains("# Keep this comment."));
	CHECK(new_source.contains("# before return"));
	CHECK_FALSE(new_source.contains("print(\"hello\")"));
	CHECK_FALSE(new_source.contains("trailing comment"));
	CHECK(lines_of(new_source).size() == lines_of(SAMPLE).size() - 1);
}

TEST_CASE("[GraphScriptEdit] deleting the only statement of a block leaves pass") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "run");
	const GraphScriptNode *set_x = find_node(*func, "Set x +=");
	REQUIRE(set_x != nullptr);

	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::delete_statement(SAMPLE, *set_x, change, new_source, error));
	CHECK(new_source.contains("\tif x > 2:\n\t\tpass\n"));

	// The last function of the file has no line break at its end.
	const GraphScriptFunction *other = find_function(result, "other");
	const GraphScriptNode *pass_node = find_node(*other, "Pass");
	REQUIRE(pass_node != nullptr);
	REQUIRE(GraphScriptEdit::delete_statement(SAMPLE, *pass_node, change, new_source, error));
	CHECK(new_source.contains("func other():\n\tpass"));
}

TEST_CASE("[GraphScriptEdit] new statements use the indentation around them") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "run");
	const GraphScriptNode *var_x = find_node(*func, "var x");
	REQUIRE(var_x != nullptr);

	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::plan_insert_after(SAMPLE, *var_x, "print(x)", change, error));
	REQUIRE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error));
	CHECK(new_source.contains("\tvar x: int = a + 1\n\tprint(x)\n\tif x > 2:"));

	// A statement with a block inside uses one level of the script's indentation per tab.
	REQUIRE(GraphScriptEdit::plan_insert_before(SAMPLE, *var_x, "for i in range(2):\n\tprint(i)", change, error));
	REQUIRE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error));
	CHECK(new_source.contains("\tfor i in range(2):\n\t\tprint(i)\n\tvar x: int"));

	// Added after the very last statement of a file without a final line break.
	const GraphScriptFunction *other = find_function(result, "other");
	const GraphScriptNode *pass_node = find_node(*other, "Pass");
	REQUIRE(GraphScriptEdit::plan_insert_after(SAMPLE, *pass_node, "print(1)", change, error));
	REQUIRE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error));
	CHECK(new_source.ends_with("func other():\n\tpass\n\tprint(1)\n"));
}

TEST_CASE("[GraphScriptEdit] scripts indented with spaces get spaces") {
	const String source = "func a():\n    var x = 1\n    pass\n";
	GraphScriptResult result;
	GraphScriptReader::read(source, "res://s.gd", result);
	const GraphScriptNode *var_x = find_node(result.functions[0], "var x");
	REQUIRE(var_x != nullptr);
	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::plan_insert_after(source, *var_x, "if x:\n\tprint(x)", change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error));
	CHECK(new_source == "func a():\n    var x = 1\n    if x:\n        print(x)\n    pass\n");
}

TEST_CASE("[GraphScriptEdit] connecting uses a variable name or a wrapped expression") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "run");
	REQUIRE(func != nullptr);
	const GraphScriptNode *entry = find_node(*func, "run");
	const GraphScriptNode *plus = find_node(*func, "+");
	REQUIRE(entry != nullptr);
	REQUIRE(plus != nullptr);
	// Entry outputs: Start, a, b. The `+` node inputs: a (reads `a`), b (the literal 1).
	REQUIRE(entry->outputs.size() == 3);
	REQUIRE(entry->outputs[2].name == "b");

	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::plan_connect(SAMPLE, *func, entry->id, 2, plus->id, 1, change, error));
	REQUIRE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error));
	CHECK(new_source.contains("\tvar x: int = a + b\n"));

	// A computed value is wrapped so that operator precedence cannot change.
	const GraphScriptNode *times = find_node(*func, "*");
	REQUIRE(times != nullptr);
	const GraphScriptNode *x_var = find_node(*func, "var x");
	REQUIRE(x_var != nullptr);
	// Feed `a + 1` into the second input of `*`.
	REQUIRE(GraphScriptEdit::plan_connect(SAMPLE, *func, plus->id, 0, times->id, 1, change, error));
	REQUIRE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error));
	CHECK(new_source.contains("\treturn x * (a + 1)\n"));

	// Execution wires are not edited yet.
	CHECK_FALSE(GraphScriptEdit::plan_connect(SAMPLE, *func, entry->id, 0, x_var->id, 0, change, error));
}

TEST_CASE("[GraphScriptEdit] wrap_if_needed leaves simple expressions alone") {
	CHECK(GraphScriptEdit::wrap_if_needed("speed") == "speed");
	CHECK(GraphScriptEdit::wrap_if_needed("self.speed") == "self.speed");
	CHECK(GraphScriptEdit::wrap_if_needed("-3.5") == "-3.5");
	CHECK(GraphScriptEdit::wrap_if_needed("\"text\"") == "\"text\"");
	CHECK(GraphScriptEdit::wrap_if_needed("get_node(\"A\")") == "get_node(\"A\")");
	CHECK(GraphScriptEdit::wrap_if_needed("a + b") == "(a + b)");
	CHECK(GraphScriptEdit::wrap_if_needed("f(a) + g(b)") == "(f(a) + g(b))");
}

TEST_CASE("[GraphScriptEdit] an unknown name is caught by the type analysis") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "run");
	const GraphScriptNode *var_x = find_node(*func, "var x");
	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::plan_insert_after(SAMPLE, *var_x, "print(name_that_does_not_exist)", change, error));
	CHECK_FALSE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error));
}

static const char *MOVE_SAMPLE =
		"extends Node\n"
		"\n"
		"func go(a: int):\n"
		"\tprint(\"one\")\n"
		"\tprint(\"two\")\n"
		"\tif a > 1:\n"
		"\t\tprint(\"yes\")\n"
		"\t\tprint(\"yes2\")\n"
		"\tprint(\"three\")\n"
		"\n"
		"func other():\n"
		"\tif randf() > 0.5:\n"
		"\t\tprint(\"only\")\n"
		"\tprint(\"last\")\n";

static int statement_at(const GraphScriptFunction &p_func, int p_line) {
	for (const GraphScriptNode &n : p_func.nodes) {
		if (n.kind != GraphScriptNode::KIND_VALUE && n.range.start_line == p_line && !(n.kind == GraphScriptNode::KIND_ENTRY)) {
			return n.id;
		}
	}
	return -1;
}

static int exec_port(const GraphScriptFunction &p_func, int p_node, const String &p_name) {
	const GraphScriptNode &n = p_func.nodes[p_func.find_node(p_node)];
	for (int i = 0; i < n.outputs.size(); i++) {
		if (n.outputs[i].exec && n.outputs[i].name == p_name) {
			return i;
		}
	}
	return -1;
}

static bool do_move(const GraphScriptFunction &p_func, int p_line, int p_anchor_line, const String &p_port, String &r_result, String &r_error) {
	const int moved = statement_at(p_func, p_line);
	int anchor = statement_at(p_func, p_anchor_line);
	if (p_anchor_line == 0) {
		for (const GraphScriptNode &n : p_func.nodes) {
			if (n.kind == GraphScriptNode::KIND_ENTRY) {
				anchor = n.id;
			}
		}
	}
	REQUIRE(moved >= 0);
	REQUIRE(anchor >= 0);
	const int port = exec_port(p_func, anchor, p_port);
	REQUIRE(port >= 0);
	GraphScriptChange change;
	return GraphScriptEdit::move_statement(MOVE_SAMPLE, p_func, moved, anchor, port, change, r_result, r_error);
}

TEST_CASE("[GraphScriptEdit] a statement moves behind another one") {
	GraphScriptResult result;
	GraphScriptReader::read(MOVE_SAMPLE, "res://m.gd", result);
	const GraphScriptFunction *func = find_function(result, "go");
	REQUIRE(func != nullptr);

	String moved;
	String error;
	// print("three") goes behind print("one").
	REQUIRE(do_move(*func, 9, 4, "Next", moved, error));
	const Vector<String> lines = lines_of(moved);
	CHECK(lines[3] == "\tprint(\"one\")");
	CHECK(lines[4] == "\tprint(\"three\")");
	CHECK(lines[5] == "\tprint(\"two\")");
	CHECK(lines.size() == lines_of(MOVE_SAMPLE).size());
}

TEST_CASE("[GraphScriptEdit] moving out of a block and into a block changes the indentation") {
	GraphScriptResult result;
	GraphScriptReader::read(MOVE_SAMPLE, "res://m.gd", result);
	const GraphScriptFunction *func = find_function(result, "go");
	REQUIRE(func != nullptr);

	String moved;
	String error;
	// print("yes") leaves the if block and lands behind print("one").
	REQUIRE(do_move(*func, 7, 4, "Next", moved, error));
	Vector<String> lines = lines_of(moved);
	CHECK(lines[4] == "\tprint(\"yes\")");

	// print("one") goes into the True block, in front of print("yes").
	REQUIRE(do_move(*func, 4, 6, "True", moved, error));
	lines = lines_of(moved);
	bool found = false;
	for (int i = 0; i + 1 < lines.size(); i++) {
		if (lines[i] == "\t\tprint(\"one\")" && lines[i + 1] == "\t\tprint(\"yes\")") {
			found = true;
		}
	}
	CHECK(found);

	// print("three") becomes the first statement of the function.
	REQUIRE(do_move(*func, 9, 0, "Start", moved, error));
	lines = lines_of(moved);
	CHECK(lines[3] == "\tprint(\"three\")");
	CHECK(lines[4] == "\tprint(\"one\")");
}

TEST_CASE("[GraphScriptEdit] moves that make no sense are refused") {
	GraphScriptResult result;
	GraphScriptReader::read(MOVE_SAMPLE, "res://m.gd", result);
	const GraphScriptFunction *func = find_function(result, "go");
	REQUIRE(func != nullptr);

	String moved;
	String error;
	// The if block into itself.
	CHECK_FALSE(do_move(*func, 6, 7, "Next", moved, error));
	CHECK(!error.is_empty());
	// Where it already is.
	CHECK_FALSE(do_move(*func, 5, 4, "Next", moved, error));
	CHECK_FALSE(do_move(*func, 4, 0, "Start", moved, error));
}

TEST_CASE("[GraphScriptEdit] the only statement of a block leaves a pass behind") {
	GraphScriptResult result;
	GraphScriptReader::read(MOVE_SAMPLE, "res://m.gd", result);
	const GraphScriptFunction *func = find_function(result, "other");
	REQUIRE(func != nullptr);

	String moved;
	String error;
	// print("only") goes behind print("last").
	REQUIRE(do_move(*func, 13, 14, "Next", moved, error));
	const Vector<String> lines = lines_of(moved);
	CHECK(lines[11] == "\tif randf() > 0.5:");
	CHECK(lines[12] == "\t\tpass");
	CHECK(lines[13] == "\tprint(\"last\")");
	CHECK(lines[14] == "\tprint(\"only\")");
}

TEST_CASE("[GraphScriptEdit] a value is taken away or moved to another input") {
	GraphScriptResult result;
	GraphScriptReader::read(MOVE_SAMPLE, "res://m.gd", result);
	const GraphScriptFunction *func = find_function(result, "go");
	REQUIRE(func != nullptr);

	// The condition of the if gets a default.
	const int if_id = statement_at(*func, 6);
	REQUIRE(if_id >= 0);
	GraphScriptChange change;
	String error;
	String new_source;
	REQUIRE(GraphScriptEdit::plan_disconnect(MOVE_SAMPLE, *func, if_id, 1, change, error));
	REQUIRE(GraphScriptEdit::check_change(MOVE_SAMPLE, change, new_source, error));
	CHECK(lines_of(new_source)[5] == "\tif false:");

	// Flow wires are not values.
	CHECK_FALSE(GraphScriptEdit::plan_disconnect(MOVE_SAMPLE, *func, if_id, 0, change, error));

	// The parameter `a` moves from the condition of the if to the argument of print("one").
	int entry_id = -1;
	for (const GraphScriptNode &n : func->nodes) {
		if (n.kind == GraphScriptNode::KIND_ENTRY) {
			entry_id = n.id;
		}
	}
	const String source = "extends Node\n\nfunc go(a: bool):\n\tprint(\"one\")\n\tif a:\n\t\tpass\n";
	GraphScriptResult result2;
	GraphScriptReader::read(source, "res://m2.gd", result2);
	const GraphScriptFunction *func2 = find_function(result2, "go");
	REQUIRE(func2 != nullptr);
	entry_id = -1;
	for (const GraphScriptNode &n : func2->nodes) {
		if (n.kind == GraphScriptNode::KIND_ENTRY) {
			entry_id = n.id;
		}
	}
	const int print_id = statement_at(*func2, 4);
	const int if2_id = statement_at(*func2, 5);
	REQUIRE(entry_id >= 0);
	REQUIRE(print_id >= 0);
	REQUIRE(if2_id >= 0);
	REQUIRE(GraphScriptEdit::plan_reconnect(source, *func2, entry_id, 1, if2_id, 1, print_id, 1, change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error));
	CHECK(lines_of(new_source)[3] == "\tprint(a)");
	CHECK(lines_of(new_source)[4] == "\tif false:");
}

TEST_CASE("[GraphScriptEdit] an @native annotation above a function is kept by an edit") {
	const String source =
			"extends Node\n"
			"\n"
			"@native\n"
			"func area(w: float, h: float) -> float:\n"
			"\tvar scale: float = 2.0\n"
			"\treturn w * h * scale\n";
	GraphScriptResult result;
	GraphScriptReader::read(source, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "area");
	REQUIRE(func != nullptr);
	const GraphScriptNode *two = find_node(*func, "2.0");
	REQUIRE(two != nullptr);

	GraphScriptChange change;
	String error;
	REQUIRE(GraphScriptEdit::plan_replace(source, two->range, "3.0", change, error));
	String new_source;
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error));

	const Vector<String> before = lines_of(source);
	const Vector<String> after = lines_of(new_source);
	REQUIRE(before.size() == after.size());
	CHECK(after[2] == "@native");
	CHECK(after[4] == "\tvar scale: float = 3.0");
}

TEST_CASE("[GraphScriptEdit] a value taken from a typed parameter gets a default of that type") {
	const String source = "extends Node\n\nfunc take(a: int, b: String, c: Vector3, d: Node, e: bool, f):\n\tpass\n\nfunc go():\n\ttake(1 + 2, \"x\" + \"y\", Vector3(1, 2, 3) * 2, get_parent(), 1 == 1, 5 + 5)\n";
	GraphScriptResult result;
	GraphScriptReader::read(source, "res://typed.gd", result);
	const GraphScriptFunction *func = find_function(result, "go");
	REQUIRE(func != nullptr);
	const int call_id = statement_at(*func, 7);
	REQUIRE(call_id >= 0);

	// Statement inputs: 0 is the flow, then arg0..arg5.
	const char *expected[] = { "0", "\"\"", "Vector3.ZERO", "null", "false", "null" };
	for (int i = 0; i < 6; i++) {
		GraphScriptChange change;
		String error;
		String new_source;
		REQUIRE(GraphScriptEdit::plan_disconnect(source, *func, call_id, i + 1, change, error));
		REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error));
		const String line = lines_of(new_source)[6];
		INFO(line);
		const String needle = (i == 0 ? String("take(") : String(", ")) + expected[i];
		CHECK(line.contains(needle));
	}
}

TEST_CASE("[GraphScriptEdit] a statement that uses a value is inserted where the value is made") {
	const String source = "extends Node\n\nfunc go(speed: float):\n\tvar pos = Vector3(1, 2, 3)\n\tprint(\"a\")\n\tprint(\"b\")\n";
	GraphScriptResult result;
	GraphScriptReader::read(source, "res://use.gd", result);
	const GraphScriptFunction *func = find_function(result, "go");
	REQUIRE(func != nullptr);

	// The variable `pos`: its output is the variable name; the new statement follows it.
	const int var_id = statement_at(*func, 4);
	REQUIRE(var_id >= 0);
	String text;
	String error;
	REQUIRE(GraphScriptEdit::get_value_text(source, *func, var_id, 1, text, error));
	CHECK(text == "pos");
	GraphScriptChange change;
	String new_source;
	REQUIRE(GraphScriptEdit::plan_insert_for_value(source, *func, var_id, "print(" + text + ")", change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error));
	const Vector<String> lines = lines_of(new_source);
	CHECK(lines[3] == "\tvar pos = Vector3(1, 2, 3)");
	CHECK(lines[4] == "\tprint(pos)");
	CHECK(lines[5] == "\tprint(\"a\")");

	// A parameter: the new statement goes to the start of the function.
	int entry_id = -1;
	for (const GraphScriptNode &n : func->nodes) {
		if (n.kind == GraphScriptNode::KIND_ENTRY) {
			entry_id = n.id;
		}
	}
	REQUIRE(entry_id >= 0);
	REQUIRE(GraphScriptEdit::get_value_text(source, *func, entry_id, 1, text, error));
	CHECK(text == "speed");
	REQUIRE(GraphScriptEdit::plan_insert_for_value(source, *func, entry_id, "print(speed)", change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error));
	CHECK(lines_of(new_source)[3] == "\tprint(speed)");
}

TEST_CASE("[GraphScriptEdit] a new function is added at the end") {
	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::plan_add_function(SAMPLE, "fresh", "delta: float", "float", change, error));
	REQUIRE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error, GraphScriptEdit::ADDITION_FUNCTION, "fresh"));
	CHECK(new_source.begins_with(SAMPLE));
	const Vector<String> lines = lines_of(new_source);
	const int count = lines.size();
	CHECK(lines[count - 4] == "");
	CHECK(lines[count - 3] == "func fresh(delta: float) -> float:");
	CHECK(lines[count - 2] == "\treturn 0.0");

	GraphScriptResult result;
	GraphScriptReader::read(new_source, "res://s.gd", result);
	CHECK(result.errors.is_empty());
	CHECK(find_function(result, "fresh") != nullptr);
	CHECK(find_function(result, "run") != nullptr);

	// Without a return type the body is `pass`, and without parameters the brackets stay.
	REQUIRE(GraphScriptEdit::plan_add_function(SAMPLE, "idle", "", "", change, error));
	REQUIRE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error, GraphScriptEdit::ADDITION_FUNCTION, "idle"));
	CHECK(new_source.contains("func idle():\n\tpass\n"));

	// The same edit is refused when nobody announced a new function.
	REQUIRE(GraphScriptEdit::plan_add_function(SAMPLE, "idle", "", "", change, error));
	CHECK_FALSE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error));
}

TEST_CASE("[GraphScriptEdit] a new function needs a free valid name and valid parameters") {
	GraphScriptChange change;
	String new_source;
	String error;
	CHECK_FALSE(GraphScriptEdit::plan_add_function(SAMPLE, "run", "", "", change, error));
	CHECK_FALSE(GraphScriptEdit::plan_add_function(SAMPLE, "1abc", "", "", change, error));
	CHECK_FALSE(GraphScriptEdit::plan_add_function(SAMPLE, "has space", "", "", change, error));
	CHECK_FALSE(GraphScriptEdit::plan_add_function(SAMPLE, "", "", "", change, error));

	// Broken parameters are caught by the check, line breaks are refused when planning.
	REQUIRE(GraphScriptEdit::plan_add_function(SAMPLE, "broken", "a b", "", change, error));
	CHECK_FALSE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error, GraphScriptEdit::ADDITION_FUNCTION, "broken"));
	CHECK_FALSE(GraphScriptEdit::plan_add_function(SAMPLE, "twice", "): pass\nfunc more(", "", change, error));
	CHECK_FALSE(GraphScriptEdit::plan_add_variable(SAMPLE, "twice", "", "1\nvar more = 2", false, change, error));
}

TEST_CASE("[GraphScriptEdit] a new function in a script without functions or a trailing newline") {
	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::plan_add_function("extends Node", "go", "", "", change, error));
	REQUIRE(GraphScriptEdit::check_change("extends Node", change, new_source, error, GraphScriptEdit::ADDITION_FUNCTION, "go"));
	CHECK(new_source == "extends Node\n\n\nfunc go():\n\tpass\n");

	REQUIRE(GraphScriptEdit::plan_add_function("", "go", "", "", change, error));
	REQUIRE(GraphScriptEdit::check_change("", change, new_source, error, GraphScriptEdit::ADDITION_FUNCTION, "go"));
	CHECK(new_source == "func go():\n\tpass\n");
}

TEST_CASE("[GraphScriptEdit] a new variable goes after the last variable") {
	const String source =
			"extends Node\n"
			"\n"
			"signal done\n"
			"const LIMIT = 3\n"
			"var a = 1\n"
			"var b: int = 2\n"
			"\n"
			"\n"
			"func run():\n"
			"\tvar c = 1\n"
			"\tprint(c)\n"
			"\n"
			"class Inner:\n"
			"\tvar z = 1\n";
	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::plan_add_variable(source, "speed", "float", "1.5", true, change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "speed"));
	const Vector<String> lines = lines_of(new_source);
	CHECK(lines[5] == "var b: int = 2");
	CHECK(lines[6] == "@export var speed: float = 1.5");
	CHECK(lines[7] == "");
	CHECK(lines.size() == lines_of(source).size() + 1);

	GraphScriptResult result;
	GraphScriptReader::read(new_source, "res://s.gd", result);
	CHECK(result.errors.is_empty());
	bool found = false;
	for (const GraphScriptMember &m : result.members) {
		found = found || m.name == "speed";
	}
	CHECK(found);

	// Without a type and value, and a name that exists already.
	REQUIRE(GraphScriptEdit::plan_add_variable(source, "plain", "", "", false, change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "plain"));
	CHECK(lines_of(new_source)[6] == "var plain");
	CHECK_FALSE(GraphScriptEdit::plan_add_variable(source, "a", "", "", false, change, error));
	CHECK_FALSE(GraphScriptEdit::plan_add_variable(source, "run", "", "", false, change, error));
	CHECK_FALSE(GraphScriptEdit::plan_add_variable(source, "LIMIT", "", "", false, change, error));

	// A value that does not fit the type is refused by the type check.
	REQUIRE(GraphScriptEdit::plan_add_variable(source, "wrong", "int", "\"text\"", false, change, error));
	CHECK_FALSE(GraphScriptEdit::check_change(source, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "wrong"));
}

TEST_CASE("[GraphScriptEdit] a new variable in scripts without members") {
	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::plan_add_variable(SAMPLE, "speed", "float", "", false, change, error));
	REQUIRE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "speed"));
	Vector<String> lines = lines_of(new_source);
	CHECK(lines[0] == "extends Node");
	CHECK(lines[1] == "");
	CHECK(lines[2] == "var speed: float");
	CHECK(lines[3] == "");
	CHECK(lines[4] == "# Keep this comment.");

	REQUIRE(GraphScriptEdit::plan_add_variable("extends Node", "speed", "", "1", false, change, error));
	REQUIRE(GraphScriptEdit::check_change("extends Node", change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "speed"));
	CHECK(new_source == "extends Node\n\nvar speed = 1\n");

	REQUIRE(GraphScriptEdit::plan_add_variable("func go():\n\tpass\n", "speed", "", "1", false, change, error));
	REQUIRE(GraphScriptEdit::check_change("func go():\n\tpass\n", change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "speed"));
	CHECK(new_source == "var speed = 1\n\nfunc go():\n\tpass\n");

	REQUIRE(GraphScriptEdit::plan_add_variable("", "speed", "", "", false, change, error));
	REQUIRE(GraphScriptEdit::check_change("", change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "speed"));
	CHECK(new_source == "var speed\n");
}

TEST_CASE("[GraphScriptEdit] a new signal goes after the last signal") {
	const String source =
			"extends Node\n"
			"\n"
			"signal first\n"
			"signal second(amount: int)\n"
			"var a = 1\n"
			"\n"
			"func run():\n"
			"\tpass\n";
	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::plan_add_signal(source, "third", "name: String, count: int", change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "third"));
	const Vector<String> lines = lines_of(new_source);
	CHECK(lines[3] == "signal second(amount: int)");
	CHECK(lines[4] == "signal third(name: String, count: int)");
	CHECK(lines[5] == "var a = 1");

	// Without signals it goes right below `extends`, above the variables.
	const String no_signals = "extends Node\n\nvar a = 1\n";
	REQUIRE(GraphScriptEdit::plan_add_signal(no_signals, "died", "", change, error));
	REQUIRE(GraphScriptEdit::check_change(no_signals, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "died"));
	CHECK(new_source == "extends Node\n\nsignal died\n\nvar a = 1\n");

	CHECK_FALSE(GraphScriptEdit::plan_add_signal(source, "first", "", change, error));
	REQUIRE(GraphScriptEdit::plan_add_signal(source, "bad", "a b", change, error));
	CHECK_FALSE(GraphScriptEdit::check_change(source, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "bad"));
}

TEST_CASE("[GraphScriptEdit] a new constant needs a value and goes after the constants") {
	const String source =
			"extends Node\n"
			"\n"
			"signal done\n"
			"const LIMIT = 3\n"
			"var a = 1\n";
	GraphScriptChange change;
	String new_source;
	String error;
	REQUIRE(GraphScriptEdit::plan_add_constant(source, "MAX_SPEED", "float", "12.5", change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "MAX_SPEED"));
	const Vector<String> lines = lines_of(new_source);
	CHECK(lines[3] == "const LIMIT = 3");
	CHECK(lines[4] == "const MAX_SPEED: float = 12.5");
	CHECK(lines[5] == "var a = 1");

	// Without constants it follows the signals.
	const String no_constants = "extends Node\n\nsignal done\nvar a = 1\n";
	REQUIRE(GraphScriptEdit::plan_add_constant(no_constants, "LIMIT", "", "3", change, error));
	REQUIRE(GraphScriptEdit::check_change(no_constants, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "LIMIT"));
	CHECK(new_source == "extends Node\n\nsignal done\nconst LIMIT = 3\nvar a = 1\n");

	CHECK_FALSE(GraphScriptEdit::plan_add_constant(source, "EMPTY", "", "", change, error));
	CHECK_FALSE(GraphScriptEdit::plan_add_constant(source, "LIMIT", "", "1", change, error));
	REQUIRE(GraphScriptEdit::plan_add_constant(source, "WRONG", "int", "\"text\"", change, error));
	CHECK_FALSE(GraphScriptEdit::check_change(source, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, "WRONG"));
}

TEST_CASE("[GraphScriptEdit] a new parameter with a default value breaks no call") {
	GraphScriptResult result;
	GraphScriptReader::read(SAMPLE, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "run");
	REQUIRE(func != nullptr);
	GraphScriptChange change;
	String new_source;
	String error;
	int broken = -1;
	Vector<int> call_lines;
	REQUIRE(GraphScriptEdit::plan_add_parameter(SAMPLE, *func, "c", "int", "5", change, broken, call_lines, error));
	CHECK(broken == 0);
	REQUIRE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error, GraphScriptEdit::ADDITION_NONE, String(), broken));
	CHECK(lines_of(new_source)[3] == "func run(a: int, b: int, c: int = 5) -> int:");

	// A function without parameters, and a name that exists.
	const GraphScriptFunction *other = find_function(result, "other");
	REQUIRE(other != nullptr);
	REQUIRE(GraphScriptEdit::plan_add_parameter(SAMPLE, *other, "speed", "", "1.5", change, broken, call_lines, error));
	REQUIRE(GraphScriptEdit::check_change(SAMPLE, change, new_source, error, GraphScriptEdit::ADDITION_NONE, String(), broken));
	CHECK(lines_of(new_source)[12] == "func other(speed = 1.5):");
	CHECK_FALSE(GraphScriptEdit::plan_add_parameter(SAMPLE, *func, "a", "int", "", change, broken, call_lines, error));
	CHECK_FALSE(GraphScriptEdit::plan_add_parameter(SAMPLE, *func, "1x", "", "", change, broken, call_lines, error));
}

TEST_CASE("[GraphScriptEdit] a new parameter without a default value reports the calls that no longer match") {
	const String source =
			"extends Node\n"
			"\n"
			"func helper(a):\n"
			"\treturn a\n"
			"\n"
			"func run():\n"
			"\thelper(1)\n"
			"\tvar x = helper(2) + helper(3)\n"
			"\tprint(\"helper(9)\") # helper(4)\n"
			"\tget_parent().helper(5)\n"
			"\tself.helper(6)\n"
			"\tprint(x)\n";
	GraphScriptResult result;
	GraphScriptReader::read(source, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "helper");
	REQUIRE(func != nullptr);
	GraphScriptChange change;
	String new_source;
	String error;
	int broken = -1;
	Vector<int> call_lines;
	REQUIRE(GraphScriptEdit::plan_add_parameter(source, *func, "b", "int", "", change, broken, call_lines, error));
	CHECK(broken == 4);
	REQUIRE(call_lines.size() == 4);
	CHECK(call_lines[0] == 7);
	CHECK(call_lines[1] == 8);
	CHECK(call_lines[2] == 8);
	CHECK(call_lines[3] == 11);

	// The type check accepts exactly these errors, and nothing is rewritten.
	CHECK_FALSE(GraphScriptEdit::check_change(source, change, new_source, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error, GraphScriptEdit::ADDITION_NONE, String(), broken));
	const Vector<String> lines = lines_of(new_source);
	CHECK(lines[2] == "func helper(a, b: int):");
	CHECK(lines[6] == "\thelper(1)");
}

TEST_CASE("[GraphScriptEdit] a new parameter in unusual parameter lists") {
	GraphScriptChange change;
	String new_source;
	String error;
	int broken = 0;
	Vector<int> call_lines;

	// Trailing comma over several lines, and optional parameters before a mandatory one.
	const String multi =
			"func f(\n"
			"\t\ta: int,\n"
			"\t\tb: int = 2,\n"
			"):\n"
			"\tpass\n";
	GraphScriptResult result;
	GraphScriptReader::read(multi, "res://s.gd", result);
	REQUIRE(find_function(result, "f") != nullptr);
	REQUIRE(GraphScriptEdit::plan_add_parameter(multi, *find_function(result, "f"), "c", "", "3", change, broken, call_lines, error));
	REQUIRE(GraphScriptEdit::check_change(multi, change, new_source, error));
	CHECK(new_source.contains("b: int = 2, c = 3"));

	REQUIRE(GraphScriptEdit::plan_add_parameter(multi, *find_function(result, "f"), "d", "", "", change, broken, call_lines, error));
	CHECK_FALSE(GraphScriptEdit::check_change(multi, change, new_source, error, GraphScriptEdit::ADDITION_NONE, String(), broken));

	// Static functions and a default value that contains a bracket and a comma.
	const String statistics =
			"static func make(a):\n"
			"\treturn a\n";
	GraphScriptReader::read(statistics, "res://s.gd", result);
	REQUIRE(find_function(result, "make") != nullptr);
	REQUIRE(GraphScriptEdit::plan_add_parameter(statistics, *find_function(result, "make"), "v", "Vector2", "Vector2(1, 2)", change, broken, call_lines, error));
	REQUIRE(GraphScriptEdit::check_change(statistics, change, new_source, error));
	CHECK(new_source.begins_with("static func make(a, v: Vector2 = Vector2(1, 2)):"));
}

static const char *BRANCHES =
		"extends Node\n"
		"\n"
		"func run(a: int):\n"
		"\tif a > 1:\n"
		"\t\tprint(\"big\")\n"
		"\telse:\n"
		"\t\tprint(\"small\")\n"
		"\tif a > 5:\n"
		"\t\tprint(\"huge\")\n"
		"\tfor i in range(3):\n"
		"\t\tprint(i)\n"
		"\tif a == 0:\n"
		"\t\tpass\n"
		"\telif a == 1:\n"
		"\t\tprint(\"one\")\n"
		"\twhile a > 0:\n"
		"\t\ta -= 1\n";

// The node with this title whose source starts on this 1-based line, and the port with this name.
static bool find_branch(const GraphScriptFunction &p_func, const String &p_title, int p_line, const String &p_port, int &r_node, int &r_port) {
	for (const GraphScriptNode &n : p_func.nodes) {
		if (n.title.begins_with(p_title) && n.range.start_line == p_line) {
			for (int i = 0; i < n.outputs.size(); i++) {
				if (n.outputs[i].exec && n.outputs[i].name == p_port) {
					r_node = n.id;
					r_port = i;
					return true;
				}
			}
		}
	}
	return false;
}

TEST_CASE("[GraphScriptEdit] statements go to the start of a branch") {
	GraphScriptResult result;
	GraphScriptReader::read(BRANCHES, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "run");
	REQUIRE(func != nullptr);
	GraphScriptChange change;
	String new_source;
	String error;
	int node = -1;
	int port = -1;

	// True and False of an if that has an else, and the body of a loop.
	REQUIRE(find_branch(*func, "If", 4, "True", node, port));
	REQUIRE(GraphScriptEdit::plan_insert_at_output(BRANCHES, *func, node, port, "print(\"x\")", change, error));
	REQUIRE(GraphScriptEdit::check_change(BRANCHES, change, new_source, error));
	Vector<String> lines = lines_of(new_source);
	CHECK(lines[4] == "\t\tprint(\"x\")");
	CHECK(lines[5] == "\t\tprint(\"big\")");

	REQUIRE(find_branch(*func, "If", 4, "False", node, port));
	REQUIRE(GraphScriptEdit::plan_insert_at_output(BRANCHES, *func, node, port, "print(\"x\")", change, error));
	REQUIRE(GraphScriptEdit::check_change(BRANCHES, change, new_source, error));
	lines = lines_of(new_source);
	CHECK(lines[5] == "\telse:");
	CHECK(lines[6] == "\t\tprint(\"x\")");
	CHECK(lines[7] == "\t\tprint(\"small\")");

	REQUIRE(find_branch(*func, "For", 10, "Loop Body", node, port));
	REQUIRE(GraphScriptEdit::plan_insert_at_output(BRANCHES, *func, node, port, "print(\"x\")", change, error));
	REQUIRE(GraphScriptEdit::check_change(BRANCHES, change, new_source, error));
	CHECK(lines_of(new_source)[10] == "\t\tprint(\"x\")");

	// "Done" is behind the loop.
	REQUIRE(find_branch(*func, "For", 10, "Done", node, port));
	REQUIRE(GraphScriptEdit::plan_insert_at_output(BRANCHES, *func, node, port, "print(\"after\")", change, error));
	REQUIRE(GraphScriptEdit::check_change(BRANCHES, change, new_source, error));
	CHECK(lines_of(new_source)[11] == "\tprint(\"after\")");

	// A branch that only has `pass` gets the statement instead of it.
	REQUIRE(find_branch(*func, "If", 12, "True", node, port));
	REQUIRE(GraphScriptEdit::plan_insert_at_output(BRANCHES, *func, node, port, "print(\"x\")", change, error));
	REQUIRE(GraphScriptEdit::check_change(BRANCHES, change, new_source, error));
	lines = lines_of(new_source);
	CHECK(lines[12] == "\t\tprint(\"x\")");
	CHECK(lines[13] == "\telif a == 1:");

	// The start of the function.
	int entry = -1;
	for (const GraphScriptNode &n : func->nodes) {
		if (n.kind == GraphScriptNode::KIND_ENTRY) {
			entry = n.id;
		}
	}
	REQUIRE(entry >= 0);
	REQUIRE(GraphScriptEdit::plan_insert_at_output(BRANCHES, *func, entry, 0, "print(\"first\")", change, error));
	REQUIRE(GraphScriptEdit::check_change(BRANCHES, change, new_source, error));
	CHECK(lines_of(new_source)[3] == "\tprint(\"first\")");
}

TEST_CASE("[GraphScriptEdit] the False output of an if without else creates one") {
	GraphScriptResult result;
	GraphScriptReader::read(BRANCHES, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "run");
	REQUIRE(func != nullptr);
	GraphScriptChange change;
	String new_source;
	String error;
	int node = -1;
	int port = -1;

	REQUIRE(find_branch(*func, "If", 8, "False", node, port));
	REQUIRE(GraphScriptEdit::plan_insert_at_output(BRANCHES, *func, node, port, "print(\"x\")", change, error));
	REQUIRE(GraphScriptEdit::check_change(BRANCHES, change, new_source, error));
	Vector<String> lines = lines_of(new_source);
	CHECK(lines[8] == "\t\tprint(\"huge\")");
	CHECK(lines[9] == "\telse:");
	CHECK(lines[10] == "\t\tprint(\"x\")");
	CHECK(lines[11] == "\tfor i in range(3):");

	// An elif instead of an else, with the block of the snippet below it.
	REQUIRE(GraphScriptEdit::plan_insert_at_output(BRANCHES, *func, node, port, "elif true:\n\tpass", change, error));
	REQUIRE(GraphScriptEdit::check_change(BRANCHES, change, new_source, error));
	lines = lines_of(new_source);
	CHECK(lines[9] == "\telif true:");
	CHECK(lines[10] == "\t\tpass");

	// The elif of an if/elif chain has its own False output, which ends the chain with an else.
	REQUIRE(find_branch(*func, "If", 14, "False", node, port));
	REQUIRE(GraphScriptEdit::plan_insert_at_output(BRANCHES, *func, node, port, "print(\"x\")", change, error));
	REQUIRE(GraphScriptEdit::check_change(BRANCHES, change, new_source, error));
	lines = lines_of(new_source);
	CHECK(lines[14] == "\t\tprint(\"one\")");
	CHECK(lines[15] == "\telse:");
	CHECK(lines[16] == "\t\tprint(\"x\")");
	CHECK(lines[17] == "\twhile a > 0:");

	// The False output of an if that continues with an elif is refused.
	REQUIRE(find_branch(*func, "If", 12, "False", node, port));
	CHECK_FALSE(GraphScriptEdit::plan_insert_at_output(BRANCHES, *func, node, port, "print(\"x\")", change, error));
	CHECK_FALSE(error.is_empty());
}

TEST_CASE("[GraphScriptEdit] an else at the end of the file and a statement with a bad snippet") {
	const String source = "func f(a):\n\tif a:\n\t\tprint(1)";
	GraphScriptResult result;
	GraphScriptReader::read(source, "res://s.gd", result);
	const GraphScriptFunction *func = find_function(result, "f");
	REQUIRE(func != nullptr);
	GraphScriptChange change;
	String new_source;
	String error;
	int node = -1;
	int port = -1;
	REQUIRE(find_branch(*func, "If", 2, "False", node, port));
	REQUIRE(GraphScriptEdit::plan_insert_at_output(source, *func, node, port, "print(2)", change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error));
	CHECK(new_source == "func f(a):\n\tif a:\n\t\tprint(1)\n\telse:\n\t\tprint(2)");

	// A snippet that is not valid is refused by the check, nothing changes.
	REQUIRE(GraphScriptEdit::plan_insert_at_output(source, *func, node, port, "print(", change, error));
	CHECK_FALSE(GraphScriptEdit::check_change(source, change, new_source, error));
}

TEST_CASE("[GraphScriptEdit] a value is put into an input") {
	const String source =
			"func f(a: int, name: String):\n"
			"\tvar speed := 2.0\n"
			"\tprint(\"hello\")\n"
			"\tprint(a + 1)\n"
			"\tprint()\n";
	GraphScriptResult result;
	GraphScriptReader::read(source, "res://s.gd", result, false);
	const GraphScriptFunction *func = find_function(result, "f");
	REQUIRE(func != nullptr);
	GraphScriptChange change;
	String new_source;
	String error;

	// The literal of the first print is replaced by a parameter.
	int print_node = -1;
	for (const GraphScriptNode &n : func->nodes) {
		if (n.title == "print()" && n.range.start_line == 3) {
			print_node = n.id;
		}
	}
	REQUIRE(print_node >= 0);
	REQUIRE(GraphScriptEdit::plan_set_input(source, *func, print_node, 1, "name", change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error));
	CHECK(lines_of(new_source)[2] == "\tprint(name)");

	// An expression with operators is put in parentheses so it keeps its meaning.
	REQUIRE(GraphScriptEdit::plan_set_input(source, *func, print_node, 1, "speed * 2", change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error));
	CHECK(lines_of(new_source)[2] == "\tprint((speed * 2))");

	// Text that does not parse is refused by the check, nothing changes.
	REQUIRE(GraphScriptEdit::plan_set_input(source, *func, print_node, 1, "speed *", change, error));
	CHECK_FALSE(GraphScriptEdit::check_change(source, change, new_source, error));

	// A name that does not exist adds an analyzer error and is refused as well.
	REQUIRE(GraphScriptEdit::plan_set_input(source, *func, print_node, 1, "nothing_here", change, error));
	CHECK_FALSE(GraphScriptEdit::check_change(source, change, new_source, error));

	// An input that has no value in the code yet (`print()`) cannot be set from the graph.
	int empty_node = -1;
	for (const GraphScriptNode &n : func->nodes) {
		if (n.title == "print()" && n.range.start_line == 5) {
			empty_node = n.id;
		}
	}
	REQUIRE(empty_node >= 0);
	CHECK_FALSE(GraphScriptEdit::plan_set_input(source, *func, empty_node, 1, "name", change, error));
	CHECK_FALSE(error.is_empty());

	// A wrong node or port is the "out of date" case.
	CHECK_FALSE(GraphScriptEdit::plan_set_input(source, *func, 9999, 0, "name", change, error));
	CHECK_FALSE(GraphScriptEdit::plan_set_input(source, *func, print_node, 99, "name", change, error));
}

TEST_CASE("[GraphScriptEdit] the input of an inferred variable takes the type of its value") {
	const String source =
			"extends Node\n"
			"func f(a: int):\n"
			"\tvar s := \"t\"\n"
			"\tvar x: int = 5\n"
			"\tvar loose = a\n"
			"\tvar scaled := a * 2.0\n"
			"\tvar mix := Vector3(1, 2, 3)\n"
			"\tfor i in range(2):\n"
			"\t\tvar inner := a + i\n";
	GraphScriptResult result;
	GraphScriptReader::read(source, "res://s.gd", result, false);
	const GraphScriptFunction *func = find_function(result, "f");
	REQUIRE(func != nullptr);

	auto value_port = [&](const String &p_title) -> const GraphScriptPort * {
		const GraphScriptNode *node = find_node(*func, p_title);
		if (!node) {
			return nullptr;
		}
		for (const GraphScriptPort &port : node->inputs) {
			if (port.name == "value") {
				return &port;
			}
		}
		return nullptr;
	};

	// A literal is plain from the code.
	const GraphScriptPort *s = value_port("var s");
	REQUIRE(s != nullptr);
	CHECK(s->type == "String");
	CHECK(s->type_is_inferred);
	// A written type is the type of the input; nothing is inferred.
	const GraphScriptPort *x = value_port("var x");
	REQUIRE(x != nullptr);
	CHECK(x->type == "int");
	CHECK_FALSE(x->type_is_inferred);
	// No type and no `:=`: any value fits.
	const GraphScriptPort *loose = value_port("var loose");
	REQUIRE(loose != nullptr);
	CHECK(loose->type.is_empty());
	CHECK_FALSE(loose->type_is_inferred);
	// A constructor is plain too.
	CHECK(value_port("var mix")->type == "Vector3");

	// An expression needs the type analysis.
	const GraphScriptPort *scaled = value_port("var scaled");
	REQUIRE(scaled != nullptr);
	CHECK(scaled->type.is_empty());
	CHECK(scaled->type_is_inferred);
	CHECK(GraphScriptEdit::get_expression_type(source, scaled->range) == "float");
	// Taking the value away keeps the type of the variable: 0.0, not 0.
	GraphScriptChange change;
	String error;
	String new_source;
	REQUIRE(GraphScriptEdit::plan_disconnect(source, *func, find_node(*func, "var scaled")->id, 1, change, error));
	REQUIRE(GraphScriptEdit::check_change(source, change, new_source, error));
	CHECK(lines_of(new_source)[5] == "\tvar scaled := 0.0");
	// Also inside a loop.
	const GraphScriptPort *inner = value_port("var inner");
	REQUIRE(inner != nullptr);
	CHECK(GraphScriptEdit::get_expression_type(source, inner->range) == "int");
	// A range that is no initializer gives nothing.
	CHECK(GraphScriptEdit::get_expression_type(source, GraphScriptRange()).is_empty());
}

TEST_CASE("[GraphScriptEdit] the debugger line finds the function and the innermost statement") {
	GraphScriptResult result;
	GraphScriptReader::read(BRANCHES, "res://s.gd", result, false);
	// BRANCHES: `func run(a)` at line 3, `if a > 1:` at line 4 with `print("big")` at line 5.
	const int function_index = GraphScriptEdit::find_function_at_line(result, 5);
	REQUIRE(function_index >= 0);
	CHECK(result.functions[function_index].name == "run");
	CHECK(GraphScriptEdit::find_function_at_line(result, 1) == -1);
	CHECK(GraphScriptEdit::find_function_at_line(result, 9999) == -1);

	const GraphScriptFunction &func = result.functions[function_index];
	// A line inside the if: the print, not the if around it.
	const int print_index = GraphScriptEdit::find_statement_at_line(func, 5);
	REQUIRE(print_index >= 0);
	CHECK(func.nodes[print_index].title == "print()");
	// The condition line is the if itself.
	const int if_index = GraphScriptEdit::find_statement_at_line(func, 4);
	REQUIRE(if_index >= 0);
	CHECK(func.nodes[if_index].title == "If");
	// The line of the function header is the entry node; a line outside the function nothing.
	const int entry_index = GraphScriptEdit::find_statement_at_line(func, 3);
	REQUIRE(entry_index >= 0);
	CHECK(func.nodes[entry_index].kind == GraphScriptNode::KIND_ENTRY);
	CHECK(GraphScriptEdit::find_statement_at_line(func, 1) == -1);
}

} // namespace TestGraphScriptEdit

#endif // MODULE_GDSCRIPT_ENABLED
