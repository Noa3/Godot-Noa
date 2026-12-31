/**************************************************************************/
/*  frame_target.h                                                        */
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

// The frame rate a phone or a laptop on battery aims for. A frame target that does not divide the display's refresh
// rate gives uneven frame times (a 40 fps target on a 60 Hz display shows frames for 2 and 1 refreshes in turn), so the
// requested value is moved to the nearest rate that does: a whole part of the refresh rate (60 Hz: 60, 30; 90 Hz: 90,
// 45, 30; 120 Hz: 120, 60, 40, 30; 144 Hz: 144, 72, 48, 36). Plain C++, tested on its own.
namespace FrameTarget {

static constexpr float MIN_TARGET = 29.5f;

// p_requested is what the developer asked for (30, 40 or 60), p_refresh the refresh rate of the display or 0 or less
// when it is unknown. Ties go to the lower rate (less heat).
inline float resolve(float p_requested, float p_refresh) {
	p_requested = MAX(p_requested, MIN_TARGET);
	float candidates[8];
	int count = 0;
	if (p_refresh > 0.0f) {
		for (int divider = 1; divider <= 4; divider++) {
			const float rate = p_refresh / divider;
			if (rate >= MIN_TARGET) {
				candidates[count++] = rate;
			}
		}
	}
	if (count == 0) {
		// Unknown refresh rate (or a very slow display): 30 and 60 are the safe choices.
		candidates[count++] = 60.0f;
		candidates[count++] = 30.0f;
	}
	float best = candidates[0];
	for (int i = 1; i < count; i++) {
		const float distance = Math::abs(candidates[i] - p_requested);
		const float best_distance = Math::abs(best - p_requested);
		if (distance < best_distance - 0.01f || (Math::abs(distance - best_distance) <= 0.01f && candidates[i] < best)) {
			best = candidates[i];
		}
	}
	return best;
}

} // namespace FrameTarget
