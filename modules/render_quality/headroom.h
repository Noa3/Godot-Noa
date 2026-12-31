/**************************************************************************/
/*  headroom.h                                                            */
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

#include "core/math/math_funcs.h"
#include "core/templates/local_vector.h"
#include "core/typedefs.h"

// Spends what the machine has left over (option of the automatic quality level, off by default).
//
// A ladder of "rungs" lies on top of the level that was chosen. Every rung raises one effect by one step (for example
// the shadow filter, the render scale, the view distance) and says which resource it spends: GPU time, video memory
// or CPU time. The controller raises the first rung of a resource that has measured room, one rung at a time and only
// after the room lasted for several seconds, and it takes rungs back again when that resource is over its limit. Plain
// C++ without engine calls, so it is tested with simulated frame times (tests/test_headroom.h).
//
// * Raising is slow and careful: the smoothed value of the resource has to stay under (1 - reserve) of its limit
//   for `up_delay` seconds. The new rung is on probation for a few seconds: if the resource goes over its limit in
//   that time the rung is undone at once and the next attempt for that resource waits twice as long.
// * Taking back is quick but never flickers: a resource has to be over its limit for `down_delay` seconds (a part of
//   that when far over), and the band between "room to raise" and "over the limit" is where nothing happens.
// * Rungs are only taken back for the resource that is under pressure, the latest raised one first. Raising a rung
//   of the same effect again goes in order, because all steps of one effect belong to the same resource.
// * A rung that causes a hitch when it is applied (a bigger shadow map, a reload of textures) is only raised in a frame
//   that is marked as a scene change, where the player expects a short pause. Taking it back is allowed at any time.
// * Video memory: a part of it always stays free for other programs (`vram_reserve_bytes` or `vram_reserve_fraction`
//   of the total, whichever is larger). A rung is raised only if its cost still fits next to the reserve.
// * What is not known is not used: without a measured GPU time the room is judged from the frame time, which is
//   only possible when the game is not held at the refresh rate (vsync, frame limit); without a video memory size
//   no memory rung is raised.
class HeadroomController {
public:
	enum Resource {
		RESOURCE_GPU,
		RESOURCE_VRAM,
		RESOURCE_CPU,
		RESOURCE_MAX,
	};

	struct Rung {
		Resource resource = RESOURCE_GPU;
		// Raised only in a frame marked as scene change (the change causes a hitch).
		bool needs_scene_change = false;
		// Video memory the rung adds, in bytes (only for RESOURCE_VRAM, used for the reserve check).
		uint64_t vram_cost_bytes = 0;
		// A memory rung that also costs some GPU time (a bigger shadow map is drawn into): it is raised only when the
		// GPU has room as well. Textures and caches do not need it.
		bool also_needs_gpu_room = false;
	};

	struct Config {
		float target_ms = 1000.0f / 60.0f; // The frame time that is wanted.
		float reserve = 0.25f; // Share of the target that must stay free after a raise (GPU: the time has to be under 75 %).
		float cpu_raise_fraction = 0.5f; // CPU time of the frame (all game threads) must be under this share of the target to raise a CPU rung.
		float cpu_limit_fraction = 0.9f; // ... and over this share counts as over the limit.
		float gpu_miss_factor = 1.15f; // Without a GPU time: the frame time is over the limit above target * factor, and the CPU does not explain it.
		float cpu_share = 0.5f;
		uint64_t vram_reserve_bytes = 1024ull * 1024 * 1024; // Stays free for other programs.
		float vram_reserve_fraction = 0.15f;
		float vram_low_factor = 0.6f; // Free memory under reserve * factor takes a memory rung back (hysteresis).
		float smoothing_seconds = 1.0f; // Time constant of the averages.
		// A steady frame rate comes before quality: nothing is raised while more than this share of the frames (average
		// over about 10 seconds) missed the target by the miss factor, however good the average time looks.
		float max_slow_share = 0.02f;
		float slow_smoothing_seconds = 10.0f;
		float up_delay = 8.0f; // Seconds with room before a raise.
		float max_up_delay = 128.0f;
		float probation = 4.0f;
		float down_delay = 1.5f;
		float down_delay_far_over = 0.4f;
		float far_over_factor = 1.4f;
		float settle = 2.5f; // Seconds after any change in which nothing is judged.
		float hitch_ms = 250.0f; // Frames longer than this are not judged.
		// Phones and laptops on battery: the game is held at a frame target, so the frame time cannot show GPU room
		// without a GPU time. With this on a step is tried anyway (after the long delay, on probation): if the frames
		// miss the target afterwards it is undone and the next try waits twice as long.
		bool trial_when_gpu_time_unknown = false;
	};

	struct Sample {
		float delta = 0.0f; // Seconds since the last sample.
		float wall_ms = 0.0f; // Frame time.
		float cpu_ms = 0.0f; // CPU time of the frame (all game threads).
		float gpu_ms = -1.0f; // Measured GPU time, 0 or less when the driver reports none.
		int64_t vram_free = -1; // Free video memory in bytes, negative when unknown.
		int64_t vram_total = -1;
		bool scene_change = false; // A good moment for a change that hitches.
		bool judged = true; // False for frames that must not count (unfocused, minimised, compiling shaders, loading).
	};

	struct Change {
		int rung = -1; // Index into the ladder.
		bool raised = false; // False: taken back.
	};

private:
	struct ResourceState {
		float over_time = 0.0f;
		float room_time = 0.0f;
		float up_delay = 8.0f;
		float probation_left = 0.0f;
		int probation_rung = -1;
	};

	Config config;
	LocalVector<Rung> rungs;
	LocalVector<bool> applied;
	ResourceState states[RESOURCE_MAX];
	int ceiling = INT32_MAX; // The most rungs that may be on at once (thermal or battery limit).
	float settle_left = 0.0f;
	float wall_avg = 0.0f;
	float cpu_avg = 0.0f;
	float gpu_avg = 0.0f;
	bool has_average = false;
	float slow_share = 0.0f;
	int64_t vram_free_last = -1;
	int64_t vram_total_last = -1;

	int _count_applied() const {
		int n = 0;
		for (uint32_t i = 0; i < applied.size(); i++) {
			n += applied[i] ? 1 : 0;
		}
		return n;
	}

	uint64_t _vram_reserve() const {
		const uint64_t fraction = vram_total_last > 0 ? uint64_t(double(vram_total_last) * config.vram_reserve_fraction) : 0;
		return MAX(config.vram_reserve_bytes, fraction);
	}

	// Is the resource over its limit, and how much (1.0 = at the limit)? Negative when it cannot be judged.
	float _pressure(Resource p_resource, bool p_gpu_known) const {
		switch (p_resource) {
			case RESOURCE_GPU: {
				if (p_gpu_known) {
					return gpu_avg / config.target_ms;
				}
				// No GPU time: a slow frame counts only when the CPU does not explain it.
				if (wall_avg > config.target_ms * config.gpu_miss_factor && cpu_avg < wall_avg * config.cpu_share) {
					return wall_avg / (config.target_ms * config.gpu_miss_factor);
				}
				return MIN(wall_avg / (config.target_ms * config.gpu_miss_factor), 0.99f);
			}
			case RESOURCE_CPU:
				return cpu_avg / (config.target_ms * config.cpu_limit_fraction);
			case RESOURCE_VRAM: {
				if (vram_free_last < 0) {
					return -1.0f;
				}
				const double low = double(_vram_reserve()) * config.vram_low_factor;
				return low > 0.0 ? float(low / MAX(double(vram_free_last), 1.0)) : 0.0f;
			}
			default:
				return -1.0f;
		}
	}

	// Is there room to raise a rung of this resource?
	bool _has_room(Resource p_resource, uint64_t p_cost, bool p_gpu_known) const {
		switch (p_resource) {
			case RESOURCE_GPU:
				if (p_gpu_known) {
					return gpu_avg < config.target_ms * (1.0f - config.reserve);
				}
				// Only a game that is not held at its refresh rate shows room in the frame time.
				return config.trial_when_gpu_time_unknown || wall_avg < config.target_ms * (1.0f - config.reserve);
			case RESOURCE_CPU:
				return cpu_avg < config.target_ms * config.cpu_raise_fraction;
			case RESOURCE_VRAM:
				if (vram_free_last < 0) {
					return false;
				}
				return uint64_t(vram_free_last) >= _vram_reserve() + p_cost;
			default:
				return false;
		}
	}

	int _first_unapplied(Resource p_resource) const {
		for (uint32_t i = 0; i < rungs.size(); i++) {
			if (!applied[i] && rungs[i].resource == p_resource) {
				return int(i);
			}
		}
		return -1;
	}

	int _last_applied(Resource p_resource) const {
		for (int i = int(rungs.size()) - 1; i >= 0; i--) {
			if (applied[i] && rungs[i].resource == p_resource) {
				return i;
			}
		}
		return -1;
	}

	void _changed() {
		settle_left = config.settle;
		for (int r = 0; r < RESOURCE_MAX; r++) {
			states[r].over_time = 0.0f;
			states[r].room_time = 0.0f;
		}
	}

public:
	void set_config(const Config &p_config) {
		config = p_config;
		config.target_ms = MAX(config.target_ms, 1.0f);
		config.reserve = CLAMP(config.reserve, 0.0f, 0.9f);
		for (int r = 0; r < RESOURCE_MAX; r++) {
			states[r].up_delay = CLAMP(states[r].up_delay, config.up_delay, config.max_up_delay);
		}
	}
	const Config &get_config() const { return config; }

	// The ladder, in the order the rungs are raised. Resets the state: nothing is raised.
	void set_rungs(const LocalVector<Rung> &p_rungs) {
		rungs = p_rungs;
		reset();
	}

	// Nothing raised, nothing measured. Used when the level, the target or the ladder changes.
	void reset() {
		applied.resize(rungs.size());
		for (uint32_t i = 0; i < applied.size(); i++) {
			applied[i] = false;
		}
		for (int r = 0; r < RESOURCE_MAX; r++) {
			states[r] = ResourceState();
			states[r].up_delay = config.up_delay;
		}
		settle_left = config.settle;
		has_average = false;
		slow_share = 0.0f;
		wall_avg = cpu_avg = gpu_avg = 0.0f;
		vram_free_last = vram_total_last = -1;
	}

	// Every rung on (the quality the level has in full). Used by the battery mode, which starts there and gives steps
	// back when the frames miss the target.
	void apply_all() {
		for (uint32_t i = 0; i < applied.size(); i++) {
			applied[i] = true;
		}
	}

	bool is_applied(int p_rung) const { return p_rung >= 0 && p_rung < int(applied.size()) && applied[p_rung]; }
	int get_applied_count() const { return _count_applied(); }
	int get_rung_count() const { return int(rungs.size()); }

	// The most rungs that may be on at once (a thermal or battery limit; 0 = none, negative = no limit). Lowering
	// happens in update(), one rung per call, because every rung is applied and undone by the caller.
	void set_ceiling(int p_ceiling) { ceiling = p_ceiling < 0 ? INT32_MAX : p_ceiling; }
	int get_ceiling() const { return ceiling; }

	// Feeds one frame. Returns true and fills r_change when a rung is to be raised or taken back now. The caller applies
	// the change and the next update() already assumes it.
	bool update(const Sample &p_sample, Change &r_change) {
		if (rungs.is_empty() || p_sample.delta <= 0.0f) {
			return false;
		}
		const bool gpu_known = p_sample.gpu_ms > 0.0f;
		if (!p_sample.judged || p_sample.wall_ms > config.hitch_ms) {
			has_average = false;
			for (int r = 0; r < RESOURCE_MAX; r++) {
				states[r].over_time = 0.0f;
				states[r].room_time = 0.0f;
			}
			return false;
		}
		vram_free_last = p_sample.vram_free;
		vram_total_last = p_sample.vram_total;
		if (!has_average) {
			wall_avg = p_sample.wall_ms;
			cpu_avg = p_sample.cpu_ms;
			gpu_avg = MAX(p_sample.gpu_ms, 0.0f);
			has_average = true;
		} else {
			const float alpha = p_sample.delta / (config.smoothing_seconds + p_sample.delta);
			wall_avg += (p_sample.wall_ms - wall_avg) * alpha;
			cpu_avg += (p_sample.cpu_ms - cpu_avg) * alpha;
			gpu_avg += (MAX(p_sample.gpu_ms, 0.0f) - gpu_avg) * alpha;
		}

		{
			const float slow = p_sample.wall_ms > config.target_ms * config.gpu_miss_factor ? 1.0f : 0.0f;
			slow_share += (slow - slow_share) * (p_sample.delta / (config.slow_smoothing_seconds + p_sample.delta));
		}

		// A limit that came down takes rungs off first, the latest raised one.
		if (_count_applied() > ceiling) {
			for (int i = int(rungs.size()) - 1; i >= 0; i--) {
				if (applied[i]) {
					applied[i] = false;
					_changed();
					r_change.rung = i;
					r_change.raised = false;
					return true;
				}
			}
		}

		for (int r = 0; r < RESOURCE_MAX; r++) {
			if (states[r].probation_left > 0.0f) {
				states[r].probation_left -= p_sample.delta;
			}
		}
		if (settle_left > 0.0f) {
			settle_left -= p_sample.delta;
			return false;
		}

		// Taking back: the resource with the most pressure that has a rung to give.
		for (int r = 0; r < RESOURCE_MAX; r++) {
			const Resource resource = Resource(r);
			ResourceState &state = states[r];
			const float pressure = _pressure(resource, gpu_known);
			if (pressure > 1.0f) {
				state.room_time = 0.0f;
				state.over_time += p_sample.delta;
				const int last = _last_applied(resource);
				if (last < 0) {
					continue;
				}
				if (state.probation_left > 0.0f && state.probation_rung == last) {
					// The rung that was just raised did not hold: undo it and wait longer before the next try.
					state.up_delay = MIN(state.up_delay * 2.0f, config.max_up_delay);
					state.probation_left = 0.0f;
					state.probation_rung = -1;
					applied[last] = false;
					_changed();
					r_change.rung = last;
					r_change.raised = false;
					return true;
				}
				const float delay = pressure > config.far_over_factor ? config.down_delay_far_over : config.down_delay;
				if (state.over_time >= delay) {
					applied[last] = false;
					_changed();
					r_change.rung = last;
					r_change.raised = false;
					return true;
				}
			} else {
				state.over_time = 0.0f;
			}
		}

		// Raising: the first rung (in ladder order) of a resource that has room and no pressure anywhere near.
		if (_count_applied() >= ceiling) {
			return false;
		}
		int best = -1;
		for (int r = 0; r < RESOURCE_MAX; r++) {
			const Resource resource = Resource(r);
			ResourceState &state = states[r];
			const int next = _first_unapplied(resource);
			if (next < 0 || _pressure(resource, gpu_known) > 1.0f) {
				state.room_time = 0.0f;
				continue;
			}
			if (slow_share > config.max_slow_share || !_has_room(resource, rungs[next].vram_cost_bytes, gpu_known) || (rungs[next].also_needs_gpu_room && (!_has_room(RESOURCE_GPU, 0, gpu_known) || _pressure(RESOURCE_GPU, gpu_known) > 1.0f))) {
				state.room_time = 0.0f;
				continue;
			}
			state.room_time += p_sample.delta;
			if (state.room_time < state.up_delay) {
				continue;
			}
			if (rungs[next].needs_scene_change && !p_sample.scene_change) {
				continue; // Waits for a good moment; the room time keeps counting.
			}
			if (best < 0 || next < best) {
				best = next;
			}
		}
		if (best < 0) {
			return false;
		}
		const Resource resource = rungs[best].resource;
		applied[best] = true;
		states[resource].probation_left = config.probation;
		states[resource].probation_rung = best;
		_changed();
		r_change.rung = best;
		r_change.raised = true;
		return true;
	}
};
