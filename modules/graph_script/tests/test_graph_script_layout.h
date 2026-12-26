/**************************************************************************/
/*  test_graph_script_layout.h                                            */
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

#include "../graph_script_layout.h"
#include "../graph_script_reader.h"

#include "tests/test_macros.h"

namespace TestGraphScriptLayout {

static const char *SOURCE =
		"extends Node\n"
		"\n"
		"func go():\n"
		"\tprint(\"hi\")\n"
		"\tvar x = 1\n";

TEST_CASE("[GraphScriptLayout] positions are saved as sorted text and read back") {
	Dictionary positions;
	positions["1:1:print()"] = Vector2(120.4, 40.6);
	positions["0:1:go"] = Vector2(0, 0);
	Dictionary data;
	GraphScriptLayout::set_function(data, "go", positions);

	const String text = GraphScriptLayout::serialize(data);
	CHECK(text.contains("\"version\": 1"));
	// Sorted keys: go's entry node comes before print().
	CHECK(text.find("0:1:go") < text.find("1:1:print()"));

	const Dictionary parsed = GraphScriptLayout::parse(text);
	Vector2 p;
	REQUIRE(GraphScriptLayout::get_position(parsed, "go", "1:1:print()", p));
	CHECK(p == Vector2(120, 41));
	CHECK_FALSE(GraphScriptLayout::get_position(parsed, "go", "9:9:nothing", p));
	CHECK_FALSE(GraphScriptLayout::get_position(parsed, "other", "1:1:print()", p));

	GraphScriptLayout::set_function(data, "go", Dictionary());
	CHECK(data.is_empty());
}

TEST_CASE("[GraphScriptLayout] damaged files are ignored") {
	CHECK(GraphScriptLayout::parse("").is_empty());
	CHECK(GraphScriptLayout::parse("not json").is_empty());
	CHECK(GraphScriptLayout::parse("[1, 2]").is_empty());
	CHECK(GraphScriptLayout::parse("{\"functions\": {\"go\": {\"a\": [1], \"b\": \"x\"}}}").is_empty());
}

TEST_CASE("[GraphScriptLayout] a node keeps its key when lines are added above the function") {
	GraphScriptResult before;
	GraphScriptReader::read(SOURCE, "res://l.gd", before);
	GraphScriptResult after;
	GraphScriptReader::read(String("# new comment\nvar y = 2\n") + SOURCE, "res://l.gd", after);
	REQUIRE(before.functions.size() == 1);
	REQUIRE(after.functions.size() == 1);
	REQUIRE(before.functions[0].nodes.size() == after.functions[0].nodes.size());
	for (int i = 0; i < before.functions[0].nodes.size(); i++) {
		CHECK(GraphScriptLayout::node_key(before.functions[0], before.functions[0].nodes[i]) == GraphScriptLayout::node_key(after.functions[0], after.functions[0].nodes[i]));
	}
	CHECK(GraphScriptLayout::function_key(before.functions[0], true) != GraphScriptLayout::function_key(before.functions[0], false));
	CHECK(GraphScriptLayout::get_layout_path("res://a/player.gd") == "res://a/player.gd.layout");
}

} // namespace TestGraphScriptLayout

#endif // MODULE_GDSCRIPT_ENABLED
