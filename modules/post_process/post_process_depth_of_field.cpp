/**************************************************************************/
/*  post_process_depth_of_field.cpp                                       */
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

#include "post_process_depth_of_field.h"

#include "post_process_shader_state.h"

#include "servers/rendering/renderer_rd/effects/copy_effects.h"
#include "servers/rendering/renderer_rd/storage_rd/render_data_rd.h"
#include "servers/rendering/rendering_server.h"

namespace {

enum FrameFlags {
	FLAG_RANGE_MODE = 1 << 0,
	FLAG_HIGHLIGHTS = 1 << 1,
};

// Tile edges in half resolution pixels. The tile has to reach as far as the largest blur radius, so the edge is that radius
// rounded up to one of a few sizes: tiles are textures that stay as long as the buffers.
constexpr int TILE_EDGES[] = { 8, 16, 24, 32, 48, 64, 96 };

// Blur radii below this many pixels are not worth a blur.
constexpr float MIN_RADIUS_PIXELS = 0.5f;

// The sensor of a full frame camera (the model of CameraAttributesPhysical).
constexpr float SENSOR_WIDTH_MM = 36.0f;

// How far the corners of the lens opening reach, when it has the area of a circle of radius 1: 1 for a circle, more for blades.
// (The opening is a polygon with its corners on a unit circle, its sides curved towards that circle by p_curvature.)
float get_opening_scale(int p_blades, float p_curvature) {
	if (p_blades < 4) {
		return 1.0f;
	}
	const int steps = 720;
	const float sector = Math::TAU / float(p_blades);
	const float apothem = Math::cos(Math::PI / float(p_blades));
	float area = 0.0f;
	for (int i = 0; i < steps; i++) {
		const float angle = (float(i) + 0.5f) / float(steps) * sector - 0.5f * sector;
		const float polygon = apothem / Math::cos(angle);
		const float radius = Math::lerp(polygon, 1.0f, p_curvature);
		area += 0.5f * radius * radius * (sector / float(steps)) * float(p_blades);
	}
	return Math::sqrt(Math::PI / area);
}

} // namespace

void PostProcessDepthOfFieldEffect::_bind_methods() {
}

void PostProcessDepthOfFieldEffect::set_settings(const Settings &p_settings) {
	MutexLock lock(mutex);
	settings = p_settings;
}

void PostProcessDepthOfFieldEffect::_render_frame(const FrameContext &p_frame) {
	Settings s;
	{
		MutexLock lock(mutex);
		s = settings;
	}
	if (s.intensity <= 0.001f || (s.range_mode && !s.far_enabled && !s.near_enabled)) {
		return;
	}

	Ref<RenderSceneBuffersRD> rb = p_frame.buffers;
	RenderSceneDataRD *scene_data = p_frame.scene_data;

	// The mobile renderer does not resolve the depth buffer for effects when MSAA is on.
	if (RenderingServer::get_singleton()->get_current_rendering_method() == "mobile" && rb->get_msaa_3d() != RSE::VIEWPORT_MSAA_DISABLED) {
		return; // PostProcess does not start the effect in this case (and says why); the viewport may have changed since.
	}

	const bool write_back = _needs_write_back(rb);
	if (write_back && RendererRD::CopyEffects::get_singleton() == nullptr) {
		return;
	}

	RD *rd = RD::get_singleton();
	ERR_FAIL_NULL(rd);
	PostProcessShaderState *state = PostProcessShaderState::get_or_create();
	ERR_FAIL_NULL(state);

	const Size2i color_size = rb->get_post_upscale_size();
	if (color_size.x < 16 || color_size.y < 16) {
		return;
	}
	const Size2i half_size((color_size.x + 1) / 2, (color_size.y + 1) / 2);

	const int blades = s.blade_count >= 4 ? MIN(s.blade_count, 16) : 0;
	const float curvature = CLAMP(s.blade_curvature, 0.0f, 1.0f);
	const float opening_scale = get_opening_scale(blades, curvature);

	// The largest radius in colour pixels, and the tile edge that reaches that far (with the corners of the opening) in half
	// resolution pixels.
	float max_radius = CLAMP(s.max_radius, 0.002f, 0.1f) * float(color_size.x);
	int tile_edge = TILE_EDGES[0];
	for (const int edge : TILE_EDGES) {
		tile_edge = edge;
		if (float(edge) * 2.0f >= max_radius * opening_scale) {
			break;
		}
	}
	max_radius = MIN(max_radius, float(tile_edge) * 2.0f / opening_scale);
	const int max_highlights = CLAMP(s.max_highlights, 0, MAX_HIGHLIGHTS);
	// The colour is stored divided by this (the mobile renderer has a buffer of 0 to 1, and brightness only up to 2 times that).
	const float luminance_multiplier = rb->get_luminance_multiplier();
	// A buffer that cannot hold more than about 1 never reaches a high threshold: take what it can show.
	float highlight_threshold = s.highlight_threshold;
	if (RenderingServer::get_singleton()->get_current_rendering_method() == "mobile") {
		highlight_threshold = MIN(highlight_threshold, 0.25f * luminance_multiplier);
	}
	const Size2i tile_size((half_size.x + tile_edge - 1) / tile_edge, (half_size.y + tile_edge - 1) / tile_edge);
	const Size2i tile_row_size(tile_size.x, half_size.y);

	const uint32_t view_count = rb->get_view_count();
	const uint32_t usage = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT;
	const StringName context = SNAME("PostProcessDepthOfField");
	const StringName scratch_name = vformat("scratch_%dx%d", color_size.x, color_size.y);
	const StringName half_name = vformat("half_%dx%d", half_size.x, half_size.y);
	const StringName far_name = vformat("far_%dx%d", half_size.x, half_size.y);
	const StringName near_name = vformat("near_%dx%d", half_size.x, half_size.y);
	const StringName clean_name = vformat("clean_%dx%d", half_size.x, half_size.y);
	const StringName far_highlights_name = vformat("far_highlights_%dx%d", half_size.x, half_size.y);
	const StringName near_highlights_name = vformat("near_highlights_%dx%d", half_size.x, half_size.y);
	const StringName tile_row_name = vformat("tile_row_%d_%dx%d", tile_edge, half_size.x, half_size.y);
	const StringName tile_name = vformat("tile_%d_%dx%d", tile_edge, half_size.x, half_size.y);
	const StringName neighbor_name = vformat("neighbor_%d_%dx%d", tile_edge, half_size.x, half_size.y);
	rb->create_texture(context, scratch_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, color_size, 0, 1, true, true);
	rb->create_texture(context, half_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, half_size, 0, 1, true, true);
	rb->create_texture(context, far_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, half_size, 0, 1, true, true);
	rb->create_texture(context, near_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, half_size, 0, 1, true, true);
	if (max_highlights > 0) {
		rb->create_texture(context, clean_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, half_size, 0, 1, true, true);
		rb->create_texture(context, far_highlights_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, half_size, 0, 1, true, true);
		rb->create_texture(context, near_highlights_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, half_size, 0, 1, true, true);
	}
	rb->create_texture(context, tile_row_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, tile_row_size, 0, 1, true, true);
	rb->create_texture(context, tile_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, tile_size, 0, 1, true, true);
	rb->create_texture(context, neighbor_name, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, tile_size, 0, 1, true, true);

	// The blur radius the lens or the ranges give, in colour pixels.
	float lens_scale = 0.0f; // Physical: radius where |distance - focus| / distance is 1.
	float focus_distance = s.focus_distance;
	if (!s.range_mode) {
		const float focal = MAX(s.focal_length, 1.0f);
		const float focus_mm = MAX(s.focus_distance * 1000.0f, focal + 1.0f);
		focus_distance = focus_mm / 1000.0f;
		// Diameter of the circle of confusion on the sensor for something at infinity, as a fraction of the sensor width.
		const float coc_mm = (focal * focal) / (MAX(s.aperture, 0.1f) * (focus_mm - focal));
		lens_scale = 0.5f * coc_mm / SENSOR_WIDTH_MM * float(color_size.x);
	}
	const float range_radius = s.range_radius * float(color_size.x);

	_ensure_frame_buffers(view_count);
	if (max_highlights > 0) {
		_ensure_highlight_buffers(view_count, half_size);
	}
	for (uint32_t view = 0; view < view_count; view++) {
		const Projection inv_projection = scene_data->get_view_projection(view).inverse();
		FrameData data;
		for (int column = 0; column < 4; column++) {
			for (int row = 0; row < 4; row++) {
				data.inv_projection[column * 4 + row] = inv_projection.columns[column][row];
			}
		}
		data.sizes[0] = color_size.x;
		data.sizes[1] = color_size.y;
		data.sizes[2] = half_size.x;
		data.sizes[3] = half_size.y;
		data.lens[0] = s.range_mode ? range_radius : lens_scale;
		data.lens[1] = focus_distance;
		data.lens[2] = 0.0f;
		data.lens[3] = 0.0f;
		// A disabled side has its ranges pushed out of reach.
		data.ranges[0] = s.far_enabled ? s.far_start : 1.0e9f;
		data.ranges[1] = s.far_enabled ? MAX(s.far_end, s.far_start + 0.001f) : 1.0e9f + 1.0f;
		data.ranges[2] = s.near_enabled ? s.near_start : -1.0f;
		data.ranges[3] = s.near_enabled ? MIN(s.near_end, s.near_start - 0.001f) : -2.0f;
		data.limits[0] = max_radius;
		data.limits[1] = s.intensity;
		data.limits[2] = MIN_RADIUS_PIXELS;
		data.limits[3] = 0.0f;
		data.config[0] = CLAMP(s.samples, 4, 128);
		data.config[1] = tile_edge;
		data.config[2] = (s.range_mode ? FLAG_RANGE_MODE : 0) | (max_highlights > 0 ? FLAG_HIGHLIGHTS : 0);
		data.config[3] = 0;
		data.shape[0] = float(blades);
		data.shape[1] = curvature;
		data.shape[2] = s.blade_rotation;
		data.shape[3] = opening_scale;
		data.highlights[0] = highlight_threshold;
		data.highlights[1] = s.highlight_intensity;
		data.highlights[2] = float(max_highlights);
		data.highlights[3] = luminance_multiplier;
		_update_frame_buffer(view, &data);
	}

	for (uint32_t view = 0; view < view_count; view++) {
		RID color = rb->get_post_upscale_color(view);
		RID scratch = rb->get_texture_slice(context, scratch_name, view, 0);
		RID half_color = rb->get_texture_slice(context, half_name, view, 0);
		RID far_field = rb->get_texture_slice(context, far_name, view, 0);
		RID near_field = rb->get_texture_slice(context, near_name, view, 0);
		RID tile_row = rb->get_texture_slice(context, tile_row_name, view, 0);
		RID tile = rb->get_texture_slice(context, tile_name, view, 0);
		RID neighbor = rb->get_texture_slice(context, neighbor_name, view, 0);
		RID clean;
		RID far_highlights;
		RID near_highlights;
		if (max_highlights > 0) {
			clean = rb->get_texture_slice(context, clean_name, view, 0);
			far_highlights = rb->get_texture_slice(context, far_highlights_name, view, 0);
			near_highlights = rb->get_texture_slice(context, near_highlights_name, view, 0);
		}
		RID depth = rb->get_depth_texture(view);
		const RID frame_buffer = _get_frame_buffer(view);

		auto run = [&](PostProcessShaderState::DepthOfFieldMode p_mode, const Vector<RID> &p_inputs, uint32_t p_linear_mask, const Vector<RID> &p_outputs, const Size2i &p_out_size, const Vector<RID> &p_buffers = Vector<RID>(), int p_groups = 0) {
			_run_pass(state->get_depth_of_field_shader(p_mode), state->get_depth_of_field_pipeline(p_mode), p_inputs, p_linear_mask, p_outputs, frame_buffer, p_out_size, p_buffers, p_groups);
		};

		rd->draw_command_begin_label("Depth of Field");
		run(PostProcessShaderState::DEPTH_OF_FIELD_PREPARE, Vector<RID>({ color, depth }), 0, Vector<RID>({ half_color }), half_size);
		// With highlights the spots leave the image first (and the passes after that work on the rest).
		RID gather_color = half_color;
		if (max_highlights > 0) {
			gather_color = clean;
			run(PostProcessShaderState::DEPTH_OF_FIELD_EXTRACT, Vector<RID>({ half_color }), 0, Vector<RID>({ clean }), half_size, Vector<RID>({ sprite_buffers[view] }));
		}
		run(PostProcessShaderState::DEPTH_OF_FIELD_TILE_HORIZONTAL, Vector<RID>({ gather_color }), 0, Vector<RID>({ tile_row }), tile_row_size);
		run(PostProcessShaderState::DEPTH_OF_FIELD_TILE_VERTICAL, Vector<RID>({ tile_row }), 0, Vector<RID>({ tile }), tile_size);
		run(PostProcessShaderState::DEPTH_OF_FIELD_NEIGHBOR, Vector<RID>({ tile }), 0, Vector<RID>({ neighbor }), tile_size);
		run(PostProcessShaderState::DEPTH_OF_FIELD_GATHER, Vector<RID>({ gather_color, neighbor }), 1, Vector<RID>({ far_field, near_field }), half_size);
		if (max_highlights > 0) {
			const Vector<RID> highlight_buffers({ sprite_buffers[view], accumulation_buffers[view] });
			run(PostProcessShaderState::DEPTH_OF_FIELD_SPLAT, Vector<RID>(), 0, Vector<RID>(), half_size, highlight_buffers, max_highlights);
			run(PostProcessShaderState::DEPTH_OF_FIELD_RESOLVE, Vector<RID>(), 0, Vector<RID>({ far_highlights, near_highlights }), half_size, highlight_buffers);
			run(PostProcessShaderState::DEPTH_OF_FIELD_COMPOSITE, Vector<RID>({ color, depth, far_field, near_field, far_highlights, near_highlights }), 0b111100, Vector<RID>({ scratch }), color_size);
		} else {
			// The highlight inputs are not read; the fields stand in for them.
			run(PostProcessShaderState::DEPTH_OF_FIELD_COMPOSITE, Vector<RID>({ color, depth, far_field, near_field, far_field, near_field }), 0b111100, Vector<RID>({ scratch }), color_size);
		}
		if (write_back) {
			_draw_back(scratch, color);
		} else {
			run(PostProcessShaderState::DEPTH_OF_FIELD_COPY, Vector<RID>({ scratch }), 0, Vector<RID>({ color }), color_size);
		}
		rd->draw_command_end_label();
	}
}

void PostProcessDepthOfFieldEffect::_ensure_highlight_buffers(uint32_t p_view_count, const Size2i &p_half_size) {
	RD *rd = RD::get_singleton();
	ERR_FAIL_NULL(rd);
	// The sprite list: a counter (4 uint) and two vec4 for every sprite.
	const uint32_t sprites_size = 16 + MAX_HIGHLIGHTS * 32;
	while (sprite_buffers.size() < p_view_count) {
		sprite_buffers.push_back(_create_zeroed_storage_buffer(sprites_size));
	}
	// The accumulation buffer: six uint for every half resolution pixel, zero (the resolve pass clears what it reads).
	if (accumulation_size != p_half_size || accumulation_buffers.size() < p_view_count) {
		for (const RID &buffer : accumulation_buffers) {
			rd->free_rid(buffer);
		}
		accumulation_buffers.clear();
		accumulation_size = p_half_size;
		for (uint32_t i = 0; i < p_view_count; i++) {
			accumulation_buffers.push_back(_create_zeroed_storage_buffer(uint32_t(p_half_size.x) * uint32_t(p_half_size.y) * 6 * 4));
		}
	}
}

PostProcessDepthOfFieldEffect::PostProcessDepthOfFieldEffect() {
	_set_frame_data_size(sizeof(FrameData));
}

PostProcessDepthOfFieldEffect::~PostProcessDepthOfFieldEffect() {
	_free_later(sprite_buffers);
	_free_later(accumulation_buffers);
}
