/**************************************************************************/
/*  post_process_motion_blur.cpp                                          */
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

#include "post_process_motion_blur.h"

#include "post_process_shader_state.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "servers/rendering/renderer_rd/effects/copy_effects.h"
#include "servers/rendering/renderer_rd/framebuffer_cache_rd.h"
#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "servers/rendering/renderer_rd/storage_rd/render_data_rd.h"
#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"
#include "servers/rendering/rendering_server.h"

namespace {

enum FrameFlags {
	FLAG_CAMERA_MOTION = 1 << 0,
	FLAG_OBJECT_MOTION = 1 << 1,
};

// Tile edges (in pixels of the prepared image). The longest possible blur must not reach past the neighbouring tile,
// so the edge is the longest blur, rounded up to one of a few sizes: tiles are textures that stay as long as the buffers.
constexpr int TILE_EDGES[] = { 8, 16, 24, 32, 48, 64 };

// The blur is shorter than this many pixels: nothing is done.
constexpr float MIN_BLUR_PIXELS = 0.5f;

} // namespace

void PostProcessMotionBlurEffect::_bind_methods() {
}

void PostProcessMotionBlurEffect::_validate_property(PropertyInfo &p_property) const {
	// The callback type is fixed (after anti-aliasing and upscaling, before tone mapping).
	if (p_property.name == "effect_callback_type") {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

void PostProcessMotionBlurEffect::set_settings(const Settings &p_settings) {
	MutexLock lock(mutex);
	settings = p_settings;
}

void PostProcessMotionBlurEffect::request_cut() {
	cut_requested.set();
}

void PostProcessMotionBlurEffect::_render(int p_effect_callback_type, const RenderData *p_render_data) {
	Settings s;
	{
		MutexLock lock(mutex);
		s = settings;
	}

	RenderDataRD *render_data = Object::cast_to<RenderDataRD>(const_cast<RenderData *>(p_render_data));
	ERR_FAIL_NULL(render_data);
	Ref<RenderSceneBuffersRD> rb = render_data->render_buffers;
	ERR_FAIL_COND(rb.is_null());
	RenderSceneDataRD *scene_data = Object::cast_to<RenderSceneDataRD>(render_data->get_render_scene_data());
	ERR_FAIL_NULL(scene_data);

	// A camera cut: the renderer's "previous frame" is not the image this effect saw last, or the game said so. Without
	// this the motion vectors of a cut would smear the whole picture across the screen for one frame.
	const uint64_t frame_number = Engine::get_singleton()->get_frames_drawn();
	if (frame_number != last_frame) {
		last_frame = frame_number;
		last_frame_was_cut = cut_requested.is_set() || !has_last_camera || last_camera_transform != scene_data->prev_cam_transform || last_camera_projection != scene_data->prev_cam_projection;
		cut_requested.clear();
		has_last_camera = true;
		last_camera_transform = scene_data->cam_transform;
		last_camera_projection = scene_data->cam_projection;
	}
	if (last_frame_was_cut || s.scale <= 0.0001f) {
		return;
	}

	// Without a velocity buffer (the mobile renderer) only the camera's own movement can be blurred, from the depth buffer.
	const bool has_velocity = rb->has_velocity_buffer(false);
	const bool object_motion = s.object_motion && has_velocity;
	if (!has_velocity && rb->get_msaa_3d() != RSE::VIEWPORT_MSAA_DISABLED) {
		// The mobile renderer does not resolve the depth buffer for effects.
		if (!warned_unsupported) {
			warned_unsupported = true;
			WARN_PRINT("Motion blur needs the resolved depth buffer, which the mobile renderer does not provide with MSAA. It is skipped.");
		}
		return;
	}
	if (!s.camera_motion && !object_motion) {
		return;
	}

	// The mobile renderer makes its colour buffer without storage support: the blurred image is drawn back instead.
	const bool write_back = !rb->get_can_be_storage();
	RendererRD::CopyEffects *copy_effects = RendererRD::CopyEffects::get_singleton();
	if (write_back && copy_effects == nullptr) {
		return;
	}

	RD *rd = RD::get_singleton();
	ERR_FAIL_NULL(rd);
	PostProcessShaderState *state = PostProcessShaderState::get_or_create();
	ERR_FAIL_NULL(state);
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	ERR_FAIL_NULL(uniform_set_cache);
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();
	ERR_FAIL_NULL(material_storage);

	const Size2i color_size = rb->get_post_upscale_size();
	const Size2i prepared_size = rb->get_internal_size();
	if (color_size.x < 8 || color_size.y < 8 || prepared_size.x < 8 || prepared_size.y < 8) {
		return;
	}

	// How long the longest blur may be, and the tile edge that reaches that far.
	float max_blur_px = CLAMP(s.max_blur_length, 0.005f, 0.2f) * float(color_size.y);
	const float color_per_prepared = float(color_size.y) / float(prepared_size.y);
	int tile_edge = TILE_EDGES[0];
	for (const int edge : TILE_EDGES) {
		tile_edge = edge;
		if (float(edge) * color_per_prepared >= max_blur_px) {
			break;
		}
	}
	max_blur_px = MIN(max_blur_px, float(tile_edge) * color_per_prepared);
	const Size2i tile_size((prepared_size.x + tile_edge - 1) / tile_edge, (prepared_size.y + tile_edge - 1) / tile_edge);
	const Size2i tile_row_size(tile_size.x, prepared_size.y);

	const uint32_t view_count = rb->get_view_count();
	const uint32_t usage = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT;
	const String suffix = vformat("_%d_%dx%d", tile_edge, color_size.x, color_size.y);
	const StringName scratch_name = "scratch" + suffix;
	const StringName prepared_name = "prepared";
	const StringName tile_row_name = "tile_row_" + itos(tile_edge);
	const StringName tile_name = "tile_" + itos(tile_edge);
	const StringName neighbor_name = "neighbor_" + itos(tile_edge);
	const StringName context = SNAME("PostProcessMotionBlur");
	rb->create_texture(context, scratch_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, color_size, 0, 1, true, true);
	rb->create_texture(context, prepared_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, prepared_size, 0, 1, true, true);
	rb->create_texture(context, tile_row_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, tile_row_size, 0, 1, true, true);
	rb->create_texture(context, tile_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, tile_size, 0, 1, true, true);
	rb->create_texture(context, neighbor_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, tile_size, 0, 1, true, true);

	// The matrices that take a pixel of this frame to where it was in the previous one, as the upscalers get them.
	Projection correction;
	correction.set_depth_correction(true, true, false);
	const Projection reprojection = (correction * scene_data->prev_cam_projection) * scene_data->prev_cam_transform.affine_inverse() * scene_data->cam_transform * (correction * scene_data->cam_projection).inverse();

	// One uniform buffer per view, filled before any compute list starts.
	while (frame_buffers.size() < view_count) {
		frame_buffers.push_back(rd->uniform_buffer_create(sizeof(FrameData)));
	}
	for (uint32_t view = 0; view < view_count; view++) {
		const Projection inv_projection = scene_data->get_view_projection(view).inverse();
		FrameData data;
		for (int column = 0; column < 4; column++) {
			for (int row = 0; row < 4; row++) {
				data.reprojection[column * 4 + row] = reprojection.columns[column][row];
				data.inv_projection[column * 4 + row] = inv_projection.columns[column][row];
			}
		}
		data.sizes[0] = color_size.x;
		data.sizes[1] = color_size.y;
		data.sizes[2] = prepared_size.x;
		data.sizes[3] = prepared_size.y;
		data.blur[0] = s.scale;
		data.blur[1] = max_blur_px;
		data.blur[2] = MIN_BLUR_PIXELS;
		data.blur[3] = 0.0f;
		data.config[0] = CLAMP(s.samples, 2, 64);
		data.config[1] = tile_edge;
		data.config[2] = (s.camera_motion ? FLAG_CAMERA_MOTION : 0) | (object_motion ? FLAG_OBJECT_MOTION : 0);
		data.config[3] = int32_t(frame_number % 4096);
		rd->buffer_update(frame_buffers[view], 0, sizeof(FrameData), &data);
	}

	RID nearest = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID linear = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	for (uint32_t view = 0; view < view_count; view++) {
		RID color = rb->get_post_upscale_color(view);
		RID scratch = rb->get_texture_slice(context, scratch_name, view, 0);
		RID prepared = rb->get_texture_slice(context, prepared_name, view, 0);
		RID tile_row = rb->get_texture_slice(context, tile_row_name, view, 0);
		RID tile = rb->get_texture_slice(context, tile_name, view, 0);
		RID neighbor = rb->get_texture_slice(context, neighbor_name, view, 0);
		RID depth = rb->get_depth_texture(view);
		RD::Uniform u_frame(RD::UNIFORM_TYPE_UNIFORM_BUFFER, 0, frame_buffers[view]);

		// One compute pass: p_inputs are sampled from binding 0 on (the first with the linear sampler if p_linear_first).
		auto run = [&](PostProcessShaderState::MotionBlurMode p_mode, const Vector<RID> &p_inputs, bool p_linear_first, RID p_output, const Size2i &p_out_size) {
			RID shader = state->get_motion_blur_shader(p_mode);
			LocalVector<RD::Uniform> inputs;
			for (int i = 0; i < p_inputs.size(); i++) {
				inputs.push_back(RD::Uniform(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, i, Vector<RID>({ (i == 0 && p_linear_first) ? linear : nearest, p_inputs[i] })));
			}
			RD::Uniform u_output(RD::UNIFORM_TYPE_IMAGE, 0, p_output);

			RD::ComputeListID list = rd->compute_list_begin();
			rd->compute_list_bind_compute_pipeline(list, state->get_motion_blur_pipeline(p_mode));
			rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache_vec(shader, 0, inputs), 0);
			rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(shader, 1, u_output), 1);
			rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(shader, 2, u_frame), 2);
			rd->compute_list_dispatch(list, (p_out_size.x + 7) / 8, (p_out_size.y + 7) / 8, 1);
			rd->compute_list_end();
		};

		rd->draw_command_begin_label("Motion Blur");
		if (object_motion) {
			run(PostProcessShaderState::MOTION_BLUR_PREPARE, Vector<RID>({ depth, rb->get_velocity_buffer(false, view) }), false, prepared, prepared_size);
		} else {
			run(PostProcessShaderState::MOTION_BLUR_PREPARE_CAMERA, Vector<RID>({ depth }), false, prepared, prepared_size);
		}
		run(PostProcessShaderState::MOTION_BLUR_TILE_HORIZONTAL, Vector<RID>({ prepared }), false, tile_row, tile_row_size);
		run(PostProcessShaderState::MOTION_BLUR_TILE_VERTICAL, Vector<RID>({ tile_row }), false, tile, tile_size);
		run(PostProcessShaderState::MOTION_BLUR_NEIGHBOR, Vector<RID>({ tile }), false, neighbor, tile_size);
		run(PostProcessShaderState::MOTION_BLUR_GATHER, Vector<RID>({ color, prepared, neighbor }), true, scratch, color_size);
		if (write_back) {
			copy_effects->copy_raster(scratch, FramebufferCacheRD::get_singleton()->get_cache(color));
		} else {
			run(PostProcessShaderState::MOTION_BLUR_COPY, Vector<RID>({ scratch }), false, color, color_size);
		}
		rd->draw_command_end_label();
	}
}

void PostProcessMotionBlurEffect::_free_buffers(const Array &p_buffers) {
	RD *rd = RD::get_singleton();
	if (!rd) {
		return;
	}
	for (int i = 0; i < p_buffers.size(); i++) {
		rd->free_rid(p_buffers[i]);
	}
}

PostProcessMotionBlurEffect::~PostProcessMotionBlurEffect() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs && !frame_buffers.is_empty()) {
		Array buffers;
		for (const RID &buffer : frame_buffers) {
			buffers.push_back(buffer);
		}
		rs->call_on_render_thread(callable_mp_static(&PostProcessMotionBlurEffect::_free_buffers).bind(buffers));
	}
}

PostProcessMotionBlurEffect::PostProcessMotionBlurEffect() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs != nullptr && get_rid().is_valid()) {
		// Replaces the script callback of the base class with the native one.
		rs->compositor_effect_set_callback(get_rid(), RSE::COMPOSITOR_EFFECT_CALLBACK_TYPE_POST_UPSCALE, callable_mp(this, &PostProcessMotionBlurEffect::_render));
	}
}
