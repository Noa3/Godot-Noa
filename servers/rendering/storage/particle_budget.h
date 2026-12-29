/**************************************************************************/
/*  particle_budget.h                                                     */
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

#include <cmath>
#include <cstddef>
#include <cstdint>

// Decides how many particles each system should emit, from its distance to the camera and from a limit for the
// whole game. Pure arithmetic with no engine dependencies, so both renderers share it and it can be tested alone.
//
// The result is a ratio per system. It is fed to the same `AMOUNT_RATIO` thinning that `amount_ratio` already
// uses: a particle that restarts is kept or dropped by a random draw against the ratio. Particles that are
// already alive are never touched, so lowering a ratio does not make anything pop; the density follows over
// one particle lifetime.
struct ParticleBudget {
	struct Settings {
		bool distance_enabled = false; // Off unless the project turns it on.
		float start_distance = 30.0f; // Full amount up to here.
		float end_distance = 120.0f; // The minimum ratio from here on.
		float min_ratio = 0.15f; // Distance never goes below this.
		int64_t max_particles = 1000000; // Limit over all systems that are simulated this frame. 0 = no limit.
		bool living_only = true; // Draw only the living slots of large systems (same picture, less GPU work).
		int32_t living_only_min_amount = 4096; // Systems with fewer slots keep the plain draw: the extra passes would cost more than they save.
	};

	struct Item {
		float amount = 0; // Slots of the system.
		float user_ratio = 1; // The ratio the developer set.
		float distance = -1; // Meters to the camera, negative when unknown.
		bool reducible = true; // False for systems that opted out and for 2D.
		float ratio = 1; // Result.
	};

	// The settings every storage reads. Loaded from the project settings once, changed at runtime by the
	// RenderingServer methods.
	static Settings &get_settings();
	static void load_project_settings();

	// Floor for what the limit alone can take away from a system.
	static constexpr float BUDGET_FLOOR = 0.02f;

	static float distance_factor(const Settings &p_settings, float p_distance) {
		if (!p_settings.distance_enabled || p_distance < 0.0f) {
			return 1.0f;
		}
		float span = p_settings.end_distance - p_settings.start_distance;
		float t = span > 0.0f ? (p_distance - p_settings.start_distance) / span : (p_distance > p_settings.start_distance ? 1.0f : 0.0f);
		t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
		t = t * t * (3.0f - 2.0f * t);
		return 1.0f + (p_settings.min_ratio - 1.0f) * t;
	}

	// Low priority (far, small) gives a large exponent, so lambda ^ exponent shrinks faster.
	static double _exponent(const Settings &p_settings, const Item &p_item) {
		float ref = p_settings.start_distance > 1.0f ? p_settings.start_distance : 1.0f;
		float nearness = p_item.distance < 0.0f ? 1.0f : 1.0f / (1.0f + p_item.distance / ref);
		float bigness = p_item.amount / (p_item.amount + 256.0f);
		return 1.0 + 3.0 * (1.0 - double(nearness * bigness));
	}

	// Fills `ratio` of every item. Returns true when the limit had to reduce something.
	static bool solve(const Settings &p_settings, Item *p_items, size_t p_count, double *r_expected_before = nullptr, double *r_expected_after = nullptr) {
		double total = 0.0;
		double fixed_total = 0.0;
		double reducible_total = 0.0;
		for (size_t i = 0; i < p_count; i++) {
			Item &it = p_items[i];
			float factor = it.reducible ? distance_factor(p_settings, it.distance) : 1.0f;
			it.ratio = it.user_ratio * factor;
			double expected = double(it.amount) * it.ratio;
			total += expected;
			if (it.reducible) {
				reducible_total += expected;
			} else {
				fixed_total += expected;
			}
		}
		if (r_expected_before) {
			*r_expected_before = total;
		}
		bool reduced = false;
		if (p_settings.max_particles > 0 && total > double(p_settings.max_particles) && reducible_total > 0.0) {
			// The limit applies to the systems that may be reduced. What is left after the fixed ones is theirs.
			double target = double(p_settings.max_particles) - fixed_total;
			if (target < 0.0) {
				target = 0.0;
			}
			// Far and small systems give up more than near and large ones: factor = lambda ^ exponent.
			// One scalar lambda is searched so the sum meets the target.
			double lo = 0.0, hi = 1.0;
			for (int iter = 0; iter < 40; iter++) {
				double mid = 0.5 * (lo + hi);
				double sum = 0.0;
				for (size_t i = 0; i < p_count; i++) {
					const Item &it = p_items[i];
					if (!it.reducible) {
						continue;
					}
					double r = double(it.ratio) * std::pow(mid, _exponent(p_settings, it));
					double floor_r = double(it.ratio) < double(BUDGET_FLOOR) ? double(it.ratio) : double(BUDGET_FLOOR);
					if (r < floor_r) {
						r = floor_r;
					}
					sum += double(it.amount) * r;
				}
				if (sum > target) {
					hi = mid;
				} else {
					lo = mid;
				}
			}
			for (size_t i = 0; i < p_count; i++) {
				Item &it = p_items[i];
				if (!it.reducible) {
					continue;
				}
				double r = double(it.ratio) * std::pow(lo, _exponent(p_settings, it));
				double floor_r = double(it.ratio) < double(BUDGET_FLOOR) ? double(it.ratio) : double(BUDGET_FLOOR);
				if (r < floor_r) {
					r = floor_r;
				}
				it.ratio = float(r);
			}
			reduced = true;
		}
		if (r_expected_after) {
			double after = 0.0;
			for (size_t i = 0; i < p_count; i++) {
				after += double(p_items[i].amount) * p_items[i].ratio;
			}
			*r_expected_after = after;
		}
		return reduced;
	}
};
