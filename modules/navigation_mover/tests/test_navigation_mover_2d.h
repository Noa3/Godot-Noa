/**************************************************************************/
/*  test_navigation_mover_2d.h                                            */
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

#ifndef NAVIGATION_2D_DISABLED

#include "../navigation_mover_2d.h"
#include "../navigation_mover_math.h"

#include "scene/2d/node_2d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

namespace TestNavigationMover2D {

TEST_CASE("[NavigationMover2D] path length") {
	Vector<Vector2> path;
	path.push_back(Vector2(0, 0));
	path.push_back(Vector2(30, 0));
	path.push_back(Vector2(30, 40));
	CHECK(NavigationMover2D::path_length_from(Vector2(0, 0), path, 0) == doctest::Approx(70.0));
	CHECK(NavigationMover2D::path_length_from(Vector2(10, 0), path, 1) == doctest::Approx(60.0));
	CHECK(NavigationMover2D::path_length_from(Vector2(0, 0), path, 3) == doctest::Approx(0.0));
	CHECK(NavigationMoverMath::effective_stopping_distance(0.0, 1.0) == doctest::Approx(1.0));
	CHECK(NavigationMoverMath::effective_stopping_distance(5.0, 1.0) == doctest::Approx(5.0));
}

TEST_CASE("[SceneTree][NavigationMover2D] properties and defaults") {
	Node2D *body = memnew(Node2D);
	NavigationMover2D *mover = memnew(NavigationMover2D);
	body->add_child(mover);
	SceneTree::get_singleton()->get_root()->add_child(body);

	CHECK(mover->get_speed() == doctest::Approx(200.0));
	CHECK_FALSE(mover->get_update_rotation());
	CHECK_FALSE(mover->is_stopped());

	// The speed also drives the avoidance limit, the stopping distance the base class target distance.
	mover->set_speed(350.0);
	CHECK(mover->get_max_speed() == doctest::Approx(350.0));
	mover->set_stopping_distance(12.0);
	CHECK(mover->get_target_desired_distance() == doctest::Approx(12.0));
	mover->set_stopping_distance(0.0);
	CHECK(mover->get_target_desired_distance() == doctest::Approx(1.0));

	CHECK_FALSE(mover->has_path());
	CHECK(mover->get_remaining_distance() == doctest::Approx(0.0));
	CHECK(mover->set_destination(Vector2(500, 500)));

	mover->warp(Vector2(10, 20));
	CHECK(body->get_global_position().is_equal_approx(Vector2(10, 20)));

	memdelete(body);
}

} // namespace TestNavigationMover2D

#endif // NAVIGATION_2D_DISABLED
