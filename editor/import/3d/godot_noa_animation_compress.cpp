/**************************************************************************/
/*  godot_noa_animation_compress.cpp                                      */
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

#include "godot_noa_animation_compress.h"

#include "core/config/project_settings.h"

void GodotNoaAnimationCompress::register_settings() {
	GLOBAL_DEF("godot_noa/animation/compress_on_import", false);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "godot_noa/animation/compress_max_position_error", PROPERTY_HINT_RANGE, "0,1,0.0001,or_greater,suffix:m"), 0.0005);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "godot_noa/animation/compress_max_rotation_error", PROPERTY_HINT_RANGE, "0,10,0.01,suffix:deg"), 0.1);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "godot_noa/animation/compress_max_scale_error", PROPERTY_HINT_RANGE, "0,1,0.0001,or_greater"), 0.001);
}

bool GodotNoaAnimationCompress::is_enabled_in_project() {
	return GLOBAL_GET("godot_noa/animation/compress_on_import");
}

GodotNoaAnimationCompress::Settings GodotNoaAnimationCompress::settings_from_project() {
	Settings s;
	s.max_position_error = GLOBAL_GET("godot_noa/animation/compress_max_position_error");
	s.max_rotation_error_degrees = GLOBAL_GET("godot_noa/animation/compress_max_rotation_error");
	s.max_scale_error = GLOBAL_GET("godot_noa/animation/compress_max_scale_error");
	return s;
}

static bool _is_compressible_type(Animation::TrackType p_type) {
	return p_type == Animation::TYPE_POSITION_3D || p_type == Animation::TYPE_ROTATION_3D || p_type == Animation::TYPE_SCALE_3D || p_type == Animation::TYPE_BLEND_SHAPE;
}

uint64_t GodotNoaAnimationCompress::_estimate_raw_bytes(const Ref<Animation> &p_animation) {
	// Every key holds time and transition (4 bytes each) and the value.
	uint64_t bytes = 0;
	for (int i = 0; i < p_animation->get_track_count(); i++) {
		const Animation::TrackType type = p_animation->track_get_type(i);
		if (!_is_compressible_type(type) || p_animation->track_is_compressed(i)) {
			continue;
		}
		uint64_t value = 12; // Vector3.
		if (type == Animation::TYPE_ROTATION_3D) {
			value = 16;
		} else if (type == Animation::TYPE_BLEND_SHAPE) {
			value = 4;
		}
		bytes += uint64_t(p_animation->track_get_key_count(i)) * (8 + value);
	}
	return bytes;
}

uint32_t GodotNoaAnimationCompress::_guess_fps(const Ref<Animation> &p_animation) {
	// Keys are stored on a frame grid; take the coarsest common frame rate on which all keys sit.
	static const uint32_t candidates[] = { 24, 30, 60, 120 };
	for (uint32_t fps : candidates) {
		bool fits = true;
		for (int i = 0; i < p_animation->get_track_count() && fits; i++) {
			if (!_is_compressible_type(p_animation->track_get_type(i)) || p_animation->track_is_compressed(i)) {
				continue;
			}
			const int count = p_animation->track_get_key_count(i);
			const int step = MAX(1, count / 64);
			for (int k = 0; k < count; k += step) {
				const double frame = p_animation->track_get_key_time(i, k) * fps;
				if (Math::abs(frame - Math::round(frame)) > 0.02) {
					fits = false;
					break;
				}
			}
		}
		if (fits) {
			return fps;
		}
	}
	return 120;
}

GodotNoaAnimationCompress::Candidate GodotNoaAnimationCompress::_measure_error(const Ref<Animation> &p_original, const Ref<Animation> &p_compressed) {
	Candidate worst;
	for (int i = 0; i < p_original->get_track_count(); i++) {
		const Animation::TrackType type = p_original->track_get_type(i);
		if (!_is_compressible_type(type)) {
			continue;
		}
		const int count = p_original->track_get_key_count(i);
		if (count == 0) {
			continue;
		}
		// Look at every key time and the middle between two keys; at most about 400 places per track.
		const int step = MAX(1, count / 200);
		for (int k = 0; k < count; k += step) {
			for (int half = 0; half < 2; half++) {
				double t = p_original->track_get_key_time(i, k);
				if (half == 1) {
					if (k + 1 >= count) {
						break;
					}
					t = (t + p_original->track_get_key_time(i, k + 1)) * 0.5;
				}
				switch (type) {
					case Animation::TYPE_POSITION_3D: {
						const Vector3 a = p_original->position_track_interpolate(i, t);
						const Vector3 b = p_compressed->position_track_interpolate(i, t);
						worst.error_position = MAX(worst.error_position, a.distance_to(b));
					} break;
					case Animation::TYPE_ROTATION_3D: {
						const Quaternion a = p_original->rotation_track_interpolate(i, t);
						const Quaternion b = p_compressed->rotation_track_interpolate(i, t);
						worst.error_rotation_deg = MAX(worst.error_rotation_deg, Math::rad_to_deg(a.angle_to(b)));
					} break;
					case Animation::TYPE_SCALE_3D: {
						const Vector3 a = p_original->scale_track_interpolate(i, t);
						const Vector3 b = p_compressed->scale_track_interpolate(i, t);
						worst.error_scale = MAX(worst.error_scale, a.distance_to(b));
					} break;
					default: {
						const float a = p_original->blend_shape_track_interpolate(i, t);
						const float b = p_compressed->blend_shape_track_interpolate(i, t);
						worst.error_blend = MAX(worst.error_blend, Math::abs(a - b));
					} break;
				}
			}
		}
	}
	return worst;
}

GodotNoaAnimationCompress::Result GodotNoaAnimationCompress::compress_checked(const Ref<Animation> &p_animation, const Settings &p_settings) {
	Result result;
	ERR_FAIL_COND_V(p_animation.is_null(), result);

	result.raw_bytes = _estimate_raw_bytes(p_animation);
	if (result.raw_bytes == 0) {
		result.reason = "no bone or blend shape keys";
		return result;
	}
	if (result.raw_bytes < p_settings.min_raw_bytes) {
		result.reason = "too small to matter";
		return result;
	}

	const uint32_t fps = _guess_fps(p_animation);
	Ref<Animation> original = p_animation->duplicate();

	// Try a few page sizes; keep the smallest one that stays inside the error limits.
	static const uint32_t page_sizes_kb[] = { 64, 32, 16 };
	uint32_t best_page = 0;
	uint64_t best_size = 0;
	Candidate best_error;
	String last_failure = "the error check failed for every page size";
	for (uint32_t page_kb : page_sizes_kb) {
		Ref<Animation> trial = original->duplicate();
		trial->compress(page_kb * 1024, fps);
		const uint64_t size = trial->get_compressed_data_size();
		if (size == 0) {
			last_failure = "nothing to compress";
			continue;
		}
		if (size > uint64_t(result.raw_bytes * (1.0 - p_settings.min_saving))) {
			last_failure = "the compressed keys are not smaller";
			continue;
		}
		const Candidate error = _measure_error(original, trial);
		if (error.error_position > p_settings.max_position_error || error.error_rotation_deg > p_settings.max_rotation_error_degrees || error.error_scale > p_settings.max_scale_error || error.error_blend > p_settings.max_blend_shape_error) {
			last_failure = "the error check failed for every page size";
			continue;
		}
		if (best_page == 0 || size < best_size) {
			best_page = page_kb;
			best_size = size;
			best_error = error;
		}
	}
	if (best_page == 0) {
		result.reason = last_failure;
		return result;
	}

	p_animation->compress(best_page * 1024, fps);
	result.compressed = true;
	result.compressed_bytes = best_size;
	result.fps = fps;
	result.page_kb = best_page;
	result.max_position_error = best_error.error_position;
	result.max_rotation_error_degrees = best_error.error_rotation_deg;
	result.max_scale_error = best_error.error_scale;
	return result;
}
