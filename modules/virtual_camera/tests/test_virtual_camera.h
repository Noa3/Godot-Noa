/**************************************************************************/
/*  test_virtual_camera.h                                                 */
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

#include "../camera_blend.h"

#ifndef _3D_DISABLED
#include "../camera_brain_3d.h"
#include "../virtual_camera_3d.h"
#endif
#ifndef _2D_DISABLED
#include "../pixel_perfect_camera_2d.h"

#include "scene/2d/camera_2d.h"
#endif

#ifndef _3D_DISABLED
#include "scene/3d/camera_3d.h"
#endif
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

namespace TestVirtualCamera {

TEST_CASE("[VirtualCamera] blend curves and damping") {
	using namespace CameraBlendMath;
	CHECK(ease(0.0f, STYLE_LINEAR) == doctest::Approx(0.0));
	CHECK(ease(0.5f, STYLE_LINEAR) == doctest::Approx(0.5));
	CHECK(ease(0.5f, STYLE_EASE_IN) == doctest::Approx(0.25));
	CHECK(ease(0.5f, STYLE_EASE_OUT) == doctest::Approx(0.75));
	CHECK(ease(0.5f, STYLE_EASE_IN_OUT) == doctest::Approx(0.5));
	CHECK(ease(0.1f, STYLE_CUT) == doctest::Approx(1.0));
	CHECK(ease(2.0f, STYLE_LINEAR) == doctest::Approx(1.0));
	CHECK(damp_factor(0.0f, 0.016f) == doctest::Approx(1.0));
	// Frame-rate independent: two half steps equal one full step.
	const float one = damp_factor(0.5f, 0.2f);
	const float half = damp_factor(0.5f, 0.1f);
	CHECK(1.0f - (1.0f - half) * (1.0f - half) == doctest::Approx(one));
}

#ifndef _3D_DISABLED
struct CameraRig {
	Node3D *root = nullptr;
	Camera3D *camera = nullptr;
	CameraBrain3D *brain = nullptr;

	CameraRig() {
		root = memnew(Node3D);
		camera = memnew(Camera3D);
		camera->set_name("Camera");
		root->add_child(camera);
		brain = memnew(CameraBrain3D);
		camera->add_child(brain);
		SceneTree::get_singleton()->get_root()->add_child(root);
	}
	~CameraRig() {
		memdelete(root);
	}
	VirtualCamera3D *add_vcam(const String &p_name, int p_priority, const Vector3 &p_position) {
		VirtualCamera3D *vc = memnew(VirtualCamera3D);
		vc->set_name(p_name);
		vc->set_priority(p_priority);
		root->add_child(vc);
		vc->set_global_position(p_position);
		return vc;
	}
};

TEST_CASE("[SceneTree][VirtualCamera] the highest priority wins and cameras blend") {
	CameraRig rig;
	VirtualCamera3D *a = rig.add_vcam("A", 1, Vector3(0, 0, 0));
	VirtualCamera3D *b = rig.add_vcam("B", 5, Vector3(10, 0, 0));
	b->set_blend_time(1.0);
	b->set_blend_style(CameraBlendMath::STYLE_LINEAR);
	a->set_blend_time(1.0);
	a->set_blend_style(CameraBlendMath::STYLE_LINEAR);
	a->set_fov(40);
	b->set_fov(80);

	// First frame: no earlier picture, so the camera jumps to B.
	rig.brain->update(0.016);
	CHECK(rig.brain->get_active_camera() == b);
	CHECK(rig.camera->get_global_position().is_equal_approx(Vector3(10, 0, 0)));
	CHECK(rig.camera->get_fov() == doctest::Approx(80));
	CHECK_FALSE(rig.brain->is_blending());

	// A gets the higher priority: blend from where the camera is to A, halfway after half the time.
	a->set_priority(10);
	rig.brain->update(0.5);
	CHECK(rig.brain->get_active_camera() == a);
	CHECK(rig.brain->is_blending());
	CHECK(rig.camera->get_global_position().x == doctest::Approx(5.0).epsilon(0.02));
	CHECK(rig.camera->get_fov() == doctest::Approx(60).epsilon(0.02));
	rig.brain->update(0.6);
	CHECK_FALSE(rig.brain->is_blending());
	CHECK(rig.camera->get_global_position().is_equal_approx(Vector3(0, 0, 0)));
	CHECK(rig.camera->get_fov() == doctest::Approx(40));

	// An inactive camera is ignored; with equal priority the one activated last wins.
	a->set_active(false);
	rig.brain->update(2.0);
	CHECK(rig.brain->get_active_camera() == b);
	b->set_priority(10);
	a->set_active(true);
	rig.brain->update(2.0);
	CHECK(rig.brain->get_active_camera() == a);
}

TEST_CASE("[SceneTree][VirtualCamera] a cut has no blend") {
	CameraRig rig;
	VirtualCamera3D *a = rig.add_vcam("A", 1, Vector3(0, 0, 0));
	VirtualCamera3D *b = rig.add_vcam("B", 0, Vector3(4, 0, 0));
	rig.brain->update(0.016);
	CHECK(rig.brain->get_active_camera() == a);
	b->set_priority(2);
	b->set_blend_style(CameraBlendMath::STYLE_CUT);
	rig.brain->update(0.016);
	CHECK(rig.camera->get_global_position().is_equal_approx(Vector3(4, 0, 0)));
	CHECK_FALSE(rig.brain->is_blending());
}

TEST_CASE("[SceneTree][VirtualCamera] follow with damping") {
	CameraRig rig;
	Node3D *target = memnew(Node3D);
	target->set_name("Target");
	rig.root->add_child(target);
	VirtualCamera3D *vc = rig.add_vcam("V", 1, Vector3());
	vc->set_follow(NodePath("../Target"));
	vc->set_follow_offset(Vector3(0, 2, 5));
	vc->set_follow_damping(0.5);

	SceneTree::get_singleton()->process(0.016);
	CHECK(vc->get_global_position().is_equal_approx(Vector3(0, 2, 5)));
	target->set_global_position(Vector3(10, 0, 0));
	SceneTree::get_singleton()->process(0.1);
	// 1 - exp(-0.2) of the way after 0.1 s with a time constant of 0.5 s.
	CHECK(vc->get_global_position().x == doctest::Approx(10.0 * (1.0 - Math::exp(-0.2))).epsilon(0.01));
	for (int i = 0; i < 100; i++) {
		SceneTree::get_singleton()->process(0.1);
	}
	CHECK(vc->get_global_position().is_equal_approx(Vector3(10, 2, 5)));
	// The real camera got there too.
	CHECK(rig.camera->get_global_position().is_equal_approx(Vector3(10, 2, 5)));
}

TEST_CASE("[SceneTree][VirtualCamera] look at with a dead zone") {
	CameraRig rig;
	Node3D *target = memnew(Node3D);
	target->set_name("Target");
	rig.root->add_child(target);
	target->set_global_position(Vector3(0, 0, -10)); // Straight ahead of a camera at the origin.
	VirtualCamera3D *vc = rig.add_vcam("V", 1, Vector3());
	vc->set_look_at(NodePath("../Target"));
	vc->set_dead_zone(Vector2(10, 10));
	SceneTree::get_singleton()->process(0.016);

	const Vector3 forward_before = -vc->get_global_transform().basis.get_column(2);
	// 5 degrees to the right: inside the dead zone, the camera does not turn.
	target->set_global_position(Vector3(10 * Math::tan(Math::deg_to_rad(5.0)), 0, -10));
	SceneTree::get_singleton()->process(0.016);
	CHECK((-vc->get_global_transform().basis.get_column(2)).is_equal_approx(forward_before));

	// 20 degrees: the camera turns until the target is at the edge of the zone (10 degrees).
	target->set_global_position(Vector3(10 * Math::tan(Math::deg_to_rad(20.0)), 0, -10));
	SceneTree::get_singleton()->process(0.016);
	const Vector3 local = vc->get_global_transform().affine_inverse().xform(target->get_global_position());
	CHECK(Math::rad_to_deg(Math::atan2(local.x, -local.z)) == doctest::Approx(10.0).epsilon(0.02));

	// Without a dead zone the target is in the middle.
	vc->set_dead_zone(Vector2());
	SceneTree::get_singleton()->process(0.016);
	const Vector3 local2 = vc->get_global_transform().affine_inverse().xform(target->get_global_position());
	CHECK(Math::abs(local2.x) < 0.01);
}

TEST_CASE("[SceneTree][VirtualCamera] shake fades out") {
	CameraRig rig;
	VirtualCamera3D *vc = rig.add_vcam("V", 1, Vector3());
	CHECK_FALSE(vc->is_shaking());
	CHECK(vc->get_shake_transform().is_equal_approx(Transform3D()));
	vc->shake(2.0, 0.5);
	CHECK(vc->is_shaking());
	CHECK_FALSE(vc->get_shake_transform().is_equal_approx(Transform3D()));
	SceneTree::get_singleton()->process(0.3);
	CHECK(vc->is_shaking());
	// The camera is moved by the shake while it lasts.
	CHECK_FALSE(rig.camera->get_global_position().is_equal_approx(Vector3()));
	SceneTree::get_singleton()->process(0.3);
	CHECK_FALSE(vc->is_shaking());
	SceneTree::get_singleton()->process(0.016);
	CHECK(vc->get_shake_transform().is_equal_approx(Transform3D()));
	CHECK(rig.camera->get_global_position().is_equal_approx(Vector3()));
}

#endif // _3D_DISABLED

TEST_CASE("[PixelPerfect] integer zoom and pixel snapping") {
	using namespace CameraBlendMath;
	CHECK(integer_scale(Vector2(1920, 1080), Vector2i(320, 180)) == 6);
	CHECK(integer_scale(Vector2(1920, 1200), Vector2i(320, 180)) == 6);
	CHECK(integer_scale(Vector2(1000, 1000), Vector2i(320, 180)) == 3);
	CHECK(integer_scale(Vector2(100, 100), Vector2i(320, 180)) == 1); // Smaller than the reference: never below 1.
	CHECK(integer_scale(Vector2(640, 360), Vector2i(0, 0)) == 1);
	CHECK(snap_to_pixel(Vector2(10.3, -4.6), 1).is_equal_approx(Vector2(10, -5)));
	// At zoom 4 a screen pixel is a quarter of a world unit.
	CHECK(snap_to_pixel(Vector2(10.3, 0.12), 4).is_equal_approx(Vector2(10.25, 0.0)));
	CHECK(snap_to_pixel(Vector2(1.4, 2.6), 0).is_equal_approx(Vector2(1.4, 2.6)));
}

#ifndef _2D_DISABLED
TEST_CASE("[SceneTree][PixelPerfect] the camera is rounded without losing the real position") {
	Camera2D *cam = memnew(Camera2D);
	PixelPerfectCamera2D *pp = memnew(PixelPerfectCamera2D);
	cam->add_child(pp);
	SceneTree::get_singleton()->get_root()->add_child(cam);
	pp->set_reference_resolution(Vector2i(32, 18));

	const Size2 vp = cam->get_viewport()->get_visible_rect().size;
	const int expected = CameraBlendMath::integer_scale(vp, Vector2i(32, 18));
	cam->set_global_position(Vector2(10.3, 5.6));
	pp->update();
	CHECK(pp->get_effective_zoom() == doctest::Approx(expected));
	CHECK(cam->get_zoom().is_equal_approx(Vector2(expected, expected)));
	const Vector2 snapped = CameraBlendMath::snap_to_pixel(Vector2(10.3, 5.6), expected);
	CHECK(cam->get_global_position().is_equal_approx(snapped));
	// Nothing else moved it: the next update keeps the same unrounded value (no drift).
	pp->update();
	CHECK(cam->get_global_position().is_equal_approx(snapped));
	// Something moved the camera: the new position is the new unrounded one.
	cam->set_global_position(Vector2(20.1, 0.9));
	pp->update();
	CHECK(cam->get_global_position().is_equal_approx(CameraBlendMath::snap_to_pixel(Vector2(20.1, 0.9), expected)));
	// Off: the camera is left alone.
	pp->set_enabled(false);
	cam->set_global_position(Vector2(3.3, 3.3));
	pp->update();
	CHECK(cam->get_global_position().is_equal_approx(Vector2(3.3, 3.3)));
	// Without snapping only the zoom is applied.
	pp->set_enabled(true);
	pp->set_snap_position(false);
	pp->update();
	CHECK(cam->get_global_position().is_equal_approx(Vector2(3.3, 3.3)));
	memdelete(cam);
}
#endif // _2D_DISABLED

} // namespace TestVirtualCamera
