/**************************************************************************/
/*  renderer_scene_occlusion_cull.cpp                                     */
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

#include "renderer_scene_occlusion_cull.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "servers/rendering/rendering_server.h"

RendererSceneOcclusionCull *RendererSceneOcclusionCull::singleton = nullptr;

bool RendererSceneOcclusionCull::HZBuffer::occlusion_jitter_enabled = false;

OcclusionCullGuard::Settings OcclusionCullGuard::Settings::load() {
	Settings settings;
	settings.enabled = GLOBAL_GET("rendering/occlusion_culling/guard/enabled");
	settings.max_cost_ms = GLOBAL_GET("rendering/occlusion_culling/guard/max_cost_ms");
	settings.saved_cost_per_object_us = GLOBAL_GET("rendering/occlusion_culling/guard/saved_cost_per_object_us");
	settings.retry_seconds = GLOBAL_GET("rendering/occlusion_culling/guard/retry_seconds");
	return settings;
}

void OcclusionCullGuard::end_update(uint64_t p_usec) {
	last_update_us = p_usec;
}

bool OcclusionCullGuard::begin_frame(const Settings &p_settings, uint64_t p_now_msec) {
	// Take the counters of the previous frame in any case, so they cannot pile up.
	const uint32_t tested = frame_tested.get();
	const uint32_t culled = frame_culled.get();
	frame_tested.sub(tested);
	frame_culled.sub(culled);

	if (!p_settings.enabled) {
		state = STATE_OFF;
		reason = REASON_NONE;
		ran_last_frame = false;
		return true;
	}

	if (no_occluders) {
		// Nothing to measure. The module only checks cheaply whether occluders appeared.
		state = STATE_NO_OCCLUDERS;
		window_frames = 0;
		window_update_us = window_tested = window_culled = 0;
		ran_last_frame = false;
		return true;
	}

	if (state == STATE_OFF || state == STATE_NO_OCCLUDERS) {
		state = STATE_ACTIVE;
		window_frames = 0;
		window_update_us = window_tested = window_culled = 0;
	}

	if (state == STATE_PAUSED) {
		if (p_now_msec < resume_at_msec) {
			ran_last_frame = false;
			return false;
		}
		// Time for a trial run: measure a full window again.
		state = STATE_ACTIVE;
		window_frames = 0;
		window_update_us = window_tested = window_culled = 0;
		ran_last_frame = false;
	}

	if (ran_last_frame) {
		window_frames++;
		window_update_us += last_update_us;
		window_tested += tested;
		window_culled += culled;
		if (window_frames >= WINDOW_FRAMES) {
			_evaluate(p_settings);
			if (state == STATE_PAUSED) {
				// Time-based back off: 5 s, 10 s, 20 s, ... up to MAX_BACKOFF_FACTOR times the base.
				resume_at_msec = p_now_msec + uint64_t(p_settings.retry_seconds * backoff * 1000.0f);
				ran_last_frame = false;
				return false;
			}
		}
	}

	ran_last_frame = true;
	return true;
}

void OcclusionCullGuard::_evaluate(const Settings &p_settings) {
	const float frames = float(window_frames);
	const float update_us = float(window_update_us) / frames;
	const float avg_tested = float(window_tested) / frames;
	const float avg_culled = float(window_culled) / frames;

	const float cost_us = update_us + avg_tested * TEST_COST_US;
	const float saving_us = avg_culled * p_settings.saved_cost_per_object_us;

	info_cost_us = cost_us;
	info_saving_us = saving_us;
	info_tested = avg_tested;
	info_culled = avg_culled;

	window_frames = 0;
	window_update_us = window_tested = window_culled = 0;

	if (cost_us > p_settings.max_cost_ms * 1000.0f) {
		reason = REASON_TOO_EXPENSIVE;
	} else if (saving_us < cost_us) {
		reason = REASON_NOT_WORTH;
	} else {
		reason = REASON_NONE;
		backoff = 1.0f;
		return;
	}

	state = STATE_PAUSED;
	pause_count++;
	if (pause_count > 1) {
		backoff = MIN(backoff * 2.0f, MAX_BACKOFF_FACTOR);
	}
	print_verbose(vformat("Occlusion culling paused (%s): cost %.2f ms, estimated saving %.2f ms, %.0f of %.0f tested objects occluded. Retrying in %.0f s.",
			reason == REASON_TOO_EXPENSIVE ? "too expensive" : "not worth it", cost_us / 1000.0f, saving_us / 1000.0f, avg_culled, avg_tested, p_settings.retry_seconds * backoff));
}

Dictionary OcclusionCullGuard::get_info() const {
	static const char *state_names[] = { "off", "active", "paused", "no_occluders" };
	static const char *reason_names[] = { "none", "too_expensive", "not_worth" };

	Dictionary info;
	info["state"] = state_names[state];
	info["pause_reason"] = reason_names[reason];
	info["pause_count"] = pause_count;
	info["update_cost_us"] = info_cost_us;
	info["estimated_saving_us"] = info_saving_us;
	info["tested_objects"] = info_tested;
	info["occluded_objects"] = info_culled;
	return info;
}

void RendererSceneOcclusionCull::HZBuffer::clear() {
	if (sizes.is_empty()) {
		return; // Already cleared
	}

	data.clear();
	sizes.clear();
	mips.clear();

	debug_data.clear();
	if (debug_image.is_valid()) {
		debug_image.unref();
	}

	ERR_FAIL_NULL(RenderingServer::get_singleton());
	RS::get_singleton()->free_rid(debug_texture);
}

void RendererSceneOcclusionCull::HZBuffer::resize(const Size2i &p_size) {
	occlusion_buffer_size = p_size;

	if (p_size == Size2i()) {
		clear();
		return;
	}

	if (!sizes.is_empty() && p_size == sizes[0]) {
		return; // Size didn't change
	}

	int mip_count = 0;
	int data_size = 0;
	int w = p_size.x;
	int h = p_size.y;

	while (true) {
		data_size += h * w;

		w = MAX(1, w >> 1);
		h = MAX(1, h >> 1);

		mip_count++;

		if (w == 1U && h == 1U) {
			data_size += 1U;
			mip_count++;
			break;
		}
	}

	data.resize(data_size);
	mips.resize(mip_count);
	sizes.resize(mip_count);

	w = p_size.x;
	h = p_size.y;
	float *ptr = data.ptr();

	for (int i = 0; i < mip_count; i++) {
		sizes[i] = Size2i(w, h);
		mips[i] = ptr;

		ptr = &ptr[w * h];
		w = MAX(1, w >> 1);
		h = MAX(1, h >> 1);
	}

	for (int i = 0; i < data_size; i++) {
		data[i] = FLT_MAX;
	}

	debug_data.resize(sizes[0].x * sizes[0].y);
	if (debug_texture.is_valid()) {
		RS::get_singleton()->free_rid(debug_texture);
		debug_texture = RID();
	}
}

void RendererSceneOcclusionCull::HZBuffer::update_mips() {
	// Keep this up to date as a local to be used for occlusion timers.
	occlusion_frame = Engine::get_singleton()->get_frames_drawn();

	if (sizes.is_empty()) {
		return;
	}

	for (uint32_t mip = 1; mip < mips.size(); mip++) {
		for (int y = 0; y < sizes[mip].y; y++) {
			for (int x = 0; x < sizes[mip].x; x++) {
				int prev_x = x * 2;
				int prev_y = y * 2;

				int prev_w = sizes[mip - 1].width;
				int prev_h = sizes[mip - 1].height;

				bool odd_w = (prev_w % 2) != 0;
				bool odd_h = (prev_h % 2) != 0;

#define CHECK_OFFSET(xx, yy) max_depth = MAX(max_depth, mips[mip - 1][MIN(prev_h - 1, prev_y + (yy)) * prev_w + MIN(prev_w - 1, prev_x + (xx))])

				float max_depth = mips[mip - 1][prev_y * sizes[mip - 1].x + prev_x];
				CHECK_OFFSET(0, 1);
				CHECK_OFFSET(1, 0);
				CHECK_OFFSET(1, 1);

				if (odd_w) {
					CHECK_OFFSET(2, 0);
					CHECK_OFFSET(2, 1);
				}

				if (odd_h) {
					CHECK_OFFSET(0, 2);
					CHECK_OFFSET(1, 2);
				}

				if (odd_w && odd_h) {
					CHECK_OFFSET(2, 2);
				}

				mips[mip][y * sizes[mip].x + x] = max_depth;
#undef CHECK_OFFSET
			}
		}
	}
}

RID RendererSceneOcclusionCull::HZBuffer::get_debug_texture() {
	if (sizes.is_empty() || sizes[0] == Size2i()) {
		return RID();
	}

	if (debug_image.is_null()) {
		debug_image.instantiate();
	}

	unsigned char *ptrw = debug_data.ptrw();
	for (int i = 0; i < debug_data.size(); i++) {
		ptrw[i] = MIN(Math::log(1.0 + mips[0][i]) / Math::log(1.0 + debug_tex_range), 1.0) * 255;
	}

	debug_image->set_data(sizes[0].x, sizes[0].y, false, Image::FORMAT_L8, debug_data);

	if (debug_texture.is_null()) {
		debug_texture = RS::get_singleton()->texture_2d_create(debug_image);
	} else {
		RenderingServer::get_singleton()->texture_2d_update(debug_texture, debug_image);
	}

	return debug_texture;
}

#ifdef DEBUG_ENABLED
Ref<Image> RendererSceneOcclusionCull::HZBuffer::make_debug_image(int p_mip, float p_range) const {
	if (p_mip < 0 || p_mip >= (int)mips.size() || sizes[p_mip].x <= 0 || sizes[p_mip].y <= 0) {
		return Ref<Image>();
	}
	const Size2i size = sizes[p_mip];
	const float scale = 1.0f / Math::log(1.0f + MAX(p_range, 1.0f));
	Vector<uint8_t> pixels;
	pixels.resize(size.x * size.y);
	uint8_t *ptrw = pixels.ptrw();
	for (int i = 0; i < size.x * size.y; i++) {
		const float distance = mips[p_mip][i];
		// Empty texels (nothing was drawn there) keep the largest value and come out white.
		ptrw[i] = distance >= FLT_MAX * 0.5f ? 255 : (uint8_t)(CLAMP(Math::log(1.0f + MAX(distance, 0.0f)) * scale, 0.0f, 1.0f) * 255.0f);
	}
	return Image::create_from_data(size.x, size.y, false, Image::FORMAT_L8, pixels);
}
#endif
