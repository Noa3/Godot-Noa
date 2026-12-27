/**************************************************************************/
/*  test_project_checker_world.h                                          */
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

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/class_db.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestProjectCheckerWorld {

static void _write(const String &p_root, const String &p_path, const String &p_text) {
	const String full = p_root.path_join(p_path);
	DirAccess::make_dir_recursive_absolute(full.get_base_dir());
	Ref<FileAccess> f = FileAccess::open(full, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string(p_text);
}

static const ProjectChecker::Finding *_find(const Vector<ProjectChecker::Finding> &p_all, const String &p_path) {
	for (const ProjectChecker::Finding &f : p_all) {
		if (f.check == "large_world_origin" && f.path == p_path) {
			return &f;
		}
	}
	return nullptr;
}

static String _scene(const String &p_nodes) {
	return "[gd_scene format=3]\n\n" + p_nodes;
}

TEST_CASE("[ProjectChecker][LargeWorld] scenes with content far from the origin") {
#ifdef REAL_T_IS_DOUBLE
	return;
#else
	if (!ClassDB::class_exists("FloatingOrigin")) {
		return;
	}
	const String root = TestUtils::get_temp_path("project_checker_world");
	Ref<DirAccess> da = DirAccess::open(root);
	if (da.is_valid()) {
		da->erase_contents_recursive();
	}
	_write(root, "project.godot", "config_version=5\n");

	_write(root, "far.tscn", _scene("[node name=\"World\" type=\"Node3D\"]\n\n[node name=\"Ship\" type=\"MeshInstance3D\" parent=\".\"]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 40000, 10, -300)\n"));
	_write(root, "medium.tscn", _scene("[node name=\"World\" type=\"Node3D\"]\n\n[node name=\"Base\" type=\"Node3D\" parent=\".\"]\nposition = Vector3(0, 0, 12000)\n"));
	_write(root, "near.tscn", _scene("[node name=\"World\" type=\"Node3D\"]\n\n[node name=\"Hut\" type=\"Node3D\" parent=\".\"]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 3000, 0, 0)\n"));
	// The position comes from a parent that is far away, the child itself sits at its parent's origin.
	_write(root, "nested.tscn", _scene("[node name=\"World\" type=\"Node3D\"]\n\n[node name=\"Region\" type=\"Node3D\" parent=\".\"]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 25000, 0, 0)\n\n[node name=\"Town\" type=\"Node3D\" parent=\"Region\"]\nposition = Vector3(100, 0, 0)\n"));
	// A light far away does not count: only its direction matters.
	_write(root, "sun.tscn", _scene("[node name=\"World\" type=\"Node3D\"]\n\n[node name=\"Sun\" type=\"DirectionalLight3D\" parent=\".\"]\ntransform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 90000, 0, 0)\n"));
	// Already has the node.
	_write(root, "handled.tscn", _scene("[node name=\"World\" type=\"Node3D\"]\n\n[node name=\"Origin\" type=\"FloatingOrigin\" parent=\".\"]\n\n[node name=\"Ship\" type=\"Node3D\" parent=\".\"]\nposition = Vector3(90000, 0, 0)\n"));
	// A scene that a scene with a FloatingOrigin instances is covered, and so is what that one instances.
	_write(root, "level.tscn", "[gd_scene format=3]\n\n[ext_resource type=\"PackedScene\" path=\"res://region.tscn\" id=\"1_a\"]\n\n[node name=\"Level\" type=\"Node3D\"]\n\n[node name=\"Origin\" type=\"FloatingOrigin\" parent=\".\"]\n\n[node name=\"Region\" parent=\".\" instance=ExtResource(\"1_a\")]\n");
	_write(root, "region.tscn", "[gd_scene format=3]\n\n[ext_resource type=\"PackedScene\" path=\"res://district.tscn\" id=\"1_b\"]\n\n[node name=\"Region\" type=\"Node3D\"]\nposition = Vector3(50000, 0, 0)\n\n[node name=\"District\" parent=\".\" instance=ExtResource(\"1_b\")]\n");
	_write(root, "district.tscn", _scene("[node name=\"District\" type=\"Node3D\"]\nposition = Vector3(70000, 0, 0)\n"));

	ProjectChecker::Options options;
	options.root = root;
	const Vector<ProjectChecker::Finding> all = ProjectChecker::run(options);

	const ProjectChecker::Finding *far = _find(all, "res://far.tscn");
	REQUIRE(far != nullptr);
	CHECK(far->severity == ProjectChecker::SEVERITY_WARNING);
	CHECK(far->line == 5);
	CHECK(far->title.contains("Ship"));
	CHECK(far->title.contains("40.0 km"));
	CHECK(far->explanation.contains("FloatingOrigin"));

	const ProjectChecker::Finding *medium = _find(all, "res://medium.tscn");
	REQUIRE(medium != nullptr);
	CHECK(medium->severity == ProjectChecker::SEVERITY_INFO);

	CHECK(_find(all, "res://near.tscn") == nullptr);
	CHECK(_find(all, "res://sun.tscn") == nullptr);
	CHECK(_find(all, "res://handled.tscn") == nullptr);
	CHECK(_find(all, "res://level.tscn") == nullptr);
	CHECK(_find(all, "res://region.tscn") == nullptr);
	CHECK(_find(all, "res://district.tscn") == nullptr);

	const ProjectChecker::Finding *nested = _find(all, "res://nested.tscn");
	REQUIRE(nested != nullptr);
	CHECK(nested->severity == ProjectChecker::SEVERITY_WARNING);
	CHECK(nested->title.contains("Town")); // 25 km plus 100 m is farther than the region itself.

	SUBCASE("a script that uses FloatingOrigin silences the check for the project") {
		_write(root, "main.gd", "extends Node3D\nfunc _ready():\n\tadd_child(FloatingOrigin.new())\n");
		CHECK(_find(ProjectChecker::run(options), "res://far.tscn") == nullptr);
	}

	SUBCASE("the check can be switched off") {
		options.disabled_checks.insert("large_world_origin");
		CHECK(_find(ProjectChecker::run(options), "res://far.tscn") == nullptr);
	}
#endif
}

} //namespace TestProjectCheckerWorld

#endif // TOOLS_ENABLED
