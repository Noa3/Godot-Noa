/**************************************************************************/
/*  test_navigation_mover_3d.h                                            */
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

#ifndef NAVIGATION_3D_DISABLED

#include "../navigation_mover_3d.h"

#include "scene/3d/node_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

namespace TestNavigationMover3D {

TEST_CASE("[NavigationMover3D] braking speed") {
	CHECK(NavigationMover3D::braking_speed(3.5, 8.0, 100.0) == doctest::Approx(3.5));
	CHECK(NavigationMover3D::braking_speed(3.5, 8.0, 0.0) == doctest::Approx(0.0));
	CHECK(NavigationMover3D::braking_speed(3.5, 8.0, -1.0) == doctest::Approx(0.0));
	// v^2 = 2 * a * d
	CHECK(NavigationMover3D::braking_speed(10.0, 8.0, 2.0) == doctest::Approx(Math::sqrt(32.0)));
	CHECK(NavigationMover3D::braking_speed(3.5, 0.0, 0.5) == doctest::Approx(3.5));
}

TEST_CASE("[NavigationMover3D] path length and stopping distance") {
	Vector<Vector3> path;
	path.push_back(Vector3(0, 0, 0));
	path.push_back(Vector3(3, 0, 0));
	path.push_back(Vector3(3, 0, 4));
	CHECK(NavigationMover3D::path_length_from(Vector3(0, 0, 0), path, 0, 0.0) == doctest::Approx(7.0));
	CHECK(NavigationMover3D::path_length_from(Vector3(1, 0, 0), path, 1, 0.0) == doctest::Approx(6.0));
	CHECK(NavigationMover3D::path_length_from(Vector3(3, 0, 1), path, 2, 0.0) == doctest::Approx(3.0));
	CHECK(NavigationMover3D::path_length_from(Vector3(0, 0, 0), path, 3, 0.0) == doctest::Approx(0.0));
	CHECK(NavigationMover3D::effective_stopping_distance(0.0) == doctest::Approx(0.05));
	CHECK(NavigationMover3D::effective_stopping_distance(2.0) == doctest::Approx(2.0));
}

TEST_CASE("[SceneTree][NavigationMover3D] properties and defaults") {
	Node3D *body = memnew(Node3D);
	NavigationMover3D *mover = memnew(NavigationMover3D);
	body->add_child(mover);
	SceneTree::get_singleton()->get_root()->add_child(body);

	CHECK(mover->get_speed() == doctest::Approx(3.5));
	CHECK(mover->get_acceleration() == doctest::Approx(8.0));
	CHECK(mover->get_auto_braking());
	CHECK_FALSE(mover->is_stopped());

	mover->set_speed(-4.0);
	CHECK(mover->get_speed() == doctest::Approx(0.0));
	// The speed also drives the avoidance limit.
	mover->set_speed(12.0);
	CHECK(mover->get_max_speed() == doctest::Approx(12.0));

	// The stopping distance drives the base class target distance.
	mover->set_stopping_distance(1.5);
	CHECK(mover->get_target_desired_distance() == doctest::Approx(1.5));
	mover->set_stopping_distance(0.0);
	CHECK(mover->get_target_desired_distance() == doctest::Approx(0.05));

	// Without a destination nothing is active and the parent is left alone.
	CHECK_FALSE(mover->has_path());
	CHECK(mover->get_remaining_distance() == doctest::Approx(0.0));
	CHECK(mover->get_current_velocity().is_zero_approx());

	CHECK(mover->set_destination(Vector3(5, 0, 5)));
	CHECK(mover->get_destination().is_equal_approx(Vector3(5, 0, 5)));

	mover->warp(Vector3(1, 2, 3));
	CHECK(body->get_global_position().is_equal_approx(Vector3(1, 2, 3)));

	memdelete(body);
}

TEST_CASE("[SceneTree][NavigationMover3D] set_destination needs a Node3D parent in the tree") {
	NavigationMover3D *mover = memnew(NavigationMover3D);
	CHECK_FALSE(mover->set_destination(Vector3(1, 0, 1)));
	memdelete(mover);
}

} // namespace TestNavigationMover3D

#endif // NAVIGATION_3D_DISABLED
