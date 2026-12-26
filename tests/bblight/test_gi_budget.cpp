/**************************************************************************/
/*  test_gi_budget.cpp                                                    */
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

// Standalone simulation of the BBLight time budget controller (modules/render_quality/gi_budget.h).
// Build and run:  g++ -std=c++17 -I modules/render_quality tests/bblight/test_gi_budget.cpp -o /tmp/test_gi_budget && /tmp/test_gi_budget
// The "GPU" below costs a fixed amount per tier. Prints a line per second and checks the behavior at the end.

#include "gi_budget.h"

#include <cstdio>
#include <cstdlib>

static const float TIER_COST[5] = { 2.0, 3.5, 6.0, 9.0, 13.0 }; // ms of GI per tier.

static int failures = 0;
#define CHECK(m_cond, m_msg) \
	if (!(m_cond)) { \
		printf("FAIL: %s (line %d)\n", m_msg, __LINE__); \
		failures++; \
	}

// Runs for p_seconds at 60 updates per second and returns the tier at the end.
static int run(GIBudgetController &c, float p_base_ms, float p_seconds, bool p_print, float &r_time, int *r_changes = nullptr) {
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
			if (p_print) {
				printf("  t=%5.1fs tier %d -> %d (frame %.1f ms, average %.1f ms)\n", r_time, last, t, frame_ms, c.get_average_ms());
			}
			last = t;
		}
	}
	return c.get_tier();
}

int main() {
	float time = 0;
	GIBudgetController c;

	printf("Case 1: base cost 6 ms, budget 16.6 ms, cap 4. Tier 4 costs 19 ms: has to settle on tier 3 (15 ms).\n");
	c.reset(4, 4, 16.6);
	int changes = 0;
	int tier = run(c, 6.0, 60, true, time, &changes);
	CHECK(tier == 3, "settles on tier 3");
	CHECK(changes <= 8, "does not oscillate");

	printf("Case 2: the scene gets heavier (base 14 ms): has to drop to tier 1 or 0.\n");
	tier = run(c, 14.0, 20, true, time);
	CHECK(tier <= 1, "drops when the scene gets heavier");

	printf("Case 3: the scene gets light again (base 3 ms): climbs back up, slowly.\n");
	tier = run(c, 3.0, 90, true, time);
	CHECK(tier == 4, "climbs back to the cap");

	printf("Case 4: far over the budget (base 40 ms): reaches tier 0 within seconds and stays there.\n");
	c.reset(4, 4, 16.6);
	time = 0;
	tier = run(c, 40.0, 4, true, time);
	CHECK(tier == 0, "reaches tier 0 within 4 s");
	changes = 0;
	tier = run(c, 40.0, 60, false, time, &changes);
	CHECK(tier == 0 && changes == 0, "stays on tier 0");

	printf("Case 5: budget 0 means off.\n");
	c.reset(4, 4, 0.0);
	tier = run(c, 100.0, 10, false, time);
	CHECK(tier == 4, "no change without a budget");

	printf("Case 6: noisy frame times around the budget do not make it flip every second.\n");
	c.reset(4, 2, 16.6);
	srand(1);
	changes = 0;
	for (int i = 0; i < 60 * 120; i++) {
		float frame_ms = 9.0 + TIER_COST[c.get_tier()] + (rand() % 1000) / 1000.0 * 3.0;
		int before = c.get_tier();
		if (c.update(frame_ms, 1.0 / 60.0) != before) {
			changes++;
		}
	}
	printf("  %d tier changes in 120 s\n", changes);
	CHECK(changes <= 6, "few changes with noise");

	printf(failures ? "FAILED (%d)\n" : "OK\n", failures);
	return failures ? 1 : 0;
}
