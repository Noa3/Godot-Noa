/**************************************************************************/
/*  test_dynamic_resolution.h                                             */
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

#include "../dynamic_resolution_controller.h"

#include "tests/test_macros.h"

namespace TestDynamicResolution {

// Simulated GPU: time is proportional to the pixel count, so to scale squared. `load` is the time at scale 1.
static float gpu_time(float p_load, float p_scale, float p_noise = 0.0f) {
	return p_load * p_scale * p_scale * (1.0f + p_noise);
}

static float run(DynamicResolutionController &p_controller, float p_load, int p_frames, float p_noise_amount = 0.0f) {
	// Cheap deterministic noise.
	uint32_t seed = 12345;
	float scale = p_controller.get_scale();
	for (int i = 0; i < p_frames; i++) {
		seed = seed * 1664525u + 1013904223u;
		const float noise = ((float)(seed >> 8) / (float)(1 << 24) * 2.0f - 1.0f) * p_noise_amount;
		scale = p_controller.update(gpu_time(p_load, scale, noise));
	}
	return scale;
}

TEST_CASE("[DynamicResolution] Stays at full scale when under the target") {
	DynamicResolutionController c;
	c.reset(1.0f);
	CHECK(run(c, 10.0f, 600) == 1.0f);
}

TEST_CASE("[DynamicResolution] Lowers the scale until the target is met") {
	DynamicResolutionController c;
	c.reset(1.0f);
	const float scale = run(c, 25.0f, 600);
	// 25 ms * s^2 <= 16.6 ms needs s <= 0.815.
	CHECK(scale < 1.0f);
	CHECK(scale >= 0.75f);
	CHECK(gpu_time(25.0f, scale) <= 16.6f * 1.05f);
}

TEST_CASE("[DynamicResolution] Raises the scale again when the load drops") {
	DynamicResolutionController c;
	c.reset(1.0f);
	run(c, 30.0f, 400);
	CHECK(c.get_scale() < 0.8f);
	CHECK(run(c, 8.0f, 1000) == 1.0f);
}

TEST_CASE("[DynamicResolution] Never goes outside the limits") {
	DynamicResolutionController c;
	DynamicResolutionController::Config config;
	config.min_scale = 0.6f;
	config.max_scale = 0.9f;
	c.set_config(config);
	c.reset(1.0f);
	CHECK(c.get_scale() == doctest::Approx(0.9f));
	CHECK(run(c, 200.0f, 600) == doctest::Approx(0.6f));
	CHECK(run(c, 1.0f, 2000) == doctest::Approx(0.9f));
}

TEST_CASE("[DynamicResolution] A single spike does not change the scale") {
	DynamicResolutionController c;
	c.reset(1.0f);
	run(c, 10.0f, 100);
	c.update(500.0f); // Shader compile or a loading hitch.
	CHECK(c.get_scale() == 1.0f);
	CHECK(run(c, 10.0f, 100) == 1.0f);
}

TEST_CASE("[DynamicResolution] Does not oscillate with noisy frame times") {
	DynamicResolutionController c;
	c.reset(1.0f);
	run(c, 22.0f, 300, 0.05f);
	int changes = 0;
	float last = c.get_scale();
	uint32_t seed = 777;
	for (int i = 0; i < 1200; i++) {
		seed = seed * 1664525u + 1013904223u;
		const float noise = ((float)(seed >> 8) / (float)(1 << 24) * 2.0f - 1.0f) * 0.05f;
		const float s = c.update(gpu_time(22.0f, last, noise));
		if (s != last) {
			changes++;
			last = s;
		}
	}
	// Settled: at most a handful of changes in 20 seconds at 60 FPS.
	CHECK(changes <= 6);
}

TEST_CASE("[DynamicResolution] Scale is a multiple of the step") {
	DynamicResolutionController c;
	c.reset(1.0f);
	const float scale = run(c, 40.0f, 300);
	const float steps = scale / c.get_config().step;
	CHECK(Math::abs(steps - Math::round(steps)) < 0.001f);
}

TEST_CASE("[DynamicResolution] A lower upper limit pulls the scale down at once") {
	DynamicResolutionController c;
	c.reset(1.0f);
	DynamicResolutionController::Config config = c.get_config();
	config.max_scale = 0.7f; // For example a cap from a thermal reaction.
	c.set_config(config);
	CHECK(c.get_scale() == doctest::Approx(0.7f));
	config.max_scale = 1.0f;
	c.set_config(config);
	CHECK(run(c, 5.0f, 1000) == doctest::Approx(1.0f));
}

} // namespace TestDynamicResolution
