/**************************************************************************/
/*  test_mathf.h                                                          */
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

#include "../mathf.h"

#include "tests/test_macros.h"

namespace TestMathf {

TEST_CASE("[Mathf] repeat and delta_angle") {
	CHECK(Mathf::repeat(5.5, 2) == doctest::Approx(1.5));
	CHECK(Mathf::repeat(-0.5, 2) == doctest::Approx(1.5));
	CHECK(Mathf::delta_angle(350, 10) == doctest::Approx(20));
	CHECK(Mathf::delta_angle(10, 350) == doctest::Approx(-20));
	CHECK(Mathf::move_towards_angle(350, 10, 5) == doctest::Approx(355));
	CHECK(Mathf::move_towards_angle(350, 10, 50) == doctest::Approx(10));
	CHECK(Mathf::lerp_angle_degrees(350, 10, 0.5) == doctest::Approx(360));
}

TEST_CASE("[Mathf] smooth_damp converges without overshoot") {
	real_t pos = 0;
	real_t vel = 0;
	for (int i = 0; i < 600; i++) {
		pos = Mathf::smooth_damp(pos, 10, vel, 0.3, 1.0 / 60.0, Math::INF, vel);
		CHECK(pos <= 10);
	}
	CHECK(pos == doctest::Approx(10).epsilon(0.001));

	Vector3 p3;
	Vector3 v3;
	for (int i = 0; i < 600; i++) {
		p3 = Mathf::smooth_damp_vector3(p3, Vector3(1, 2, 3), v3, 0.3, 1.0 / 60.0, Math::INF, v3);
	}
	CHECK(p3.distance_to(Vector3(1, 2, 3)) < 0.01);
}

TEST_CASE("[Mathf] smooth_damp respects max_speed") {
	real_t vel = 0;
	real_t pos = Mathf::smooth_damp(0, 100, 0, 0.3, 0.1, 5, vel);
	CHECK(pos <= 5 * 0.3 * 2); // Loose bound: change is limited by max_speed * smooth_time.
}

} // namespace TestMathf
