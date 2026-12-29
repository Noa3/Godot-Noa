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

#include "core/io/file_access.h"
#include "core/object/script_language.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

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

TEST_CASE("[GraphScriptNodes] a dragged value goes into the first parameter that takes it") {
	Vector<GraphScriptNodeEntry> entries;
	GraphScriptNodes::read_functions(SOURCE, "Healing.", true, "Classes/Healing", entries);
	const GraphScriptNodeEntry *heal = find_entry(entries, "heal");
	REQUIRE(heal != nullptr);
	GraphScriptNodeEntry made;

	// An int skips `target: Node` and fills `amount`.
	REQUIRE(GraphScriptNodes::make_entry_for_value(*heal, "int", "hp", made));
	CHECK(made.code == "Healing.heal(null, hp)");
	// A Node2D is a Node.
	REQUIRE(GraphScriptNodes::make_entry_for_value(*heal, "Node2D", "player", made));
	CHECK(made.code == "Healing.heal(player, 0)");
	// A value of unknown type goes into the first parameter.
	REQUIRE(GraphScriptNodes::make_entry_for_value(*heal, "", "x", made));
	CHECK(made.code == "Healing.heal(x, 0)");
	// The defaulted parameter takes a Color; a Vector3 fits nothing.
	CHECK_FALSE(GraphScriptNodes::make_entry_for_value(*heal, "Vector3", "v", made));
	REQUIRE(GraphScriptNodes::make_entry_for_value(*heal, "Color", "c", made));
	CHECK(made.code == "Healing.heal(null, 0, c)");

	// A function without parameters takes no value.
	const GraphScriptNodeEntry *plain = find_entry(entries, "plain");
	REQUIRE(plain != nullptr);
	CHECK_FALSE(GraphScriptNodes::make_entry_for_value(*plain, "int", "n", made));

	// Basics: Print takes anything, If takes a bool.
	const Vector<GraphScriptNodeEntry> basics = GraphScriptNodes::get_builtin_entries();
	const GraphScriptNodeEntry *print = find_entry(basics, "Print");
	const GraphScriptNodeEntry *if_entry = find_entry(basics, "If");
	REQUIRE(print != nullptr);
	REQUIRE(if_entry != nullptr);
	REQUIRE(GraphScriptNodes::make_entry_for_value(*print, "Vector3", "pos", made));
	CHECK(made.code == "print(pos)");
	CHECK_FALSE(GraphScriptNodes::make_entry_for_value(*if_entry, "String", "s", made));
	REQUIRE(GraphScriptNodes::make_entry_for_value(*if_entry, "bool", "alive", made));
	CHECK(made.code == "if alive:\n\tpass");
}

TEST_CASE("[GraphScriptNodes] type compatibility") {
	CHECK(GraphScriptNodes::types_compatible("", "int"));
	CHECK(GraphScriptNodes::types_compatible("Variant", "String"));
	CHECK(GraphScriptNodes::types_compatible("float", "int"));
	CHECK_FALSE(GraphScriptNodes::types_compatible("int", "float"));
	CHECK_FALSE(GraphScriptNodes::types_compatible("String", "int"));
	CHECK(GraphScriptNodes::types_compatible("Node", "Label"));
	CHECK_FALSE(GraphScriptNodes::types_compatible("Label", "Node"));
	// A script class is not known here: allowed.
	CHECK(GraphScriptNodes::types_compatible("Enemy", "Boss"));
	CHECK_FALSE(GraphScriptNodes::types_compatible("Vector2", "Enemy"));
}

TEST_CASE("[GraphScriptNodes] members of script classes and what they inherit") {
	const String enemy_path = TestUtils::get_temp_path("gs_enemy.gd");
	const String boss_path = TestUtils::get_temp_path("gs_boss.gd");
	{
		Ref<FileAccess> f = FileAccess::open(enemy_path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string(
				"class_name GsEnemy\n"
				"extends Node3D\n"
				"var health: int = 10\n"
				"var _hidden = 1\n"
				"func take_damage(amount: int):\n"
				"\tpass\n"
				"func _private():\n"
				"\tpass\n");
	}
	{
		Ref<FileAccess> f = FileAccess::open(boss_path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string(
				"class_name GsBoss\n"
				"extends GsEnemy\n"
				"func roar():\n"
				"\tpass\n");
	}
	ScriptServer::add_global_class("GsEnemy", "Node3D", "GDScript", enemy_path, false, false);
	ScriptServer::add_global_class("GsBoss", "GsEnemy", "GDScript", boss_path, false, false);

	// A value of the class: its own members, the inherited ones, then the engine's.
	Vector<GraphScriptNodeEntry> entries;
	GraphScriptNodes::collect_class_members("GsBoss", "boss", "", entries);
	const GraphScriptNodeEntry *roar = find_entry(entries, "roar");
	const GraphScriptNodeEntry *damage = find_entry(entries, "take_damage");
	const GraphScriptNodeEntry *health = find_entry(entries, "Set health");
	const GraphScriptNodeEntry *engine = find_entry(entries, "queue_free");
	REQUIRE(roar != nullptr);
	REQUIRE(damage != nullptr);
	REQUIRE(health != nullptr);
	REQUIRE(engine != nullptr);
	CHECK(roar->code == "boss.roar()");
	CHECK(damage->code == "boss.take_damage(0)");
	CHECK(damage->category == "Classes/GsEnemy");
	CHECK(health->code == "boss.health = 0");
	CHECK(engine->code == "boss.queue_free()");
	CHECK(find_entry(entries, "_private") == nullptr);
	CHECK(find_entry(entries, "Set _hidden") == nullptr);

	// The script itself: no prefix, its own functions are left out (they are in "This Script").
	entries.clear();
	GraphScriptNodes::collect_class_members("GsEnemy", String(), enemy_path, entries);
	CHECK(find_entry(entries, "take_damage") == nullptr);
	REQUIRE(find_entry(entries, "queue_free") != nullptr);
	CHECK(find_entry(entries, "queue_free")->code == "queue_free()");
	REQUIRE(find_entry(entries, "Set position") != nullptr);
	CHECK(find_entry(entries, "Set position")->code == "position = Vector3.ZERO");

	// A script that extends another one gets the functions of that one.
	entries.clear();
	GraphScriptNodes::collect_class_members("GsEnemy", String(), boss_path, entries);
	REQUIRE(find_entry(entries, "take_damage") != nullptr);
	CHECK(find_entry(entries, "take_damage")->code == "take_damage(0)");
	CHECK(find_entry(entries, "take_damage")->category == "Inherited/GsEnemy");

	// An engine class and an unknown name.
	entries.clear();
	GraphScriptNodes::collect_class_members("Label", "label", "", entries);
	REQUIRE(find_entry(entries, "Set text") != nullptr);
	CHECK(find_entry(entries, "Set text")->code == "label.text = \"\"");
	entries.clear();
	GraphScriptNodes::collect_class_members("NoSuchThing", "x", "", entries);
	CHECK(entries.is_empty());

	ScriptServer::remove_global_class("GsBoss");
	ScriptServer::remove_global_class("GsEnemy");
}

TEST_CASE("[GraphScriptNodes] a variable without a written type gets the type of its value") {
	const String source =
			"extends Node\n"
			"var name_text := \"abc\"\n"
			"var count := 3\n"
			"var pos := Vector3(1, 2, 3)\n"
			"var items := []\n"
			"var unknown := get_child_count() * 2\n";
	Vector<GraphScriptNodeEntry> entries;
	GraphScriptNodes::read_variables(source, "", "This Script", entries);
	REQUIRE(find_entry(entries, "Set name_text") != nullptr);
	CHECK(find_entry(entries, "Set name_text")->signature == "name_text: String");
	CHECK(find_entry(entries, "Set count")->signature == "count: int");
	CHECK(find_entry(entries, "Set pos")->signature == "pos: Vector3");
	CHECK(find_entry(entries, "Set items")->signature == "items: Array");
	CHECK(find_entry(entries, "Set unknown")->signature == "unknown");
	// So a String input does not offer the int.
	GraphScriptNodeEntry made;
	CHECK(GraphScriptNodes::make_value_entry(*find_entry(entries, "Set name_text"), "String", made));
	CHECK_FALSE(GraphScriptNodes::make_value_entry(*find_entry(entries, "Set count"), "String", made));
}

TEST_CASE("[GraphScriptNodes] entries become values for an input") {
	const String source =
			"extends Node\n"
			"var health: int = 10\n"
			"var label_text := \"hi\"\n"
			"func get_speed() -> float:\n\treturn 1.0\n"
			"func get_name_text() -> String:\n\treturn \"x\"\n"
			"func no_result() -> void:\n\tpass\n"
			"func untyped():\n\treturn 1\n";
	Vector<GraphScriptNodeEntry> entries;
	GraphScriptNodes::read_functions(source, "", false, "This Script", entries);
	GraphScriptNodes::read_variables(source, "", "This Script", entries);
	GraphScriptNodeEntry made;

	// A function with a return type becomes its call, and only fits inputs that take it.
	const GraphScriptNodeEntry *speed = find_entry(entries, "get_speed");
	REQUIRE(speed != nullptr);
	REQUIRE(GraphScriptNodes::make_value_entry(*speed, "float", made));
	CHECK(made.code == "get_speed()");
	CHECK(GraphScriptNodes::make_value_entry(*speed, "", made));
	CHECK_FALSE(GraphScriptNodes::make_value_entry(*speed, "String", made));
	// An int input does not take a float.
	CHECK_FALSE(GraphScriptNodes::make_value_entry(*speed, "int", made));
	// void gives no value; an untyped function might.
	CHECK_FALSE(GraphScriptNodes::make_value_entry(*find_entry(entries, "no_result"), "", made));
	CHECK(GraphScriptNodes::make_value_entry(*find_entry(entries, "untyped"), "int", made));

	// A variable becomes its name.
	const GraphScriptNodeEntry *health = find_entry(entries, "Set health");
	REQUIRE(health != nullptr);
	REQUIRE(GraphScriptNodes::make_value_entry(*health, "float", made));
	CHECK(made.code == "health");
	CHECK(made.name == "health");
	CHECK_FALSE(GraphScriptNodes::make_value_entry(*health, "String", made));

	// The basics and Custom Code are statements.
	const Vector<GraphScriptNodeEntry> basics = GraphScriptNodes::get_builtin_entries();
	for (const GraphScriptNodeEntry &basic : basics) {
		CHECK_FALSE(GraphScriptNodes::make_value_entry(basic, "", made));
	}

	// An engine method keeps only the call, a property its name.
	entries.clear();
	GraphScriptNodes::collect_class_members("Node", String(), "", entries);
	const GraphScriptNodeEntry *get_parent = find_entry(entries, "get_parent");
	REQUIRE(get_parent != nullptr);
	REQUIRE(GraphScriptNodes::make_value_entry(*get_parent, "Node", made));
	CHECK(made.code == "get_parent()");
	const GraphScriptNodeEntry *queue_free = find_entry(entries, "queue_free");
	REQUIRE(queue_free != nullptr);
	CHECK_FALSE(GraphScriptNodes::make_value_entry(*queue_free, "", made));
	const GraphScriptNodeEntry *priority = find_entry(entries, "Set process_priority");
	REQUIRE(priority != nullptr);
	REQUIRE(GraphScriptNodes::make_value_entry(*priority, "int", made));
	CHECK(made.code == "process_priority");
	CHECK_FALSE(GraphScriptNodes::make_value_entry(*priority, "String", made));
}

} // namespace TestGraphScriptNodes

#endif // MODULE_GDSCRIPT_ENABLED
