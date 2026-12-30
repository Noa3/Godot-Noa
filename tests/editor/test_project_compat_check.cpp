/**************************************************************************/
/*  test_project_compat_check.cpp                                         */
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

TEST_FORCE_LINK(test_project_compat_check)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/class_db.h"
#include "core/version.h"
#include "editor/project_manager/project_compat_check.h"
#include "tests/test_utils.h"

namespace TestProjectCompatCheck {

static void _write_file(const String &p_path, const String &p_content) {
	DirAccess::make_dir_recursive_absolute(p_path.get_base_dir());
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string(p_content);
}

static bool _has_finding(const ProjectCompatCheck::Result &p_result, ProjectCompatCheck::Severity p_severity, const String &p_needle) {
	for (const ProjectCompatCheck::Finding &finding : p_result.findings) {
		if (finding.severity == p_severity && finding.text.contains(p_needle)) {
			return true;
		}
	}
	return false;
}

TEST_CASE("[ProjectCompatCheck] Version parsing and comparison") {
	int a[3];
	int b[3];
	ProjectCompatCheck::parse_version("4.2", a, 0);
	CHECK(a[0] == 4);
	CHECK(a[1] == 2);
	CHECK(a[2] == 0);
	ProjectCompatCheck::parse_version("4.2", b, 9999);
	CHECK(b[2] == 9999);
	CHECK(ProjectCompatCheck::compare_version(a, b) < 0);
	CHECK(ProjectCompatCheck::compare_version(a, a) == 0);
	CHECK(ProjectCompatCheck::compare_version(b, a) > 0);
}

TEST_CASE("[ProjectCompatCheck] Healthy project has no errors and is not modified") {
	const String dir = TestUtils::get_temp_path("compat_ok");
	_write_file(dir.path_join("project.godot"), "config_version=5\n\n[application]\n\nconfig/name=\"Ok\"\nrun/main_scene=\"res://main.tscn\"\n");
	_write_file(dir.path_join("main.tscn"), "[gd_scene format=3]\n\n[node name=\"Main\" type=\"Node3D\"]\n");
	const String before = FileAccess::get_file_as_string(dir.path_join("project.godot"));

	const ProjectCompatCheck::Result result = ProjectCompatCheck::check(dir);
	CHECK_FALSE(result.has_errors());
	CHECK(result.count(ProjectCompatCheck::SEVERITY_WARNING) == 0);
	CHECK(result.scanned_text_resources == 1);
	CHECK(FileAccess::get_file_as_string(dir.path_join("project.godot")) == before);
}

TEST_CASE("[ProjectCompatCheck] Too new config_version and missing main scene") {
	const String dir = TestUtils::get_temp_path("compat_newer");
	_write_file(dir.path_join("project.godot"), "config_version=99\n\n[application]\n\nrun/main_scene=\"res://gone.tscn\"\n");

	const ProjectCompatCheck::Result result = ProjectCompatCheck::check(dir);
	CHECK(result.has_errors());
	CHECK(_has_finding(result, ProjectCompatCheck::SEVERITY_ERROR, "newer, incompatible"));
	CHECK(_has_finding(result, ProjectCompatCheck::SEVERITY_WARNING, "gone.tscn"));
}

TEST_CASE("[ProjectCompatCheck] Godot 3.x project is flagged") {
	const String dir = TestUtils::get_temp_path("compat_godot3");
	_write_file(dir.path_join("project.godot"), "config_version=4\n\n[application]\n\nconfig/name=\"Old\"\n");

	const ProjectCompatCheck::Result result = ProjectCompatCheck::check(dir);
	CHECK(_has_finding(result, ProjectCompatCheck::SEVERITY_WARNING, "Godot 3.x"));
}

TEST_CASE("[ProjectCompatCheck] GDExtension version limits") {
	const String dir = TestUtils::get_temp_path("compat_gdext");
	_write_file(dir.path_join("project.godot"), "config_version=5\n");
	_write_file(dir.path_join("addons/too_new/a.gdextension"), "[configuration]\nentry_symbol=\"a_init\"\ncompatibility_minimum=\"99.0\"\n");
	_write_file(dir.path_join("addons/too_old/b.gdextension"), "[configuration]\nentry_symbol=\"b_init\"\ncompatibility_minimum=\"4.1\"\ncompatibility_maximum=\"4.1\"\n");
	_write_file(dir.path_join("addons/no_symbol/c.gdextension"), "[configuration]\ncompatibility_minimum=\"4.1\"\n");

	const ProjectCompatCheck::Result result = ProjectCompatCheck::check(dir);
	CHECK(result.has_errors());
	CHECK(_has_finding(result, ProjectCompatCheck::SEVERITY_ERROR, "a.gdextension\" needs Godot 99.0"));
	CHECK(_has_finding(result, ProjectCompatCheck::SEVERITY_ERROR, "b.gdextension\" only supports Godot 4.1"));
	CHECK(_has_finding(result, ProjectCompatCheck::SEVERITY_ERROR, "c.gdextension\" has no configuration/entry_symbol"));
}

TEST_CASE("[ProjectCompatCheck] Unknown classes in text scenes") {
	const String dir = TestUtils::get_temp_path("compat_classes");
	_write_file(dir.path_join("project.godot"), "config_version=5\n");
	_write_file(dir.path_join("a.tscn"), "[gd_scene format=3]\n\n[node name=\"A\" type=\"ThisClassDoesNotExist\"]\n");
	_write_file(dir.path_join("sub/b.tres"), "[gd_resource type=\"ThisClassDoesNotExist\" format=3]\n");
	// Hidden folders are skipped.
	_write_file(dir.path_join(".godot/c.tscn"), "[node name=\"C\" type=\"HiddenMissingClass\"]\n");

	const ProjectCompatCheck::Result result = ProjectCompatCheck::check(dir);
	CHECK(_has_finding(result, ProjectCompatCheck::SEVERITY_WARNING, "ThisClassDoesNotExist"));
	CHECK_FALSE(_has_finding(result, ProjectCompatCheck::SEVERITY_WARNING, "HiddenMissingClass"));
	CHECK(result.scanned_text_resources == 2);
}

TEST_CASE("[ProjectCompatCheck] C# SDK version and texture .import files are reported as info") {
	const String dir = TestUtils::get_temp_path("compat_csharp_import");
	_write_file(dir.path_join("project.godot"), "config_version=5\n");
	_write_file(dir.path_join("Game.csproj"), "<Project Sdk=\"Godot.NET.Sdk/4.8.0\">\n</Project>\n");
	_write_file(dir.path_join("a.png.import"), "[remap]\n\nimporter=\"texture\"\ntype=\"CompressedTexture2D\"\n");
	_write_file(dir.path_join("b.png.import"), "[remap]\n\nimporter=\"texture\"\n\n[params]\n\nexport/lower_resolution=0\n");
	_write_file(dir.path_join("c.wav.import"), "[remap]\n\nimporter=\"wav\"\n");

	const ProjectCompatCheck::Result result = ProjectCompatCheck::check(dir);
	CHECK_FALSE(result.has_errors());
	CHECK(_has_finding(result, ProjectCompatCheck::SEVERITY_INFO, "Godot.NET.Sdk 4.8.0"));
	CHECK(_has_finding(result, ProjectCompatCheck::SEVERITY_INFO, "1 texture .import files"));
	CHECK(result.count(ProjectCompatCheck::SEVERITY_WARNING) == 0);

	// The SDK line of this version is not reported.
	_write_file(dir.path_join("Game.csproj"), vformat("<Project Sdk=\"Godot.NET.Sdk/%d.%d.0-dev\">\n</Project>\n", GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR));
	const ProjectCompatCheck::Result again = ProjectCompatCheck::check(dir);
	CHECK_FALSE(_has_finding(again, ProjectCompatCheck::SEVERITY_INFO, "Godot.NET.Sdk"));
}

#ifndef DISABLE_DEPRECATED
TEST_CASE("[ProjectCompatCheck] C# Parallel is reported where it is ambiguous with System.Threading.Tasks") {
	if (!ClassDB::class_exists("Parallel")) {
		return; // Built without the parallel module.
	}
	const String dir = TestUtils::get_temp_path("compat_csharp_parallel");
	_write_file(dir.path_join("project.godot"), "config_version=5\n");
	_write_file(dir.path_join("Game.csproj"), "<Project Sdk=\"Godot.NET.Sdk/4.9.0-dev\">\n</Project>\n");
	_write_file(dir.path_join("Ambiguous.cs"), "using System.Threading.Tasks;\nusing Godot;\nclass A { void F() { Parallel.For(0, 3, i => { }); } }\n");
	_write_file(dir.path_join("Qualified.cs"), "using System.Threading.Tasks;\nusing Godot;\nclass B { void F() { System.Threading.Tasks.Parallel.For(0, 3, i => { }); } }\n");
	_write_file(dir.path_join("Aliased.cs"), "using System.Threading.Tasks;\nusing Godot;\nusing Parallel = System.Threading.Tasks.Parallel;\nclass C { void F() { Parallel.For(0, 3, i => { }); } }\n");
	_write_file(dir.path_join("OnlyGodot.cs"), "using Godot;\nclass D { void F() { Parallel.collect(null, 3); } }\n");
	_write_file(dir.path_join("OnlyTasks.cs"), "using System.Threading.Tasks;\nclass E { void F() { Parallel.For(0, 3, i => { }); } }\n");

	const ProjectCompatCheck::Result result = ProjectCompatCheck::check(dir);
	CHECK(_has_finding(result, ProjectCompatCheck::SEVERITY_WARNING, "Ambiguous.cs"));
	CHECK_FALSE(_has_finding(result, ProjectCompatCheck::SEVERITY_WARNING, "Qualified.cs"));
	CHECK_FALSE(_has_finding(result, ProjectCompatCheck::SEVERITY_WARNING, "Aliased.cs"));
	CHECK_FALSE(_has_finding(result, ProjectCompatCheck::SEVERITY_WARNING, "OnlyGodot.cs"));
	CHECK_FALSE(_has_finding(result, ProjectCompatCheck::SEVERITY_WARNING, "OnlyTasks.cs"));

	// Implicit usings (System.Threading.Tasks) plus "using Godot;" are the same case.
	_write_file(dir.path_join("Game.csproj"), "<Project Sdk=\"Godot.NET.Sdk/4.9.0-dev\">\n<PropertyGroup><ImplicitUsings>enable</ImplicitUsings></PropertyGroup>\n</Project>\n");
	const ProjectCompatCheck::Result implicit_result = ProjectCompatCheck::check(dir);
	CHECK(_has_finding(implicit_result, ProjectCompatCheck::SEVERITY_WARNING, "Ambiguous.cs"));
	CHECK(_has_finding(implicit_result, ProjectCompatCheck::SEVERITY_WARNING, "OnlyGodot.cs"));
	CHECK_FALSE(_has_finding(implicit_result, ProjectCompatCheck::SEVERITY_WARNING, "Qualified.cs"));
}

TEST_CASE("[ProjectCompatCheck] Renamed Godot 3 classes get a hint with the new name") {
	CHECK(ProjectCompatCheck::get_renamed_class_hint("AudioStreamRandomPitch") == "AudioStreamRandomizer");
	CHECK(ProjectCompatCheck::get_renamed_class_hint("Node3D").is_empty());

	const String dir = TestUtils::get_temp_path("compat_renamed");
	_write_file(dir.path_join("project.godot"), "config_version=5\n");
	_write_file(dir.path_join("a.tres"), "[gd_resource type=\"AudioStreamRandomPitch\" format=3]\n");

	const ProjectCompatCheck::Result result = ProjectCompatCheck::check(dir);
	CHECK(_has_finding(result, ProjectCompatCheck::SEVERITY_WARNING, "AudioStreamRandomizer"));
}
#endif // DISABLE_DEPRECATED

} // namespace TestProjectCompatCheck

#endif // TOOLS_ENABLED
