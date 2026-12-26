/**************************************************************************/
/*  dynamic_resolution_controller.h                                       */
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

// Decides the 3D resolution scale from measured GPU frame times. No engine calls, so it can be tested alone.
//
// GPU time grows about with the number of pixels, so with scale s it is roughly proportional to s * s.
// The controller smooths the measured time, lowers the scale quickly when the smoothed time is over the
// target and raises it slowly by one step when there is room for it. Scales are multiples of the step to
// avoid reallocating the render buffers for tiny changes.
class DynamicResolutionController {
public:
	struct Config {
		float target_ms = 16.6f; // Wanted GPU time per frame.
		float min_scale = 0.5f;
		float max_scale = 1.0f;
		float step = 0.05f; // Scale changes are multiples of this.
		float raise_margin = 0.85f; // The scale is only raised when the predicted time stays under target * margin.
		int lower_cooldown_frames = 4; // Frames to wait after any change before lowering again.
		int raise_cooldown_frames = 45; // Frames to wait after any change before raising.
		float smoothing = 0.2f; // Weight of a new sample in the smoothed time.
		float spike_limit = 1.5f; // Samples above target * limit (shader compile, loading) count as target * limit, so one hitch cannot move the scale.
	};

private:
	Config config;
	float scale = 1.0f;
	float smoothed_ms = 0.0f;
	bool has_sample = false;
	int frames_since_change = 0;

	float _quantize_down(float p_scale) const {
		const float steps = Math::floor(p_scale / config.step + 0.0001f);
		return steps * config.step;
	}

	float _clamp(float p_scale) const {
		return CLAMP(p_scale, config.min_scale, config.max_scale);
	}

public:
	void set_config(const Config &p_config) {
		config = p_config;
		config.step = MAX(config.step, 0.01f);
		config.min_scale = CLAMP(config.min_scale, 0.1f, 1.0f);
		config.max_scale = CLAMP(config.max_scale, config.min_scale, 2.0f);
		config.target_ms = MAX(config.target_ms, 1.0f);
		scale = _clamp(scale);
	}
	const Config &get_config() const { return config; }

	void reset(float p_scale) {
		scale = _clamp(p_scale);
		smoothed_ms = 0.0f;
		has_sample = false;
		frames_since_change = 0;
	}

	float get_scale() const { return scale; }
	float get_smoothed_ms() const { return smoothed_ms; }

	// Feed one measured GPU time (milliseconds, the frame that was rendered at the current scale). Returns
	// the scale to use for the next frame.
	float update(float p_gpu_ms) {
		const float sample = MIN(p_gpu_ms, config.target_ms * config.spike_limit);
		if (!has_sample) {
			smoothed_ms = sample;
			has_sample = true;
		} else {
			smoothed_ms += (sample - smoothed_ms) * config.smoothing;
		}
		frames_since_change++;

		if (smoothed_ms > config.target_ms && frames_since_change >= config.lower_cooldown_frames) {
			// Time is about proportional to scale squared: scale by sqrt(target / time) to land on the target.
			const float wanted = scale * Math::sqrt(config.target_ms / smoothed_ms);
			float next = _clamp(_quantize_down(wanted));
			if (next >= scale) {
				next = _clamp(scale - config.step); // Always make progress while over the target.
			}
			if (next < scale) {
				_set_scale(next);
			}
		} else if (smoothed_ms < config.target_ms * config.raise_margin && scale < config.max_scale && frames_since_change >= config.raise_cooldown_frames) {
			const float next = _clamp(scale + config.step);
			const float ratio = next / scale;
			const float predicted = smoothed_ms * ratio * ratio;
			if (predicted < config.target_ms * config.raise_margin) {
				_set_scale(next);
			}
		}
		return scale;
	}

private:
	void _set_scale(float p_scale) {
		const float ratio = p_scale / scale;
		// Keep the smoothed time meaningful for the new scale.
		smoothed_ms *= ratio * ratio;
		scale = p_scale;
		frames_since_change = 0;
	}
};
