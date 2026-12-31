/**************************************************************************/
/*  post_process_screen_effect.h                                          */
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

#include "core/templates/local_vector.h"
#include "scene/resources/compositor.h"
#include "servers/rendering/rendering_device.h"

class RenderDataRD;
class RenderSceneBuffersRD;
class RenderSceneDataRD;

// Base of the post-processing effects that work on the finished picture: they run after anti-aliasing and upscaling (the
// POST_UPSCALE callback) and before tone mapping, on the colour image at the output resolution. It does what they have in common:
// one uniform buffer per view, compute passes with sampled inputs and storage outputs, and the way back into the colour buffer
// (the Mobile renderer makes it without storage support, so the result is drawn back with a raster copy).
// Internal: PostProcess creates the effects and feeds them their settings.
class PostProcessScreenEffect : public CompositorEffect {
	GDCLASS(PostProcessScreenEffect, CompositorEffect);

	LocalVector<RID> frame_buffers; // Render thread. One uniform buffer per view.
	uint32_t frame_data_size = 0;

	static void _free_buffers(const Array &p_buffers);
	void _render(int p_effect_callback_type, const RenderData *p_render_data);

protected:
	// What _render_frame gets: the pieces of the renderer's frame an effect needs.
	struct FrameContext {
		RenderDataRD *render_data = nullptr;
		Ref<RenderSceneBuffersRD> buffers;
		RenderSceneDataRD *scene_data = nullptr;
		uint64_t frame_number = 0;
	};

	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;

	// Called on the render thread once per view set and frame, in the callback of the renderer.
	virtual void _render_frame(const FrameContext &p_frame) = 0;

	// The size of the uniform buffer every view gets (set once, by the constructor of the effect).
	void _set_frame_data_size(uint32_t p_size) { frame_data_size = p_size; }
	// Makes sure there is a uniform buffer for each of p_view_count views.
	void _ensure_frame_buffers(uint32_t p_view_count);
	RID _get_frame_buffer(uint32_t p_view) const { return frame_buffers[p_view]; }
	void _update_frame_buffer(uint32_t p_view, const void *p_data);

	// One compute pass. Set 0: the inputs as sampled textures from binding 0 on (those whose bit is set in p_linear_mask are
	// filtered, the others nearest), set 1: the outputs as storage images from binding 0 on, set 2: the view's uniform buffer.
	// p_size is the size of the output in pixels; the shader has a work group of 8 x 8.
	// p_buffers are storage buffers in set 3 from binding 0 on (left out when the shader has none), p_groups_x_override a
	// dispatch of that many groups in x and one in y instead of one for every output pixel (for passes that work on a list).
	void _run_pass(RID p_shader, RID p_pipeline, const Vector<RID> &p_inputs, uint32_t p_linear_mask, const Vector<RID> &p_outputs, RID p_frame_buffer, const Size2i &p_size, const Vector<RID> &p_buffers = Vector<RID>(), int p_groups_x_override = 0);

	// True when the colour buffer cannot be written by a compute shader (the Mobile renderer): then results are drawn back.
	bool _needs_write_back(const Ref<RenderSceneBuffersRD> &p_buffers) const;
	// Draws p_source into the colour buffer p_color with a raster copy (the way back when _needs_write_back is true).
	void _draw_back(RID p_source, RID p_color);
	// A storage buffer of p_size bytes that starts out zeroed (render thread).
	static RID _create_zeroed_storage_buffer(uint32_t p_size);
	// Frees buffers an effect made for itself, on the render thread (an effect is freed on the main thread).
	static void _free_later(const LocalVector<RID> &p_buffers);

public:
	PostProcessScreenEffect();
	~PostProcessScreenEffect();
};
