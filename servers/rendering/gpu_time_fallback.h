/**************************************************************************/
/*  gpu_time_fallback.h                                                   */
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
#include "core/typedefs.h"

// Judges how a frame went when the graphics driver reports no GPU times (RADV on integrated graphics, some mobile
// drivers). Only the time between frames (wall) and the CPU time of the frame are known. Plain C++ without engine
// calls, so it can be tested with simulated frame times.
//
// Wall time alone cannot tell a slow GPU from slow game code, and lowering the graphics does not help a game that is
// limited by its CPU. So a frame that missed the target counts as GPU limited only when the CPU time is a small part
// of it. The CPU time is a rough number (the process and physics time of the last second plus the render setup time),
// and when in doubt it errs towards "CPU limited": the graphics are not lowered for nothing.
class GpuTimeFallback {
public:
	enum State {
		STATE_FINE, // The frame met the target (also when a frame limit or vsync holds it there).
		STATE_CPU_LIMITED, // The frame missed the target and the CPU time explains at least half of it.
		STATE_GPU_LIMITED, // The frame missed the target and the CPU does not explain it.
	};

	struct Config {
		float miss_factor = 1.15f; // A frame is slow above target * miss_factor.
		float cpu_share = 0.5f; // Slow frames with a CPU share at or above this are CPU limited.
		float smoothing = 0.1f; // Weight of a new frame in the averages.
	};

private:
	Config config;
	float wall_ms = 0.0f;
	float cpu_ms = 0.0f;
	float gpu_ms = 0.0f;
	bool has_sample = false;

public:
	void set_config(const Config &p_config) { config = p_config; }

	void reset() {
		has_sample = false;
		wall_ms = 0.0f;
		cpu_ms = 0.0f;
		gpu_ms = 0.0f;
	}

	// One frame: wall time since the last frame and CPU time of the frame, in milliseconds, and the frame time that is
	// wanted (1000 / target fps, or the frame limit if that is lower). p_gpu_ms is the measured GPU time, or 0 or less
	// when the driver reports none: with a measured time the frame is GPU limited when that time misses the target, and
	// the CPU time is not needed.
	State update(float p_wall_ms, float p_cpu_ms, float p_target_ms, float p_gpu_ms = -1.0f) {
		if (!has_sample) {
			wall_ms = p_wall_ms;
			cpu_ms = p_cpu_ms;
			gpu_ms = MAX(p_gpu_ms, 0.0f);
			has_sample = true;
		} else {
			wall_ms += (p_wall_ms - wall_ms) * config.smoothing;
			cpu_ms += (p_cpu_ms - cpu_ms) * config.smoothing;
			gpu_ms += (MAX(p_gpu_ms, 0.0f) - gpu_ms) * config.smoothing;
		}
		if (p_gpu_ms > 0.0f) {
			return gpu_ms > p_target_ms * config.miss_factor ? STATE_GPU_LIMITED : STATE_FINE;
		}
		if (wall_ms <= p_target_ms * config.miss_factor) {
			return STATE_FINE;
		}
		return cpu_ms >= wall_ms * config.cpu_share ? STATE_CPU_LIMITED : STATE_GPU_LIMITED;
	}

	// The average frame time. Meaningful as the stand-in for the GPU time in the GPU limited state: the frame takes
	// this long and the CPU is not the reason.
	float get_wall_ms() const { return wall_ms; }
	float get_cpu_ms() const { return cpu_ms; }
};

// Lowers the quality level when the frames stay too slow because of the GPU (see GpuTimeFallback). It never goes up.
// The frames of the first seconds after start, after a step and while the game is not in front are not judged: loading,
// shader compilation, a minimised window and a frame limit would otherwise look like a slow GPU.
class QualityStepDown {
public:
	struct Config {
		float settle_seconds = 3.0f; // Not judged after start or a step.
		float slow_seconds = 2.0f; // GPU limited for this long (counted over judged frames) means a step.
		float hitch_ms = 250.0f; // Frames longer than this are not judged (loading, a level change, a window drag).
		int max_steps = 3;
	};

private:
	Config config;
	GpuTimeFallback judge;
	float settle_left = 0.0f;
	float slow_time = 0.0f;
	int steps = 0;

public:
	void set_config(const Config &p_config) {
		config = p_config;
		settle_left = MAX(settle_left, 0.0f);
	}

	void reset() {
		judge.reset();
		settle_left = config.settle_seconds;
		slow_time = 0.0f;
		steps = 0;
	}

	int get_steps() const { return steps; }

	// Returns true when the level should go down one step. p_judged is false for frames that must not count
	// (window not focused or minimised, shaders compiling, loading). p_gpu_ms is the measured GPU time or 0 or less.
	bool update(float p_delta_seconds, float p_wall_ms, float p_cpu_ms, float p_target_ms, bool p_judged, float p_gpu_ms = -1.0f) {
		if (steps >= config.max_steps) {
			return false;
		}
		if (!p_judged || p_wall_ms > config.hitch_ms) {
			judge.reset();
			slow_time = 0.0f;
			return false;
		}
		if (settle_left > 0.0f) {
			settle_left -= p_delta_seconds;
			judge.reset();
			return false;
		}
		const GpuTimeFallback::State state = judge.update(p_wall_ms, p_cpu_ms, p_target_ms, p_gpu_ms);
		if (state != GpuTimeFallback::STATE_GPU_LIMITED) {
			slow_time = 0.0f;
			return false;
		}
		slow_time += p_delta_seconds;
		if (slow_time < config.slow_seconds) {
			return false;
		}
		steps++;
		slow_time = 0.0f;
		settle_left = config.settle_seconds;
		judge.reset();
		return true;
	}
};
