/**************************************************************************/
/*  post_process_depth_of_field.h                                         */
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

#include "post_process_screen_effect.h"

#include "core/os/mutex.h"

// Depth of field with a near and a far field as a compositor effect after anti-aliasing and upscaling (before tone mapping), see
// post_process_depth_of_field.glsl for the method. Internal: PostProcess creates one per camera while a volume asks for the
// layered method, and feeds it the blended settings every frame.
class PostProcessDepthOfFieldEffect : public PostProcessScreenEffect {
	GDCLASS(PostProcessDepthOfFieldEffect, PostProcessScreenEffect);

public:
	struct Settings {
		// Physical lens (see PostProcessDepthOfField).
		bool range_mode = false;
		float focus_distance = 10.0f; // m
		float focal_length = 50.0f; // mm
		float aperture = 2.8f; // f-stop
		// Range mode, all in meters; blur_radius is the largest radius as a fraction of the image width.
		float far_start = 10.0f;
		float far_end = 15.0f;
		float near_start = 2.0f;
		float near_end = 1.0f;
		bool far_enabled = true;
		bool near_enabled = false;
		float range_radius = 0.01f;
		float intensity = 1.0f;
		// The largest blur radius as a fraction of the image width, and the samples of each field.
		float max_radius = 0.025f;
		int samples = 32;
		// The opening of the lens: 0 (or less than 4) blades is a circle. The shape has the area of the circle, so the blur
		// keeps its strength.
		int blade_count = 0;
		float blade_curvature = 0.0f; // 0 straight blades, 1 round.
		float blade_rotation = 0.0f; // Radians.
		// Small bright spots are spread as discs of their own (see the glsl): the most of them per frame, how bright a pixel has
		// to be, and a factor on the light of the disc.
		int max_highlights = 0;
		float highlight_threshold = 4.0f;
		float highlight_intensity = 1.0f;
	};

private:
	// Matches FrameData in post_process_depth_of_field.glsl (std140).
	struct FrameData {
		float inv_projection[16];
		float sizes[4];
		float lens[4];
		float ranges[4];
		float limits[4];
		int32_t config[4];
		float shape[4];
		float highlights[4];
	};

	// The most sprites there is room for (the buffers are made for this many; a quality sets how many are used).
	static constexpr int MAX_HIGHLIGHTS = 2048;

	// Render thread, one of each per view. The list of sprites of a frame (see the glsl) and the accumulation buffer of the discs.
	LocalVector<RID> sprite_buffers;
	LocalVector<RID> accumulation_buffers;
	Size2i accumulation_size;

	void _ensure_highlight_buffers(uint32_t p_view_count, const Size2i &p_half_size);

	Mutex mutex; // The settings are set on the main thread and read on the render thread.
	Settings settings;

protected:
	static void _bind_methods();
	virtual void _render_frame(const FrameContext &p_frame) override;

public:
	void set_settings(const Settings &p_settings);

	PostProcessDepthOfFieldEffect();
	~PostProcessDepthOfFieldEffect();
};
