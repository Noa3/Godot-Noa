/**************************************************************************/
/*  gi_budget.h                                                           */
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

// BBLight time budget: picks one rung of the global illumination ladder so that the frame stays under a time
// budget. Plain C++ without engine types, so it can be tested on its own (tests/bblight/test_gi_budget.cpp).
//
// The ladder goes from tier 0 (cheapest) to the cap of the quality level. Going down is quick: the frame time has to
// be over the budget for about a second (a fraction of that when it is far over). Going up is slow and careful: the
// frame time has to stay well under the budget for several seconds, the step is then taken on probation, and when it
// pushes the frame over the budget again it is undone and the next attempt waits twice as long.
class GIBudgetController {
public:
	static constexpr float SMOOTHING_SECONDS = 0.5; // Time constant of the frame time average.
	static constexpr float DOWN_DELAY = 1.0; // Seconds over the budget before stepping down.
	static constexpr float DOWN_DELAY_FAR_OVER = 0.3; // The same when far over the budget.
	static constexpr float FAR_OVER_FACTOR = 1.5;
	static constexpr float UP_THRESHOLD = 0.75; // Fraction of the budget the frame has to stay under to step up.
	static constexpr float UP_DELAY = 4.0; // Seconds under the threshold before stepping up.
	static constexpr float MAX_UP_DELAY = 64.0;
	static constexpr float PROBATION = 3.0; // Seconds after a step up in which going over the budget undoes it.
	static constexpr float SETTLE = 1.5; // Seconds after any step during which the average is not trusted.
	static constexpr float SETTLE_FAR_OVER = 0.5; // The same when still far over the budget after stepping down.

private:
	int tier = 0;
	int cap = 0;
	float budget_ms = 0.0;
	float average_ms = 0.0;
	bool has_average = false;
	float over_time = 0.0;
	float under_time = 0.0;
	float settle_time = 0.0;
	float probation_time = 0.0;
	float up_delay = UP_DELAY;

	void _step(int p_tier) {
		tier = p_tier;
		over_time = 0.0;
		under_time = 0.0;
		settle_time = average_ms > budget_ms * FAR_OVER_FACTOR ? SETTLE_FAR_OVER : SETTLE;
	}

public:
	// Starts again at the given tier, e.g. when the quality level or the budget changes.
	void reset(int p_cap, int p_start_tier, float p_budget_ms) {
		cap = p_cap < 0 ? 0 : p_cap;
		tier = p_start_tier < 0 ? 0 : (p_start_tier > cap ? cap : p_start_tier);
		budget_ms = p_budget_ms;
		has_average = false;
		average_ms = 0.0;
		over_time = under_time = settle_time = probation_time = 0.0;
		up_delay = UP_DELAY;
	}

	int get_tier() const { return tier; }
	int get_cap() const { return cap; }
	float get_average_ms() const { return average_ms; }

	// Feeds one frame (its GPU time and the real time since the last call, both in the same unit as the budget and in
	// seconds) and returns the tier to use now.
	int update(float p_frame_ms, float p_delta) {
		if (budget_ms <= 0.0 || p_delta <= 0.0) {
			return tier;
		}
		if (!has_average) {
			average_ms = p_frame_ms;
			has_average = true;
		} else {
			float alpha = p_delta / (SMOOTHING_SECONDS + p_delta);
			average_ms += (p_frame_ms - average_ms) * alpha;
		}

		if (probation_time > 0.0) {
			probation_time -= p_delta;
		}
		if (settle_time > 0.0) {
			settle_time -= p_delta;
			return tier;
		}

		if (average_ms > budget_ms) {
			under_time = 0.0;
			over_time += p_delta;
			if (probation_time > 0.0 && tier > 0) {
				// The step up did not hold: undo it and wait longer before the next try.
				up_delay = up_delay * 2.0 > MAX_UP_DELAY ? MAX_UP_DELAY : up_delay * 2.0;
				probation_time = 0.0;
				_step(tier - 1);
				return tier;
			}
			float delay = average_ms > budget_ms * FAR_OVER_FACTOR ? DOWN_DELAY_FAR_OVER : DOWN_DELAY;
			if (over_time >= delay && tier > 0) {
				_step(tier - 1);
			}
		} else if (average_ms < budget_ms * UP_THRESHOLD) {
			over_time = 0.0;
			under_time += p_delta;
			if (under_time >= up_delay && tier < cap) {
				_step(tier + 1);
				probation_time = PROBATION;
			}
		} else {
			over_time = 0.0;
			under_time = 0.0;
		}
		return tier;
	}
};
