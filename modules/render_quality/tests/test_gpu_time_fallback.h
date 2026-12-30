/**************************************************************************/
/*  test_gpu_time_fallback.h                                              */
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

#include "servers/rendering/gpu_time_fallback.h"
#include "tests/test_macros.h"

// Simulated frame times, since the cloud has no GPU. Every frame is {wall ms, cpu ms}; 60 fps means 16.67 ms wanted.

namespace TestGpuTimeFallback {

static const float TARGET_60 = 1000.0f / 60.0f;

// Runs p_seconds of frames of p_wall / p_cpu and returns how many steps down were asked for.
static int run(QualityStepDown &p_step, float p_seconds, float p_wall, float p_cpu, float p_target = TARGET_60, bool p_judged = true, float p_gpu = -1.0f) {
	int steps = 0;
	float t = 0.0f;
	while (t < p_seconds) {
		if (p_step.update(p_wall / 1000.0f, p_wall, p_cpu, p_target, p_judged, p_gpu)) {
			steps++;
		}
		t += p_wall / 1000.0f;
	}
	return steps;
}

TEST_CASE("[GpuTimeFallback] A fast frame is fine, a slow one is judged by its CPU share") {
	GpuTimeFallback judge;
	for (int i = 0; i < 100; i++) {
		CHECK(judge.update(16.7f, 4.0f, TARGET_60) == GpuTimeFallback::STATE_FINE); // Vsync holds it at 60.
	}
	GpuTimeFallback gpu;
	GpuTimeFallback::State state = GpuTimeFallback::STATE_FINE;
	for (int i = 0; i < 100; i++) {
		state = gpu.update(33.0f, 5.0f, TARGET_60); // 30 fps, the CPU explains 15 %.
	}
	CHECK(state == GpuTimeFallback::STATE_GPU_LIMITED);
	CHECK(gpu.get_wall_ms() == doctest::Approx(33.0f).epsilon(0.02));
	GpuTimeFallback cpu;
	for (int i = 0; i < 100; i++) {
		state = cpu.update(33.0f, 25.0f, TARGET_60); // The game's own code takes 25 of 33 ms.
	}
	CHECK(state == GpuTimeFallback::STATE_CPU_LIMITED);
}

TEST_CASE("[GpuTimeFallback] A measured GPU time wins over the CPU share") {
	GpuTimeFallback judge;
	GpuTimeFallback::State state = GpuTimeFallback::STATE_FINE;
	for (int i = 0; i < 100; i++) {
		state = judge.update(33.0f, 30.0f, TARGET_60, 28.0f); // CPU heavy, but the GPU alone misses the target.
	}
	CHECK(state == GpuTimeFallback::STATE_GPU_LIMITED);
	judge.reset();
	for (int i = 0; i < 100; i++) {
		state = judge.update(16.7f, 5.0f, TARGET_60, 9.0f);
	}
	CHECK(state == GpuTimeFallback::STATE_FINE);
}

TEST_CASE("[QualityStepDown] Steps down when the GPU keeps the frames below the target") {
	QualityStepDown step;
	step.reset();
	// Settle time first, then 2 s of slow frames. 30 fps with little CPU.
	CHECK(run(step, 3.0f, 33.0f, 5.0f) == 0);
	CHECK(run(step, 1.0f, 33.0f, 5.0f) == 0);
	CHECK(run(step, 2.0f, 33.0f, 5.0f) == 1);
	CHECK(step.get_steps() == 1);
	// After the step the same settle time applies again.
	CHECK(run(step, 2.5f, 33.0f, 5.0f) == 0);
}

TEST_CASE("[QualityStepDown] Does nothing for a CPU limited game, a fast game or short dips") {
	QualityStepDown step;
	step.reset();
	CHECK(run(step, 20.0f, 33.0f, 28.0f) == 0); // Slow code.
	step.reset();
	CHECK(run(step, 20.0f, 16.7f, 4.0f) == 0); // 60 fps.
	step.reset();
	CHECK(run(step, 20.0f, 6.7f, 3.0f, 1000.0f / 150.0f) == 0); // 150 fps on a 240 Hz display with target 150.
	// A game that runs at 150 fps against the default 60 target is far above it.
	step.reset();
	CHECK(run(step, 20.0f, 6.7f, 3.0f) == 0);
	// Dips: a slow second now and then does not add up.
	step.reset();
	run(step, 3.0f, 16.7f, 4.0f);
	int steps = 0;
	for (int i = 0; i < 10; i++) {
		steps += run(step, 1.0f, 40.0f, 5.0f);
		steps += run(step, 1.0f, 16.7f, 4.0f);
	}
	CHECK(steps == 0);
}

TEST_CASE("[QualityStepDown] A frame limit lowers the wanted frame time") {
	QualityStepDown step;
	step.reset();
	// Capped at 30 fps by the game: the wanted time is 33.3 ms, so 33 ms frames are fine.
	CHECK(run(step, 20.0f, 33.0f, 5.0f, 1000.0f / 30.0f) == 0);
	// Vsync at half rate on a 60 target: 33 ms frames are slow.
	step.reset();
	CHECK(run(step, 10.0f, 33.0f, 5.0f, TARGET_60) >= 1);
}

TEST_CASE("[QualityStepDown] Frames of a window that is not in front or that hitch are not judged") {
	QualityStepDown step;
	step.reset();
	CHECK(run(step, 30.0f, 33.0f, 5.0f, TARGET_60, false) == 0); // Unfocused or minimised.
	step.reset();
	CHECK(run(step, 30.0f, 400.0f, 5.0f) == 0); // Loading.
}

TEST_CASE("[QualityStepDown] Stops after the maximum number of steps") {
	QualityStepDown step;
	step.reset();
	int steps = 0;
	for (int i = 0; i < 10; i++) {
		steps += run(step, 6.0f, 50.0f, 5.0f);
	}
	CHECK(steps == 3);
}

TEST_CASE("[QualityStepDown] With a measured GPU time the CPU does not matter") {
	QualityStepDown step;
	step.reset();
	CHECK(run(step, 7.0f, 33.0f, 30.0f, TARGET_60, true, 25.0f) == 1);
	step.reset();
	CHECK(run(step, 20.0f, 16.7f, 5.0f, TARGET_60, true, 9.0f) == 0);
}

} // namespace TestGpuTimeFallback
