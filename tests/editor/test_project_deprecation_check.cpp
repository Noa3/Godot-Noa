/**************************************************************************/
/*  test_project_deprecation_check.cpp                                    */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_project_deprecation_check)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/project_manager/project_compat_check.h"
#include "editor/project_manager/project_deprecation_check.h"
#include "tests/test_utils.h"

namespace TestProjectDeprecationCheck {

static void _write_file(const String &p_path, const String &p_content) {
	DirAccess::make_dir_recursive_absolute(p_path.get_base_dir());
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string(p_content);
}

static bool _has_text(const Vector<ProjectCompatCheck::Finding> &p_findings, const String &p_needle) {
	for (const ProjectCompatCheck::Finding &finding : p_findings) {
		if (finding.text.contains(p_needle)) {
			return true;
		}
	}
	return false;
}

TEST_CASE("[ProjectDeprecationCheck] Text helpers") {
	CHECK(ProjectDeprecationCheck::strip_bbcode("Use [member format] instead.") == "Use format instead.");
	CHECK(ProjectDeprecationCheck::strip_bbcode("Use [method Node.add_child] or [b]more[/b].") == "Use Node.add_child or more.");
	CHECK(ProjectDeprecationCheck::strip_bbcode("[code]x[/code]") == "x");
	CHECK(ProjectDeprecationCheck::strip_bbcode("open [bracket").begins_with("open"));
	CHECK(ProjectDeprecationCheck::snake_to_pascal("set_suffix") == "SetSuffix");
	CHECK(ProjectDeprecationCheck::snake_to_pascal("suffix") == "Suffix");
	CHECK(ProjectDeprecationCheck::snake_to_pascal("scaling_3d_mode") == "Scaling3DMode");
}

TEST_CASE("[ProjectDeprecationCheck] The class reference lists deprecated members") {
	const Vector<ProjectDeprecationCheck::Member> &members = ProjectDeprecationCheck::get_deprecated_members();
	bool found_suffix = false;
	for (const ProjectDeprecationCheck::Member &member : members) {
		if (member.class_name == "SpinBox" && member.name == "suffix") {
			found_suffix = true;
			CHECK(member.kind == "property");
			CHECK(member.message.contains("format"));
			CHECK_FALSE(member.message.contains("["));
		}
	}
	CHECK(found_suffix);
}

TEST_CASE("[ProjectDeprecationCheck] Scripts and scenes with a made-up member list") {
	const String dir = TestUtils::get_temp_path("deprecation_check");
	_write_file(dir.path_join("a.gd"), "extends Node\nvar box: SpinBox\nfunc _ready():\n\tbox.suffix = \"%\"\n\t# box.prefix = \"x\"\n");
	_write_file(dir.path_join("b.cs"), "using Godot;\npublic partial class B : Node { SpinBox box; void F() { box.Suffix = \"%\"; box.SetSuffix(\"x\"); } }\n");
	_write_file(dir.path_join("c.gd"), "extends Node\nfunc _ready():\n\tvar other = Thing.new()\n\tother.suffix = 1\n");
	_write_file(dir.path_join("d.gd"), "extends Button\nfunc _ready():\n\tbutton_old_name(1)\n");
	_write_file(dir.path_join("e.gd"), "extends Node\nfunc _ready():\n\tprint(Gadget.OLD_MODE)\n\tprint(Other.OLD_MODE)\n");
	_write_file(dir.path_join("s.tscn"), "[gd_scene format=3]\n\n[node name=\"S\" type=\"SpinBox\"]\nsuffix = \"x\"\nprefix = \"y\"\n\n[node name=\"L\" type=\"Label\"]\nsuffix = \"unrelated\"\n");

	Vector<ProjectDeprecationCheck::Member> members;
	members.push_back({ "SpinBox", "suffix", "property", "Use format instead." });
	members.push_back({ "SpinBox", "set_suffix", "method", "" });
	members.push_back({ "BaseButton", "button_old_name", "method", "Renamed." });
	members.push_back({ "Gadget", "OLD_MODE", "constant", "Gone." });

	ProjectDeprecationCheck::Input input;
	input.project_path = dir;
	input.scripts = { "a.gd", "b.cs", "c.gd", "d.gd", "e.gd" };
	input.text_resources = { "s.tscn" };
	Vector<ProjectCompatCheck::Finding> findings;
	ProjectDeprecationCheck::check(input, members, findings);

	// a.gd and b.cs name SpinBox; the scene sets suffix on a SpinBox node.
	CHECK(_has_text(findings, "SpinBox.suffix (property) is deprecated and may be used in a.gd:4"));
	CHECK(_has_text(findings, "b.cs:2"));
	CHECK(_has_text(findings, "s.tscn:4"));
	CHECK(_has_text(findings, "Use format instead."));
	// A label's own "suffix" line and the commented-out line are not reported.
	CHECK_FALSE(_has_text(findings, "s.tscn:9"));
	CHECK_FALSE(_has_text(findings, "a.gd:5"));
	// c.gd never names SpinBox.
	CHECK_FALSE(_has_text(findings, "c.gd"));
	// A call without a dot counts in a script that extends a class derived from the declaring one.
	CHECK(_has_text(findings, "BaseButton.button_old_name (method) is deprecated and may be used in d.gd:3"));
	// A constant counts only behind its own class name.
	CHECK(_has_text(findings, "Gadget.OLD_MODE (constant) is deprecated and may be used in e.gd:3"));
	CHECK_FALSE(_has_text(findings, "e.gd:4"));
	for (const ProjectCompatCheck::Finding &finding : findings) {
		CHECK(finding.severity == ProjectCompatCheck::SEVERITY_INFO);
	}
}

TEST_CASE("[ProjectDeprecationCheck] Check Compatibility reports a deprecated property of the real class reference") {
	const String dir = TestUtils::get_temp_path("deprecation_check_project");
	_write_file(dir.path_join("project.godot"), "config_version=5\n");
	_write_file(dir.path_join("ui.tscn"), "[gd_scene format=3]\n\n[node name=\"Spin\" type=\"SpinBox\"]\nsuffix = \"%\"\n");

	const ProjectCompatCheck::Result result = ProjectCompatCheck::check(dir);
	bool reported = false;
	for (const ProjectCompatCheck::Finding &finding : result.findings) {
		if (finding.text.contains("SpinBox.suffix") && finding.text.contains("ui.tscn:4")) {
			reported = true;
		}
	}
	CHECK(reported);
	CHECK_FALSE(result.has_errors());
}

} // namespace TestProjectDeprecationCheck

#endif // TOOLS_ENABLED
