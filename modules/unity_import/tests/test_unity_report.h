/**************************************************************************/
/*  test_unity_report.h                                                   */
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

#include "../resource_importer_unity.h"
#include "../unity_import_report.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "tests/test_macros.h"

namespace TestUnityReport {

TEST_CASE("[UnityImportReport] the report file is only rewritten when its text changes") {
	const String path = "user://unity_report_test.md";
	DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(path));
	CHECK(UnityImportReport::write_if_changed(path, "one\n"));
	const uint64_t stamp = FileAccess::get_modified_time(path);
	CHECK_FALSE(UnityImportReport::write_if_changed(path, "one\n"));
	CHECK(FileAccess::get_modified_time(path) == stamp);
	CHECK(UnityImportReport::write_if_changed(path, "two\n"));
	CHECK(FileAccess::get_file_as_string(path) == "two\n");
	DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(path));
}

TEST_CASE("[UnityImportReport] ordinary projects are left alone") {
	ProjectSettings *ps = ProjectSettings::get_singleton();
	REQUIRE_FALSE(ps->has_setting("unity_import/source_unity_version"));
	CHECK_FALSE(UnityImportReport::is_active());
	// The importers claim no file extension in a project that does not come from Unity.
	Ref<ResourceImporterUnityScene> scene;
	scene.instantiate();
	Ref<ResourceImporterUnityMaterial> material;
	material.instantiate();
	Ref<ResourceImporterUnityAsset> asset;
	asset.instantiate();
	List<String> ext;
	scene->get_recognized_extensions(&ext);
	material->get_recognized_extensions(&ext);
	asset->get_recognized_extensions(&ext);
	CHECK(ext.is_empty());

	ps->set_setting("unity_import/source_unity_version", "6000.0.1f1");
	CHECK(UnityImportReport::is_active());
	scene->get_recognized_extensions(&ext);
	CHECK(ext.size() == 2);
	ps->set_setting("unity_import/source_unity_version", Variant());
	ps->clear("unity_import/source_unity_version");
	CHECK_FALSE(UnityImportReport::is_active());
}

TEST_CASE("[UnityImportReport] converted components are listed with their node class and do not count as losses") {
	UnityImportReport::reset_for_tests();
	UnityImportReport::begin_file("res://A.unity");
	UnityImportReport::count("converted:Mesh -> MeshInstance3D", 3);
	UnityImportReport::end_file();
	UnityImportReport::begin_file("res://B.unity");
	UnityImportReport::count("converted:Mesh -> MeshInstance3D");
	UnityImportReport::count("component:Terrain");
	UnityImportReport::end_file();
	const String md = UnityImportReport::build_markdown(true);
	CHECK(md.contains("1 files had something that was not taken over"));
	CHECK(md.contains("Unity components and the Godot node class they became"));
	CHECK(md.contains("| 4 | 2 | Mesh -> MeshInstance3D |"));
	UnityImportReport::reset_for_tests();
}

} // namespace TestUnityReport
