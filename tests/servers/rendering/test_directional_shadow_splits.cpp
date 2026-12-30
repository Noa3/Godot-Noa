/**************************************************************************/
/*  test_directional_shadow_splits.cpp                                    */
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

TEST_FORCE_LINK(test_directional_shadow_splits)

#include "servers/rendering/directional_shadow_splits.h"

namespace TestDirectionalShadowSplits {

TEST_CASE("[DirectionalShadowSplits] The distance cap shortens long shadows and leaves shorter ones alone") {
	using DirectionalShadowSplits::apply_distance_cap;
	// No cap: nothing changes, whatever the light says.
	CHECK(apply_distance_cap(0.0, 0.0) == doctest::Approx(0.0));
	CHECK(apply_distance_cap(250.0, 0.0) == doctest::Approx(250.0));
	// A cap of 100 m: a light with a longer distance and a light with none (up to the far plane) get 100 m.
	CHECK(apply_distance_cap(250.0, 100.0) == doctest::Approx(100.0));
	CHECK(apply_distance_cap(0.0, 100.0) == doctest::Approx(100.0));
	// A light with a shorter distance keeps its own.
	CHECK(apply_distance_cap(40.0, 100.0) == doctest::Approx(40.0));
	CHECK(apply_distance_cap(100.0, 100.0) == doctest::Approx(100.0));
	// A negative cap is no cap.
	CHECK(apply_distance_cap(250.0, -5.0) == doctest::Approx(250.0));
}

TEST_CASE("[DirectionalShadowSplits] Manual distances are fractions of the range") {
	const real_t offsets[3] = { 0.1, 0.2, 0.5 };
	real_t d[5];
	DirectionalShadowSplits::compute_distances(false, false, 4, 0.05, 100.05, offsets, d);
	CHECK(d[0] == doctest::Approx(0.05));
	CHECK(d[1] == doctest::Approx(10.05));
	CHECK(d[2] == doctest::Approx(20.05));
	CHECK(d[3] == doctest::Approx(50.05));
	CHECK(d[4] == doctest::Approx(100.05));

	DirectionalShadowSplits::compute_distances(false, false, 2, 0.05, 100.05, offsets, d);
	CHECK(d[1] == doctest::Approx(10.05));
	CHECK(d[2] == doctest::Approx(100.05));

	DirectionalShadowSplits::compute_distances(false, false, 1, 0.05, 100.05, offsets, d);
	CHECK(d[1] == doctest::Approx(100.05));
}

TEST_CASE("[DirectionalShadowSplits] Automatic distances are a geometric series starting at the focus distance") {
	const real_t offsets[3] = { 0.1, 0.2, 0.5 };
	real_t d[5];
	DirectionalShadowSplits::compute_distances(true, false, 4, 0.05, 100.0, offsets, d);
	CHECK(d[0] == doctest::Approx(0.05));
	// Focus distance 60 * 0.05 = 3 m, so the cascade ends are 3 m * (100 / 3)^(i/4).
	CHECK(d[1] == doctest::Approx(7.2084).epsilon(0.001));
	CHECK(d[2] == doctest::Approx(17.3205).epsilon(0.001));
	CHECK(d[3] == doctest::Approx(41.618).epsilon(0.001));
	CHECK(d[4] == doctest::Approx(100.0));

	// With 2 cascades a step of more than 4x is not allowed, so the series starts later: 100 / 4^2 = 6.25 m.
	DirectionalShadowSplits::compute_distances(true, false, 2, 0.05, 100.0, offsets, d);
	CHECK(d[1] == doctest::Approx(25.0).epsilon(0.001));
	CHECK(d[2] == doctest::Approx(100.0));

	DirectionalShadowSplits::compute_distances(true, false, 1, 0.05, 100.0, offsets, d);
	CHECK(d[1] == doctest::Approx(100.0));
}

TEST_CASE("[DirectionalShadowSplits] Automatic distances stay ordered for odd cameras") {
	const real_t offsets[3] = { 0.1, 0.2, 0.5 };
	const real_t near_planes[] = { 0.0, 0.001, 0.05, 0.5, 5.0, 60.0 };
	const real_t far_planes[] = { 0.1, 1.0, 100.0, 4000.0, 100000.0 };
	for (real_t n : near_planes) {
		for (real_t f : far_planes) {
			if (f <= n + 0.001) {
				continue;
			}
			for (int splits = 1; splits <= 4; splits++) {
				for (int ortho = 0; ortho < 2; ortho++) {
					real_t d[5];
					DirectionalShadowSplits::compute_distances(true, ortho == 1, splits, n, f, offsets, d);
					CHECK(d[0] == doctest::Approx(n));
					CHECK(d[splits] == doctest::Approx(f));
					for (int i = 0; i < splits; i++) {
						CHECK_MESSAGE(d[i + 1] > d[i], "near ", n, " far ", f, " splits ", splits, " split ", i);
					}
				}
			}
		}
	}
}

TEST_CASE("[DirectionalShadowSplits] Orthogonal cameras get equal cascades") {
	const real_t offsets[3] = { 0.1, 0.2, 0.5 };
	real_t d[5];
	DirectionalShadowSplits::compute_distances(true, true, 4, 0.0, 80.0, offsets, d);
	CHECK(d[1] == doctest::Approx(20.0));
	CHECK(d[2] == doctest::Approx(40.0));
	CHECK(d[3] == doctest::Approx(60.0));
}

TEST_CASE("[DirectionalShadowSplits] Cascade radius is rounded up to a few sizes") {
	// Never smaller, at most 2^(1/8) = 9 % larger.
	for (real_t r = 0.1; r < 5000.0; r *= 1.013) {
		const real_t q = DirectionalShadowSplits::quantize_radius(r);
		CHECK(q >= r * 0.99999);
		CHECK(q <= r * 1.0906);
	}
	// A small change of the radius (a zoom) usually keeps the same size.
	CHECK(DirectionalShadowSplits::quantize_radius(100.0) == doctest::Approx(DirectionalShadowSplits::quantize_radius(100.4)));
	CHECK(DirectionalShadowSplits::quantize_radius(0.0) == doctest::Approx(0.0));
}

TEST_CASE("[DirectionalShadowSplits] Automatic mode and blending") {
	CHECK(DirectionalShadowSplits::is_automatic(RSE::LIGHT_DIRECTIONAL_SPLIT_AUTOMATIC));
	CHECK_FALSE(DirectionalShadowSplits::is_automatic(RSE::LIGHT_DIRECTIONAL_SPLIT_MANUAL));
	CHECK(DirectionalShadowSplits::uses_blending(RSE::LIGHT_DIRECTIONAL_SPLIT_AUTOMATIC, false));
	CHECK_FALSE(DirectionalShadowSplits::uses_blending(RSE::LIGHT_DIRECTIONAL_SPLIT_MANUAL, false));
	CHECK(DirectionalShadowSplits::uses_blending(RSE::LIGHT_DIRECTIONAL_SPLIT_MANUAL, true));
}

} // namespace TestDirectionalShadowSplits
