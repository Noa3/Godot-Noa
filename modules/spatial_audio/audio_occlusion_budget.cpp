/**************************************************************************/
/*  audio_occlusion_budget.cpp                                            */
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

#include "audio_occlusion_budget.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/math/math_funcs.h"

void AudioOcclusionBudget::_begin_frame() {
	const uint64_t now = Engine::get_singleton()->get_physics_frames();
	if (now == frame) {
		return;
	}
	if (frame != UINT64_MAX) {
		// The sound is updated once per mix, not once per physics frame, so measure how far apart the updates are.
		const float gap = CLAMP((float)(now - frame), 1.0f, 60.0f);
		frames_between_updates += (gap - frames_between_updates) * 0.1f;
	}
	frame = now;
	used = 0;
	used_for_refresh = 0;
}

bool AudioOcclusionBudget::try_use(int p_queries, bool p_refresh) {
	_begin_frame();
	const int budget = MAX(1, (int)GLOBAL_GET_CACHED(int, "audio/occlusion/max_queries_per_frame"));
	if (used > 0) {
		if (used + p_queries > budget) {
			return false;
		}
		// Sounds that have no value yet come first: refreshing known values may use half of the budget only.
		if (p_refresh && used_for_refresh + p_queries > MAX(1, budget / 2)) {
			return false;
		}
	}
	// The first update of a frame always goes through, so a tiny budget cannot starve everything.
	used += p_queries;
	if (p_refresh) {
		used_for_refresh += p_queries;
	}
	return true;
}

int AudioOcclusionBudget::get_update_interval(int p_queries_per_update) {
	const int refresh_budget = MAX(1, (int)GLOBAL_GET_CACHED(int, "audio/occlusion/max_queries_per_frame") / 2);
	// How many updates one call frame can do, and how many frames lie between two call frames.
	const int64_t per_call = MAX((int64_t)1, (int64_t)refresh_budget / MAX(1, p_queries_per_update));
	const int64_t calls_needed = ((int64_t)node_count + per_call - 1) / per_call;
	return (int)CLAMP((int64_t)Math::ceil(calls_needed * frames_between_updates), (int64_t)1, (int64_t)600);
}
