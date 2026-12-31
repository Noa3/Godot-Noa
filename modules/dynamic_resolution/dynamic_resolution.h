/**************************************************************************/
/*  dynamic_resolution.h                                                  */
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

#include "dynamic_resolution_controller.h"

#include "core/object/object.h"
#include "servers/rendering/gpu_time_fallback.h"

class Viewport;

// Keeps the GPU time of the main viewport near a target by changing the 3D resolution scale.
//
// Off unless the project setting "rendering/scaling_3d/dynamic_resolution/enabled" is on or a script
// calls DynamicResolution.set_enabled(true). It only changes `scaling_3d_scale` of the root viewport, and
// puts back the value it found when it is switched off.
class DynamicResolution : public Object {
	GDCLASS(DynamicResolution, Object);

	static DynamicResolution *singleton;

	bool started = false;
	bool enabled = false;
	bool measuring = false;
	bool gpu_timing_available = true;
	int missing_samples = 0;
	// Without GPU times the frame time and the CPU time are judged instead (see GpuTimeFallback): the scale only goes
	// down, when the frames miss the target because of the GPU.
	GpuTimeFallback wall_fallback;
	uint64_t last_ticks = 0;
	float user_scale = 1.0f; // The scale the player or the project chose, the upper limit.
	float last_applied = 1.0f; // The last value this class wrote to the viewport.
	float scale_cap = 0.0f; // Upper limit set by another system, 0 = none.
	float target_fps = 60.0f;
	DynamicResolutionController controller;
	DynamicResolutionController::Config config;

	void _start();
	void _apply_config();
	void _update();
	void _apply_scale(Viewport *p_viewport, float p_scale);
	void _refresh_limits();

protected:
	static void _bind_methods();

public:
	static DynamicResolution *get_singleton() { return singleton; }
	static void idle_callback();

	void set_enabled(bool p_enabled);
	bool is_enabled() const;

	void set_target_fps(float p_fps);
	float get_target_fps() const;

	void set_min_scale(float p_scale);
	float get_min_scale() const;

	void set_max_scale(float p_scale);
	float get_max_scale() const;

	void set_step(float p_step);
	float get_step() const;

	void set_scale_cap(float p_scale);
	float get_scale_cap() const;
	float get_user_scale() const;

	float get_current_scale() const;
	float get_smoothed_gpu_time() const;
	bool is_gpu_timing_available() const;
	bool is_using_frame_time() const;

	DynamicResolution();
	~DynamicResolution();
};
