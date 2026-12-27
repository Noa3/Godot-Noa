/**************************************************************************/
/*  test_gi_budget.h                                                      */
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

#include "../gi_budget.h"

#include "tests/test_macros.h"

// Simulation of the BBLight time budget controller (gi_budget.h, no engine dependencies).
// The "GPU" costs a fixed amount per tier; the controller runs at 60 updates per second.

namespace TestGIBudget {

static const float TIER_COST[5] = { 2.0, 3.5, 6.0, 9.0, 13.0 }; // ms of GI per tier.

// Runs for p_seconds and returns the tier at the end. r_changes counts the tier changes.
static int run(GIBudgetController &c, float p_base_ms, float p_seconds, float &r_time, int *r_changes = nullptr) {
	const float dt = 1.0 / 60.0;
	int last = c.get_tier();
	for (int i = 0; i < int(p_seconds * 60); i++) {
		float frame_ms = p_base_ms + TIER_COST[c.get_tier()];
		int t = c.update(frame_ms, dt);
		r_time += dt;
		if (t != last) {
			if (r_changes) {
				(*r_changes)++;
			}
			last = t;
		}
	}
	return c.get_tier();
}

} // namespace TestGIBudget

TEST_CASE("[Modules][RenderQuality] GI budget settles on the tier that fits") {
	float time = 0;
	GIBudgetController c;
	// Base cost 6 ms, budget 16.6 ms, cap 4. Tier 4 costs 19 ms: has to settle on tier 3 (15 ms).
	c.reset(4, 4, 16.6);
	int changes = 0;
	int tier = TestGIBudget::run(c, 6.0, 60, time, &changes);
	CHECK_MESSAGE(tier == 3, "Settles on tier 3.");
	CHECK_MESSAGE(changes <= 8, "Does not oscillate.");
}

TEST_CASE("[Modules][RenderQuality] GI budget drops with a heavier scene and climbs back slowly") {
	float time = 0;
	GIBudgetController c;
	c.reset(4, 4, 16.6);
	TestGIBudget::run(c, 6.0, 60, time);
	// The scene gets heavier (base 14 ms): has to drop to tier 1 or 0.
	int tier = TestGIBudget::run(c, 14.0, 20, time);
	CHECK_MESSAGE(tier <= 1, "Drops when the scene gets heavier.");
	// The scene gets light again (base 3 ms): climbs back up, slowly.
	tier = TestGIBudget::run(c, 3.0, 90, time);
	CHECK_MESSAGE(tier == 4, "Climbs back to the cap.");
}

TEST_CASE("[Modules][RenderQuality] GI budget reaches tier 0 quickly when far over") {
	float time = 0;
	GIBudgetController c;
	c.reset(4, 4, 16.6);
	int tier = TestGIBudget::run(c, 40.0, 4, time);
	CHECK_MESSAGE(tier == 0, "Reaches tier 0 within 4 s.");
	int changes = 0;
	tier = TestGIBudget::run(c, 40.0, 60, time, &changes);
	CHECK_MESSAGE((tier == 0 && changes == 0), "Stays on tier 0.");
}

TEST_CASE("[Modules][RenderQuality] GI budget of 0 means off") {
	float time = 0;
	GIBudgetController c;
	c.reset(4, 4, 0.0);
	int tier = TestGIBudget::run(c, 100.0, 10, time);
	CHECK_MESSAGE(tier == 4, "No change without a budget.");
}

TEST_CASE("[Modules][RenderQuality] GI budget does not flip with noisy frame times") {
	GIBudgetController c;
	c.reset(4, 2, 16.6);
	uint32_t state = 12345; // Small deterministic generator, so the test does not depend on the platform's rand().
	int changes = 0;
	for (int i = 0; i < 60 * 120; i++) {
		state = state * 1664525u + 1013904223u;
		const float noise = float((state >> 8) % 1000) / 1000.0f * 3.0f;
		float frame_ms = 9.0 + TestGIBudget::TIER_COST[c.get_tier()] + noise;
		int before = c.get_tier();
		if (c.update(frame_ms, 1.0 / 60.0) != before) {
			changes++;
		}
	}
	CHECK_MESSAGE(changes <= 6, "Few tier changes with noise in 120 s.");
}
