/**************************************************************************/
/*  test_graph_script_add_menu.h                                          */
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

#include "../editor/graph_script_add_dialog.h"

#include "tests/test_macros.h"

namespace TestGraphScriptAddMenu {

static GraphScriptNodeEntry make(const String &p_name, const String &p_category, bool p_engine = false) {
	GraphScriptNodeEntry e;
	e.name = p_name;
	e.category = p_category;
	e.engine = p_engine;
	return e;
}

TEST_CASE("[GraphScriptAddMenu] what is at hand comes first, the rest by category") {
	Vector<GraphScriptNodeEntry> entries;
	entries.push_back(make("zap", "Autoloads/Zed")); // 0
	entries.push_back(make("get_node", "Node", true)); // 1
	entries.push_back(make("run", "This Script")); // 2
	entries.push_back(make("Print", "Basics")); // 3
	entries.push_back(make("a", "This Function")); // 4
	entries.push_back(make("queue_free", "Common", true)); // 5
	entries.push_back(make("alpha", "Autoloads/Alpha")); // 6
	entries.push_back(make("b", "This Function")); // 7

	const Vector<int> order = GraphScriptAddDialog::get_menu_order(entries);
	REQUIRE(order.size() == entries.size());
	// This Function and Common first (in the order they were made), then Basics, This Script,
	// engine classes, and the other categories by name.
	CHECK(order[0] == 4);
	CHECK(order[1] == 5);
	CHECK(order[2] == 7);
	CHECK(order[3] == 3);
	CHECK(order[4] == 2);
	CHECK(order[5] == 1);
	CHECK(order[6] == 6);
	CHECK(order[7] == 0);
}

TEST_CASE("[GraphScriptAddMenu] the entry info has the signature, the description and the code") {
	GraphScriptNodeEntry e = make("heal", "Gameplay/Health");
	e.signature = "heal(amount: int) -> void";
	e.description = "Heals.";
	e.code = "heal(0)";
	const String info = GraphScriptAddDialog::get_entry_info(e);
	CHECK(info.begins_with("heal(amount: int) -> void\nGameplay/Health"));
	CHECK(info.contains("Heals."));
	CHECK(info.contains("heal(0)"));

	// Without a signature the name stands in for it.
	GraphScriptNodeEntry plain = make("Print", "Basics");
	CHECK(GraphScriptAddDialog::get_entry_info(plain).begins_with("Print\nBasics"));
}

} // namespace TestGraphScriptAddMenu

#endif // MODULE_GDSCRIPT_ENABLED
