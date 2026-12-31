/**************************************************************************/
/*  test_unity_volume.h                                                   */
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

#include "../unity_import_report.h"
#include "../unity_volume_converter.h"

#include "core/io/file_access.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/resources/environment.h"
#include "tests/test_macros.h"

namespace TestUnityVolume {

static const char *DEPTH_OF_FIELD_GUID = "c01700fd266d6914ababb731e09af2eb";
static String write_profile(const String &p_parameters, const String &p_guid = "ccf1aba9553839d41ae37dd52e9ebcce") {
	const String path = OS::get_singleton()->get_cache_path().path_join("test_unity_volume.asset");
	Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &11400000\nMonoBehaviour:\n  m_Script: {fileID: 11500000, guid: " + p_guid + ", type: 3}\n" + p_parameters);
	return path;
}

TEST_CASE("[UnityVolume] Motion Blur becomes a PostProcessMotionBlur") {
	if (!ClassDB::class_exists("PostProcessProfile") || !ClassDB::class_exists("PostProcessMotionBlur")) {
		return; // Built without the post_process module: nothing to convert to.
	}
	Ref<Environment> env;
	env.instantiate();
	Ref<CameraAttributesPractical> attributes;
	Ref<Resource> post;

	const String path = write_profile(
			"  mode:\n    m_OverrideState: 1\n    m_Value: 1\n"
			"  quality:\n    m_OverrideState: 1\n    m_Value: 2\n"
			"  intensity:\n    m_OverrideState: 1\n    m_Value: 0.6\n"
			"  clamp:\n    m_OverrideState: 1\n    m_Value: 0.1\n");
	CHECK(UnityVolumeConverter::apply_profile(path, env, attributes, post) == 1);
	REQUIRE(post.is_valid());
	Ref<Resource> blur = post->call("get_override", "PostProcessMotionBlur");
	REQUIRE(blur.is_valid());
	CHECK(double(blur->get("intensity")) == doctest::Approx(0.6));
	CHECK(double(blur->get("shutter_angle")) == doctest::Approx(360.0));
	CHECK(double(blur->get("max_blur_length")) == doctest::Approx(0.1));
	CHECK(int(blur->get("quality")) == 3); // High.
	CHECK(bool(blur->get("object_motion")));

	// Not overridden: Unity's defaults are "Camera Only", low quality and a clamp of 0.05.
	Ref<Resource> post_defaults;
	const String defaults_path = write_profile("  intensity:\n    m_OverrideState: 1\n    m_Value: 1\n");
	CHECK(UnityVolumeConverter::apply_profile(defaults_path, env, attributes, post_defaults) == 1);
	REQUIRE(post_defaults.is_valid());
	Ref<Resource> defaults = post_defaults->call("get_override", "PostProcessMotionBlur");
	REQUIRE(defaults.is_valid());
	CHECK_FALSE(bool(defaults->get("object_motion")));
	CHECK(int(defaults->get("quality")) == 1);
	CHECK(double(defaults->get("max_blur_length")) == doctest::Approx(0.05));

	// Intensity 0 (Unity's default) is no motion blur at all.
	Ref<Resource> post_off;
	const String off_path = write_profile("  intensity:\n    m_OverrideState: 1\n    m_Value: 0\n");
	CHECK(UnityVolumeConverter::apply_profile(off_path, env, attributes, post_off) == 0);
	CHECK(post_off.is_null());
}

TEST_CASE("[UnityVolume] Depth Of Field becomes a PostProcessDepthOfField") {
	if (!ClassDB::class_exists("PostProcessProfile") || !ClassDB::class_exists("PostProcessDepthOfField")) {
		return; // Built without the post_process module: the far blur of the camera attributes is used instead.
	}
	Ref<Environment> env;
	env.instantiate();
	Ref<CameraAttributesPractical> attributes;

	// Bokeh: a real lens.
	Ref<Resource> post;
	const String bokeh = write_profile(
			"  mode:\n    m_OverrideState: 1\n    m_Value: 2\n"
			"  focusDistance:\n    m_OverrideState: 1\n    m_Value: 4.5\n"
			"  focalLength:\n    m_OverrideState: 1\n    m_Value: 85\n"
			"  aperture:\n    m_OverrideState: 1\n    m_Value: 1.8\n",
			DEPTH_OF_FIELD_GUID);
	CHECK(UnityVolumeConverter::apply_profile(bokeh, env, attributes, post) == 1);
	REQUIRE(post.is_valid());
	Ref<Resource> dof = post->call("get_override", "PostProcessDepthOfField");
	REQUIRE(dof.is_valid());
	CHECK(int(dof->get("mode")) == 0);
	CHECK(double(dof->get("focus_distance")) == doctest::Approx(4.5));
	CHECK(double(dof->get("focal_length")) == doctest::Approx(85.0));
	CHECK(double(dof->get("aperture")) == doctest::Approx(1.8));
	CHECK(attributes.is_null()); // The camera attributes stay untouched.

	// Gaussian: far blur between two distances.
	Ref<Resource> post_gaussian;
	const String gaussian = write_profile(
			"  mode:\n    m_OverrideState: 1\n    m_Value: 1\n"
			"  gaussianStart:\n    m_OverrideState: 1\n    m_Value: 12\n"
			"  gaussianEnd:\n    m_OverrideState: 1\n    m_Value: 40\n"
			"  gaussianMaxRadius:\n    m_OverrideState: 1\n    m_Value: 2\n",
			DEPTH_OF_FIELD_GUID);
	CHECK(UnityVolumeConverter::apply_profile(gaussian, env, attributes, post_gaussian) == 1);
	REQUIRE(post_gaussian.is_valid());
	Ref<Resource> range = post_gaussian->call("get_override", "PostProcessDepthOfField");
	REQUIRE(range.is_valid());
	CHECK(int(range->get("mode")) == 1);
	CHECK(bool(range->get("far_enabled")));
	CHECK_FALSE(bool(range->get("near_enabled")));
	CHECK(double(range->get("far_distance")) == doctest::Approx(12.0));
	CHECK(double(range->get("far_transition")) == doctest::Approx(28.0));
	CHECK(double(range->get("blur_amount")) == doctest::Approx(0.2));

	// Mode "None" (the default) is no depth of field at all.
	Ref<Resource> post_off;
	const String off = write_profile("  mode:\n    m_OverrideState: 1\n    m_Value: 0\n", DEPTH_OF_FIELD_GUID);
	CHECK(UnityVolumeConverter::apply_profile(off, env, attributes, post_off) == 0);
	CHECK(post_off.is_null());
}

} // namespace TestUnityVolume
