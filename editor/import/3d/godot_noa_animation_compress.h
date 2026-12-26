/**************************************************************************/
/*  godot_noa_animation_compress.h                                        */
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

#include "core/object/ref_counted.h"
#include "scene/resources/animation.h"

// Godot-Noa: compresses the bone tracks of an imported animation (16 bit keys in small pages) when, and only when,
// a check against the original keys stays inside the allowed error. See docs/godot-noa/MEMORY.md.
class GodotNoaAnimationCompress {
public:
	struct Settings {
		float max_position_error = 0.0005; // In scene units (metres).
		float max_rotation_error_degrees = 0.1;
		float max_scale_error = 0.001;
		float max_blend_shape_error = 0.001;
		uint32_t min_raw_bytes = 4096; // Animations smaller than this are left alone.
		float min_saving = 0.1; // The result must be at least this much smaller.
	};

	struct Result {
		bool compressed = false;
		String reason; // Why it was left alone.
		uint64_t raw_bytes = 0; // Estimated size of the keys before.
		uint64_t compressed_bytes = 0;
		uint32_t fps = 0;
		uint32_t page_kb = 0;
		float max_position_error = 0;
		float max_rotation_error_degrees = 0;
		float max_scale_error = 0;
	};

	static Settings settings_from_project();
	static void register_settings();
	static bool is_enabled_in_project();

	// Compresses p_animation in place if the check passes; otherwise the animation stays as it was.
	static Result compress_checked(const Ref<Animation> &p_animation, const Settings &p_settings);

private:
	struct Candidate {
		float error_position = 0;
		float error_rotation_deg = 0;
		float error_scale = 0;
		float error_blend = 0;
	};
	static uint64_t _estimate_raw_bytes(const Ref<Animation> &p_animation);
	static uint32_t _guess_fps(const Ref<Animation> &p_animation);
	static Candidate _measure_error(const Ref<Animation> &p_original, const Ref<Animation> &p_compressed);
};
