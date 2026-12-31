/**************************************************************************/
/*  test_post_process.h                                                   */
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

#include "../post_process.h"
#include "../post_process_overrides.h"
#include "../post_process_profile.h"
#include "../post_process_shader_effect.h"
#include "../post_process_volume.h"

#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

namespace TestPostProcess {

static Ref<PostProcessProfile> make_vignette_profile(float p_intensity, const Color &p_color) {
	Ref<PostProcessVignette> vignette;
	vignette.instantiate();
	vignette->set_intensity(p_intensity);
	vignette->set_color(p_color);
	Ref<PostProcessProfile> profile;
	profile.instantiate();
	profile->add_override(vignette);
	return profile;
}

TEST_CASE("[PostProcessProfile] neutral profile has every effect at intensity 0") {
	Ref<PostProcessProfile> profile;
	profile.instantiate();
	profile->reset_to_neutral();

	Ref<PostProcessVignette> vignette = profile->get_override("PostProcessVignette");
	REQUIRE(vignette.is_valid());
	CHECK(vignette->get_intensity() == 0.0f);
	CHECK(vignette->get_smoothness() == doctest::Approx(0.4f));
	CHECK(profile->get_override("PostProcessChromaticAberration").is_valid());
	CHECK(profile->get_override("PostProcessFilmGrain").is_valid());

	Ref<PostProcessLocalExposure> exposure = profile->get_override("PostProcessLocalExposure");
	REQUIRE(exposure.is_valid());
	CHECK(exposure->get_intensity() == 0.0f);
	CHECK(exposure->get_shadows() == doctest::Approx(0.3f));
}

TEST_CASE("[PostProcessLocalExposure] values are limited and blended by the weight") {
	Ref<PostProcessLocalExposure> exposure;
	exposure.instantiate();
	CHECK(exposure->get_intensity() == doctest::Approx(1.0f));
	exposure->set_shadows(4.0f);
	exposure->set_max_stops(-1.0f);
	exposure->set_blur_radius(0.0f);
	CHECK(exposure->get_shadows() == doctest::Approx(1.0f));
	CHECK(exposure->get_max_stops() == doctest::Approx(0.0f));
	CHECK(exposure->get_blur_radius() == doctest::Approx(0.02f));

	exposure->set_shadows(0.8f);
	Ref<PostProcessProfile> source;
	source.instantiate();
	source->add_override(exposure);
	Ref<PostProcessProfile> result;
	result.instantiate();
	result->reset_to_neutral();
	result->blend_towards(source, 0.5f);
	Ref<PostProcessLocalExposure> out = result->get_override("PostProcessLocalExposure");
	CHECK(out->get_intensity() == doctest::Approx(0.5f));
	CHECK(out->get_shadows() == doctest::Approx(0.55f));
}

TEST_CASE("[PostProcessProfile] blending moves values by the weight") {
	Ref<PostProcessProfile> result;
	result.instantiate();
	result->reset_to_neutral();

	result->blend_towards(make_vignette_profile(0.8f, Color(1, 0, 0)), 0.5f);

	Ref<PostProcessVignette> vignette = result->get_override("PostProcessVignette");
	CHECK(vignette->get_intensity() == doctest::Approx(0.4f));
	CHECK(vignette->get_color().is_equal_approx(Color(0.5f, 0, 0)));
}

TEST_CASE("[PostProcessProfile] inactive overrides are skipped") {
	Ref<PostProcessProfile> source = make_vignette_profile(1.0f, Color(0, 0, 0));
	Ref<PostProcessVignette> vignette = source->get_override("PostProcessVignette");
	vignette->set_active(false);

	Ref<PostProcessProfile> result;
	result.instantiate();
	result->reset_to_neutral();
	result->blend_towards(source, 1.0f);

	Ref<PostProcessVignette> out = result->get_override("PostProcessVignette");
	CHECK(out->get_intensity() == 0.0f);
}

TEST_CASE("[SceneTree][PostProcessVolume3D] influence fades over the blend distance") {
	PostProcessVolume3D *volume = memnew(PostProcessVolume3D);
	volume->set_global(false);
	volume->set_size(Vector3(10, 10, 10));
	volume->set_blend_distance(4.0f);
	volume->set_weight(0.5f);
	SceneTree::get_singleton()->get_root()->add_child(volume);
	volume->set_global_position(Vector3(100, 0, 0));

	CHECK(volume->get_influence_at(Vector3(100, 0, 0)) == doctest::Approx(0.5f));
	CHECK(volume->get_influence_at(Vector3(104.9f, 0, 0)) == doctest::Approx(0.5f));
	CHECK(volume->get_influence_at(Vector3(107, 0, 0)) == doctest::Approx(0.25f));
	CHECK(volume->get_influence_at(Vector3(109.5f, 0, 0)) == doctest::Approx(0.0f));

	memdelete(volume);
}

TEST_CASE("[SceneTree][PostProcess] higher priority wins where volumes overlap") {
	PostProcessVolume3D *low = memnew(PostProcessVolume3D);
	low->set_priority(0);
	low->set_profile(make_vignette_profile(0.2f, Color(0, 0, 1)));
	PostProcessVolume3D *high = memnew(PostProcessVolume3D);
	high->set_priority(5);
	high->set_profile(make_vignette_profile(0.9f, Color(1, 0, 0)));
	// Added in the "wrong" order on purpose.
	SceneTree::get_singleton()->get_root()->add_child(high);
	SceneTree::get_singleton()->get_root()->add_child(low);

	Ref<PostProcessProfile> blended = PostProcess::get_singleton()->get_blended_profile(Vector3());
	Ref<PostProcessVignette> vignette = blended->get_override("PostProcessVignette");
	REQUIRE(vignette.is_valid());
	CHECK(vignette->get_intensity() == doctest::Approx(0.9f));
	CHECK(vignette->get_color().is_equal_approx(Color(1, 0, 0)));

	memdelete(low);
	memdelete(high);
}

TEST_CASE("[PostProcessProfile] blend_values mixes numbers and colors and steps for the rest") {
	CHECK(float(PostProcessProfile::blend_values(1.0f, 3.0f, 0.25f)) == doctest::Approx(1.5f));
	CHECK(Color(PostProcessProfile::blend_values(Color(0, 0, 0), Color(1, 1, 1), 0.5f)).is_equal_approx(Color(0.5f, 0.5f, 0.5f)));
	CHECK(Vector3(PostProcessProfile::blend_values(Vector3(0, 0, 0), Vector3(2, 4, 6), 0.5f)).is_equal_approx(Vector3(1, 2, 3)));
	CHECK(String(PostProcessProfile::blend_values(String("a"), String("b"), 0.4f)) == "a");
	CHECK(String(PostProcessProfile::blend_values(String("a"), String("b"), 0.5f)) == "b");
	CHECK(int(PostProcessProfile::blend_values(1.0f, 2, 0.9f)) == 2); // Different types: no mixing.
}

TEST_CASE("[PostProcessMotionBlur] defaults, limits and blending") {
	Ref<PostProcessMotionBlur> blur;
	blur.instantiate();
	CHECK(blur->get_intensity() == doctest::Approx(1.0f));
	CHECK(blur->get_shutter_angle() == doctest::Approx(180.0f));
	CHECK(blur->get_max_blur_length() == doctest::Approx(0.05f));
	CHECK(blur->get_quality() == PostProcessMotionBlur::QUALITY_AUTOMATIC);
	CHECK(blur->is_camera_motion());
	CHECK(blur->is_object_motion());

	blur->set_shutter_angle(900.0f);
	CHECK(blur->get_shutter_angle() == doctest::Approx(360.0f));
	blur->set_shutter_angle(-3.0f);
	CHECK(blur->get_shutter_angle() == doctest::Approx(0.0f));
	blur->set_max_blur_length(5.0f);
	CHECK(blur->get_max_blur_length() == doctest::Approx(0.2f));
	blur->set_max_blur_length(0.0f);
	CHECK(blur->get_max_blur_length() == doctest::Approx(0.005f));

	// A neutral profile has the effect, switched off (intensity 0), with the defaults.
	Ref<PostProcessProfile> neutral;
	neutral.instantiate();
	neutral->reset_to_neutral();
	Ref<PostProcessMotionBlur> off = neutral->get_override("PostProcessMotionBlur");
	REQUIRE(off.is_valid());
	CHECK(off->get_intensity() == 0.0f);
	CHECK(off->get_shutter_angle() == doctest::Approx(180.0f));

	// Partly inside a volume with a longer shutter: numbers are mixed, the switches step at half the weight.
	Ref<PostProcessMotionBlur> strong;
	strong.instantiate();
	strong->set_shutter_angle(360.0f);
	strong->set_object_motion(false);
	Ref<PostProcessProfile> source;
	source.instantiate();
	source->add_override(strong);
	neutral->blend_towards(source, 0.4f);
	CHECK(off->get_intensity() == doctest::Approx(0.4f));
	CHECK(off->get_shutter_angle() == doctest::Approx(252.0f));
	CHECK(off->is_object_motion()); // Below half the weight the switch stays as it was ...
	neutral->blend_towards(source, 1.0f);
	CHECK_FALSE(off->is_object_motion()); // ... and at the full weight it follows.
}

TEST_CASE("[PostProcessProfile] shader effects are not part of the neutral profile") {
	Ref<PostProcessProfile> profile;
	profile.instantiate();
	profile->reset_to_neutral();
	CHECK(profile->get_override("PostProcessShaderEffect").is_null());
}

TEST_CASE("[PostProcess] post_process shaders are recognized by Shader") {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code("shader_type post_process;\nvoid process() { COLOR.rgb = vec3(1.0) - COLOR.rgb; }\n");
	CHECK(shader->get_mode() == Shader::MODE_POST_PROCESS);

	Ref<Shader> other;
	other.instantiate();
	other->set_code("shader_type spatial;\nvoid fragment() {}\n");
	CHECK(other->get_mode() == Shader::MODE_SPATIAL);
}

TEST_CASE("[PostProcess] the template shader of an effect is a post_process shader") {
	Ref<Shader> shader = PostProcessShaderEffect::create_template_shader();
	REQUIRE(shader.is_valid());
	CHECK(shader->get_mode() == Shader::MODE_POST_PROCESS);
}

} // namespace TestPostProcess
