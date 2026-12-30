/**************************************************************************/
/*  test_project_checker_names.h                                          */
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

#ifdef TOOLS_ENABLED

#include "../editor/project_checker.h"
#include "../editor/project_checker_fork_classes.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/class_db.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestProjectCheckerNames {

static void _write(const String &p_root, const String &p_path, const String &p_text) {
	const String full = p_root.path_join(p_path);
	DirAccess::make_dir_recursive_absolute(full.get_base_dir());
	Ref<FileAccess> f = FileAccess::open(full, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string(p_text);
}

static Vector<ProjectChecker::Finding> _findings(const Vector<ProjectChecker::Finding> &p_all, const String &p_path) {
	Vector<ProjectChecker::Finding> result;
	for (const ProjectChecker::Finding &f : p_all) {
		if (f.check == "class_name_collision" && f.path == p_path) {
			result.push_back(f);
		}
	}
	return result;
}

TEST_CASE("[ProjectChecker][ClassNames] the list of GodotN classes is sorted and has no duplicates") {
	String previous;
	for (int i = 0; ProjectCheckerForkClasses::ENTRIES[i].name; i++) {
		const String name = ProjectCheckerForkClasses::ENTRIES[i].name;
		CHECK_MESSAGE(previous < name, vformat("'%s' must come after '%s'.", name, previous));
		CHECK(!String(ProjectCheckerForkClasses::ENTRIES[i].module).is_empty());
		previous = name;
	}
	CHECK(!previous.is_empty());
}

TEST_CASE("[ProjectChecker][ClassNames] script classes and autoloads named like a GodotN class") {
	// The names must be classes of this build; a build without the module has nothing to collide with.
	if (!ClassDB::class_exists("Timeline") || !ClassDB::class_exists("InputManager") || !ClassDB::class_exists("SaveSystem")) {
		return;
	}
	const String root = TestUtils::get_temp_path("project_checker_names");
	Ref<DirAccess> da = DirAccess::open(root);
	if (da.is_valid()) {
		da->erase_contents_recursive();
	}
	_write(root, "project.godot", "config_version=5\n\n[autoload]\n\nInputManager=\"*res://input_manager.gd\"\nGameState=\"*res://game_state.gd\"\n");
	_write(root, "input_manager.gd", "extends Node\n");
	_write(root, "game_state.gd", "extends Node\n");

	_write(root, "timeline.gd", "@tool\nextends Control\nclass_name Timeline\n");
	_write(root, "one_line.gd", "@icon(\"res://my icon.svg\") class_name SaveSystem extends Node\n");
	_write(root, "inner.gd", "extends Node\n\nclass Timeline extends RefCounted:\n\tvar a = 1\n");
	// The usual way to name a preloaded script: a member with the name of the class.
	_write(root, "member.gd", "extends Node\n\nconst Timeline = preload(\"res://timeline.gd\")\n@export var SaveSystem: Node\n\nfunc _ready():\n\tvar InputManager = 1\n\tprint(InputManager)\n");
	_write(root, "fine.gd", "class_name GameTimeline\nextends Node\n");
	// Names that only appear in a comment or a string are not classes.
	_write(root, "text_only.gd", "extends Node\n# class_name Timeline\nvar s = \"class_name SaveSystem\"\nvar t = Timeline.new()\n");
	// An addon is not the project's own code.
	_write(root, "addons/some/timeline.gd", "class_name Timeline\nextends Node\n");
	_write(root, "Cutscene.cs", "using Godot;\n\n[GlobalClass]\npublic partial class Timeline : Resource\n{\n}\n");
	_write(root, "Plain.cs", "using Godot;\n\npublic partial class SaveSystem : Node\n{\n}\n");

	ProjectChecker::Options options;
	options.root = root;
	const Vector<ProjectChecker::Finding> all = ProjectChecker::run(options);

	const Vector<ProjectChecker::Finding> top = _findings(all, "res://timeline.gd");
	REQUIRE(top.size() == 1);
	CHECK(top[0].severity == ProjectChecker::SEVERITY_WARNING);
	CHECK(top[0].line == 3);
	CHECK(top[0].title.contains("Timeline"));
	CHECK(top[0].explanation.contains("hides a native class"));
	CHECK(top[0].explanation.contains("GameTimeline")); // The suggested new name.
	CHECK(top[0].explanation.contains("module timeline"));

	const Vector<ProjectChecker::Finding> one_line = _findings(all, "res://one_line.gd");
	REQUIRE(one_line.size() == 1);
	CHECK(one_line[0].title.contains("SaveSystem"));

	const Vector<ProjectChecker::Finding> inner = _findings(all, "res://inner.gd");
	REQUIRE(inner.size() == 1);
	CHECK(inner[0].line == 3);

	// Only the members of the script itself count; a local variable with the name is just a shadowing warning in GDScript.
	const Vector<ProjectChecker::Finding> member = _findings(all, "res://member.gd");
	REQUIRE(member.size() == 2);
	CHECK(member[0].line == 3);
	CHECK(member[0].title.contains("Timeline"));
	CHECK(member[0].explanation.contains("shadows a native class"));
	CHECK(member[1].line == 4);
	CHECK(member[1].title.contains("SaveSystem"));

	const Vector<ProjectChecker::Finding> autoload = _findings(all, "res://project.godot");
	REQUIRE(autoload.size() == 1);
	CHECK(autoload[0].title.contains("InputManager"));
	CHECK(autoload[0].title.contains("Autoload"));

	const Vector<ProjectChecker::Finding> csharp = _findings(all, "res://Cutscene.cs");
	REQUIRE(csharp.size() == 1);
	CHECK(csharp[0].line == 4);

	CHECK(_findings(all, "res://fine.gd").is_empty());
	CHECK(_findings(all, "res://text_only.gd").is_empty());
	CHECK(_findings(all, "res://addons/some/timeline.gd").is_empty());
	CHECK(_findings(all, "res://Plain.cs").is_empty()); // Not a [GlobalClass]: C# resolves the name in the project's namespace.

	SUBCASE("the check can be switched off") {
		options.disabled_checks.insert("class_name_collision");
		const Vector<ProjectChecker::Finding> off = ProjectChecker::run(options);
		CHECK(_findings(off, "res://timeline.gd").is_empty());
		CHECK(_findings(off, "res://project.godot").is_empty());
	}

	SUBCASE("a finding can be ignored") {
		options.ignored.insert("class_name_collision|res://timeline.gd");
		CHECK(_findings(ProjectChecker::run(options), "res://timeline.gd").is_empty());
	}
}

} // namespace TestProjectCheckerNames

#endif // TOOLS_ENABLED
