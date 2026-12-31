/**************************************************************************/
/*  test_project_checker_renderer.h                                       */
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
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestProjectCheckerRenderer {

static void _write(const String &p_root, const String &p_path, const String &p_text) {
	const String full = p_root.path_join(p_path);
	DirAccess::make_dir_recursive_absolute(full.get_base_dir());
	Ref<FileAccess> f = FileAccess::open(full, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string(p_text);
}

static String _fresh_root(const String &p_name) {
	const String root = TestUtils::get_temp_path(p_name);
	Ref<DirAccess> da = DirAccess::open(root);
	if (da.is_valid()) {
		da->erase_contents_recursive();
	}
	return root;
}

// "kind@path" for every finding of one check, so a test can ask whether something was reported.
static Vector<String> _findings(const Vector<ProjectChecker::Finding> &p_all, const String &p_check) {
	Vector<String> result;
	for (const ProjectChecker::Finding &f : p_all) {
		if (f.check == p_check) {
			result.push_back(f.path + ":" + itos(f.line) + ":" + String(ProjectChecker::severity_name(f.severity)) + ":" + f.title);
		}
	}
	return result;
}

static bool _has(const Vector<String> &p_list, const String &p_part) {
	for (const String &s : p_list) {
		if (s.contains(p_part)) {
			return true;
		}
	}
	return false;
}

TEST_CASE("[ProjectChecker][Renderer] DirectX 11 Compatibility export with features the renderer lacks") {
	const String root = _fresh_root("project_checker_dx11");
	_write(root, "project.godot", "config_version=5\n\n[rendering]\n\nraytracing/enabled=true\n");
	_write(root, "export_presets.cfg", "[preset.0]\n\nname=\"Windows PC\"\nplatform=\"Windows Desktop\"\nrunnable=true\n\n[preset.0.options]\n\nrendering/directx11_compatibility=true\n");
	_write(root, "world.tscn",
			"[gd_scene format=3]\n\n"
			"[sub_resource type=\"Environment\" id=\"Environment_a\"]\nssao_enabled = true\nglow_enabled = true\n\n"
			"[node name=\"World\" type=\"Node3D\"]\n\n"
			"[node name=\"Volume\" type=\"PostProcessVolume3D\" parent=\".\"]\n\n"
			"[node name=\"GI\" type=\"VoxelGI\" parent=\".\"]\n\n"
			"[node name=\"Tree\" type=\"BBMeshInstance\" parent=\".\"]\n");
	_write(root, "fx.gd", "extends CompositorEffect\n");
	_write(root, "note.gd", "extends Node\n# The RenderingDevice is not used here.\nvar text = \"RDShader\"\n");
	_write(root, "compute.gd", "extends Node\nfunc _ready():\n\tvar rd := RenderingServer.create_local_rendering_device()\n\tvar x: RenderingDevice = rd\n");

	ProjectChecker::Options options;
	options.root = root;
	const Vector<ProjectChecker::Finding> all = ProjectChecker::run(options);
	const Vector<String> found = _findings(all, "dx11_compat_missing");

	CHECK(_has(found, "res://project.godot:-1:warning:The Windows preset \"Windows PC\""));
	CHECK(_has(found, "ray tracing"));
	CHECK(_has(found, "res://world.tscn:3:warning")); // Environment with SSAO (line 3).
	CHECK(_has(found, "post-process volume"));
	CHECK(_has(found, "VoxelGI"));
	CHECK(_has(found, "res://fx.gd:1:warning"));
	CHECK(_has(found, "res://compute.gd:4:warning")); // RenderingDevice in code.
	CHECK_FALSE(_has(found, "res://note.gd")); // Only in a comment and a text.
	// Glow works in the Compatibility renderer: not reported for DirectX 11.
	CHECK_FALSE(_has(found, "glow"));
	// Fork features that were not tested are only an Info.
	CHECK(_has(found, "info:The Windows preset \"Windows PC\" uses DirectX 11 Compatibility, but it uses a fork feature that was not tested there (BBMeshInstance)"));

	SUBCASE("without the option nothing is said") {
		_write(root, "export_presets.cfg", "[preset.0]\n\nname=\"Windows PC\"\nplatform=\"Windows Desktop\"\n\n[preset.0.options]\n\nrendering/directx11_compatibility=false\n");
		CHECK(_findings(ProjectChecker::run(options), "dx11_compat_missing").is_empty());
	}

	SUBCASE("the option on another platform does not count") {
		_write(root, "export_presets.cfg", "[preset.0]\n\nname=\"Linux\"\nplatform=\"Linux\"\n\n[preset.0.options]\n\nrendering/directx11_compatibility=true\n");
		CHECK(_findings(ProjectChecker::run(options), "dx11_compat_missing").is_empty());
	}

	SUBCASE("the check can be switched off") {
		options.disabled_checks.insert("dx11_compat_missing");
		CHECK(_findings(ProjectChecker::run(options), "dx11_compat_missing").is_empty());
	}
}

TEST_CASE("[ProjectChecker][Renderer] Mobile renderer settings that leave the fast path") {
	const String root = _fresh_root("project_checker_mobile");
	_write(root, "project.godot", "config_version=5\n\n[rendering]\n\nrenderer/rendering_method=\"mobile\"\nanti_aliasing/quality/screen_space_aa=1\nscaling_3d/scale=0.75\n");
	_write(root, "world.tscn",
			"[gd_scene format=3]\n\n"
			"[sub_resource type=\"Environment\" id=\"Environment_a\"]\nglow_enabled = true\nbackground_mode = 3\n\n"
			"[sub_resource type=\"CameraAttributesPractical\" id=\"Cam_a\"]\ndof_blur_far_enabled = true\n\n"
			"[sub_resource type=\"StandardMaterial3D\" id=\"Mat_a\"]\nrefraction_enabled = true\nproximity_fade_enabled = true\n\n"
			"[sub_resource type=\"StandardMaterial3D\" id=\"Mat_b\"]\nrefraction_enabled = false\n\n"
			"[node name=\"World\" type=\"Node3D\"]\n\n"
			"[node name=\"Fog\" type=\"FogZone3D\" parent=\".\"]\n\n"
			"[node name=\"Fog2\" type=\"FogZone3D\" parent=\".\"]\n");
	_write(root, "glass.gdshader", "shader_type spatial;\nuniform sampler2D screen : hint_screen_texture;\nuniform sampler2D depth : hint_depth_texture;\nvoid fragment() {}\n");
	_write(root, "commented.gdshader", "shader_type spatial;\n// uniform sampler2D screen : hint_screen_texture;\n/* uniform sampler2D depth : hint_depth_texture; */\nvoid fragment() {}\n");
	_write(root, "ui.gdshader", "shader_type canvas_item;\nuniform sampler2D screen : hint_screen_texture;\nvoid fragment() {}\n");

	ProjectChecker::Options options;
	options.root = root;
	const Vector<ProjectChecker::Finding> all = ProjectChecker::run(options);
	const Vector<String> found = _findings(all, "mobile_leaves_tile");

	CHECK(_has(found, "res://project.godot:-1:info:The Mobile renderer leaves its fast path: FXAA or SMAA"));
	CHECK(_has(found, "3D scaling"));
	CHECK(_has(found, "glow"));
	CHECK(_has(found, "Canvas background"));
	CHECK(_has(found, "depth of field"));
	CHECK(_has(found, "refraction"));
	CHECK(_has(found, "proximity fade"));
	CHECK(_has(found, "res://glass.gdshader"));
	CHECK(_has(found, "hint_depth_texture"));
	CHECK_FALSE(_has(found, "res://commented.gdshader"));
	CHECK_FALSE(_has(found, "res://ui.gdshader")); // 2D shaders are not part of the 3D picture.
	// Two fog zones in one scene are one finding.
	int fog = 0;
	for (const String &s : found) {
		if (s.contains("FogZone3D")) {
			fog++;
		}
	}
	CHECK(fog == 1);
	for (const ProjectChecker::Finding &f : all) {
		if (f.check == "mobile_leaves_tile") {
			CHECK(f.severity == ProjectChecker::SEVERITY_INFO);
		}
	}

	SUBCASE("a Forward+ project only counts when a phone preset exists") {
		_write(root, "project.godot", "config_version=5\n\n[rendering]\n\nscaling_3d/scale=0.75\n");
		CHECK(_findings(ProjectChecker::run(options), "mobile_leaves_tile").is_empty());
		_write(root, "export_presets.cfg", "[preset.0]\n\nname=\"Phone\"\nplatform=\"Android\"\n\n[preset.0.options]\n\n");
		CHECK(_has(_findings(ProjectChecker::run(options), "mobile_leaves_tile"), "3D scaling"));
		// ... unless the phone build uses another renderer.
		_write(root, "project.godot", "config_version=5\n\n[rendering]\n\nrenderer/rendering_method.mobile=\"gl_compatibility\"\nscaling_3d/scale=0.75\n");
		CHECK(_findings(ProjectChecker::run(options), "mobile_leaves_tile").is_empty());
	}

	SUBCASE("a project that uses the Compatibility renderer is not asked") {
		_write(root, "project.godot", "config_version=5\n\n[rendering]\n\nrenderer/rendering_method=\"gl_compatibility\"\nscaling_3d/scale=0.75\n");
		CHECK(_findings(ProjectChecker::run(options), "mobile_leaves_tile").is_empty());
	}
}

TEST_CASE("[ProjectChecker][LargeWorld] a mention in a comment or text does not silence the check") {
#ifdef REAL_T_IS_DOUBLE
	return;
#else
	if (!ClassDB::class_exists("FloatingOrigin")) {
		return;
	}
	const String root = _fresh_root("project_checker_world_comment");
	_write(root, "project.godot", "config_version=5\n");
	_write(root, "far.tscn", "[gd_scene format=3]\n\n[node name=\"World\" type=\"Node3D\"]\nposition = Vector3(90000, 0, 0)\n");
	_write(root, "main.gd", "extends Node3D\n# TODO: add a FloatingOrigin here\nvar note = \"WorldPosition later\"\n");

	ProjectChecker::Options options;
	options.root = root;
	CHECK(_has(_findings(ProjectChecker::run(options), "large_world_origin"), "res://far.tscn"));

	_write(root, "main.gd", "extends Node3D\nfunc _ready():\n\tadd_child(FloatingOrigin.new())\n");
	CHECK(_findings(ProjectChecker::run(options), "large_world_origin").is_empty());
#endif
}

} //namespace TestProjectCheckerRenderer

#endif // TOOLS_ENABLED
