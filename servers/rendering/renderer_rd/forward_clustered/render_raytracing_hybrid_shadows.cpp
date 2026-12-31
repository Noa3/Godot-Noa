/**************************************************************************/
/*  render_raytracing_hybrid_shadows.cpp                                  */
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


#include "render_raytracing_hybrid_shadows.h"

#include "servers/rendering/renderer_rd/bindless_block.h"
#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "servers/rendering/renderer_rd/storage_rd/mesh_storage.h"
#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"

using namespace RendererSceneRenderImplementation;

// The scope and names are also read by RenderForwardClustered when it binds the texture, keep them in step.
#define RB_SCOPE_RT_HYBRID SNAME("rb_rt_hybrid")
#define RB_SHADOW_RAW SNAME("shadow_raw")
#define RB_SHADOW_HIST_A SNAME("shadow_hist_a")
#define RB_SHADOW_HIST_B SNAME("shadow_hist_b")
#define RB_SHADOW SNAME("shadow")

bool RTHybridShadows::is_supported() {
	return RD::get_singleton() && RD::get_singleton()->has_feature(RD::SUPPORTS_RAY_QUERY);
}

bool RTHybridShadows::initialize() {
	if (shader_version.is_valid()) {
		return is_ready();
	}
	if (!is_supported()) {
		return false;
	}
	Vector<String> variants;
	variants.push_back("\n#define MODE_TRACE\n");
	variants.push_back("\n#define MODE_RESOLVE\n");
	shader.initialize(variants);
	shader_version = shader.version_create();
	shader_trace = shader.version_get_shader(shader_version, 0);
	shader_resolve = shader.version_get_shader(shader_version, 1);
	if (shader_trace.is_valid()) {
		pipeline_trace = RD::get_singleton()->compute_pipeline_create(shader_trace);
		RD::get_singleton()->set_resource_name(pipeline_trace, "RT Hybrid Shadows Trace Pipeline");
	}
	if (shader_resolve.is_valid()) {
		pipeline_resolve = RD::get_singleton()->compute_pipeline_create(shader_resolve);
		RD::get_singleton()->set_resource_name(pipeline_resolve, "RT Hybrid Shadows Resolve Pipeline");
	}
	return is_ready();
}

bool RTHybridShadows::process(const Inputs &p_in) {
	if (!is_ready() || p_in.render_buffers.is_null() || !p_in.scene.valid || p_in.scene.tlas.is_null() || p_in.normal_roughness.is_null() || p_in.lights.is_empty()) {
		return false;
	}
	RD *rd = RD::get_singleton();
	UniformSetCacheRD *cache = UniformSetCacheRD::get_singleton();
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();
	Ref<RenderSceneBuffersRD> rb = p_in.render_buffers;
	BindlessBlock *bindless_block = p_in.scene.bindless_block;
	if (!bindless_block || !bindless_block->is_initialized()) {
		return false;
	}

	const Size2i size = rb->get_internal_size();
	if (!rb->has_texture(RB_SCOPE_RT_HYBRID, RB_SHADOW_RAW)) {
		const uint32_t usage = RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_SAMPLING_BIT;
		rb->create_texture(RB_SCOPE_RT_HYBRID, RB_SHADOW_RAW, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, size, 1, 1);
		rb->create_texture(RB_SCOPE_RT_HYBRID, RB_SHADOW_HIST_A, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, size, 1, 1);
		rb->create_texture(RB_SCOPE_RT_HYBRID, RB_SHADOW_HIST_B, RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, size, 1, 1);
		rb->create_texture(RB_SCOPE_RT_HYBRID, RB_SHADOW, RD::DATA_FORMAT_R8G8B8A8_UNORM, usage, RD::TEXTURE_SAMPLES_1, size, 1, 1);
	}
	RID raw = rb->get_texture(RB_SCOPE_RT_HYBRID, RB_SHADOW_RAW);
	const bool parity = (p_in.frame & 1) != 0;
	RID hist_prev = rb->get_texture(RB_SCOPE_RT_HYBRID, parity ? RB_SHADOW_HIST_A : RB_SHADOW_HIST_B);
	RID hist_cur = rb->get_texture(RB_SCOPE_RT_HYBRID, parity ? RB_SHADOW_HIST_B : RB_SHADOW_HIST_A);
	RID visibility = rb->get_texture(RB_SCOPE_RT_HYBRID, RB_SHADOW);
	RID depth = rb->get_depth_texture(0);
	if (raw.is_null() || hist_prev.is_null() || hist_cur.is_null() || visibility.is_null() || depth.is_null()) {
		return false;
	}

	HistoryState &state = history[rb.ptr()];
	const bool history_valid = state.last_frame + 1 == p_in.frame && state.size == size;
	const Projection prev_world_to_clip = state.prev_projection * Projection(state.prev_transform.affine_inverse());

	ParamsUBO params = {};
	const Projection inv_projection = p_in.projection.inverse();
	for (int c = 0; c < 4; c++) {
		for (int r = 0; r < 4; r++) {
			params.inv_projection[c * 4 + r] = inv_projection.columns[c][r];
			params.prev_world_to_clip[c * 4 + r] = prev_world_to_clip.columns[c][r];
		}
	}
	{
		const Projection view_to_world(p_in.cam_transform);
		for (int c = 0; c < 4; c++) {
			for (int r = 0; r < 4; r++) {
				params.view_to_world[c * 4 + r] = view_to_world.columns[c][r];
			}
		}
	}
	const uint32_t light_count = MIN(uint32_t(p_in.lights.size()), uint32_t(MAX_LIGHTS));
	for (uint32_t i = 0; i < light_count; i++) {
		const Light &l = p_in.lights[i];
		float *dst = &params.lights[i * 8];
		dst[0] = l.position_or_direction.x;
		dst[1] = l.position_or_direction.y;
		dst[2] = l.position_or_direction.z;
		dst[3] = l.directional ? 0.0f : 1.0f;
		dst[4] = l.size;
		dst[5] = l.range;
	}
	params.light_count = light_count;
	params.size[0] = size.x;
	params.size[1] = size.y;
	params.frame_index = uint32_t(p_in.frame);
	params.history_valid = history_valid ? 1 : 0;
	if (params_ubo.is_null()) {
		params_ubo = rd->uniform_buffer_create(sizeof(ParamsUBO));
		rd->set_resource_name(params_ubo, "RT Hybrid Shadows Params");
	}
	rd->buffer_update(params_ubo, 0, sizeof(ParamsUBO), &params);

	if (bindless_set.is_null() || !rd->uniform_set_is_valid(bindless_set) || bindless_version != bindless_block->get_version()) {
		if (bindless_set.is_valid() && rd->uniform_set_is_valid(bindless_set)) {
			rd->free_rid(bindless_set);
		}
		bindless_set = bindless_block->create_uniform_set(shader_trace, 2);
		bindless_version = bindless_block->get_version();
	}
	if (bindless_set.is_null()) {
		return false;
	}

	RID default_buffer = RendererRD::MeshStorage::get_singleton()->get_default_rd_storage_buffer();
	RID nearest = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID linear = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID linear_mip_repeat = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RSE::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED);

	RD::Uniform u_depth(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>{ nearest, depth });
	RD::Uniform u_normal(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 1, Vector<RID>{ nearest, p_in.normal_roughness });
	RD::Uniform u_params(RD::UNIFORM_TYPE_UNIFORM_BUFFER, 5, params_ubo);

	rd->draw_command_begin_label("RT Hybrid Shadows");

	{
		RD::Uniform u_raw(RD::UNIFORM_TYPE_IMAGE, 2, raw);
		RD::Uniform u_tlas(RD::UNIFORM_TYPE_ACCELERATION_STRUCTURE, 0, p_in.scene.tlas);
		RD::Uniform u_geometry(RD::UNIFORM_TYPE_STORAGE_BUFFER, 1, p_in.scene.geometry_buffer.is_valid() ? p_in.scene.geometry_buffer : default_buffer);
		RD::Uniform u_material(RD::UNIFORM_TYPE_STORAGE_BUFFER, 2, p_in.scene.material_buffer.is_valid() ? p_in.scene.material_buffer : default_buffer);
		RD::Uniform u_sampler(RD::UNIFORM_TYPE_SAMPLER, 3, linear_mip_repeat);

		RD::ComputeListID cl = rd->compute_list_begin();
		rd->compute_list_bind_compute_pipeline(cl, pipeline_trace);
		rd->compute_list_bind_uniform_set(cl, cache->get_cache(shader_trace, 0, u_depth, u_normal, u_raw, u_params), 0);
		rd->compute_list_bind_uniform_set(cl, cache->get_cache(shader_trace, 1, u_tlas, u_geometry, u_material, u_sampler), 1);
		rd->compute_list_bind_uniform_set(cl, bindless_set, 2);
		rd->compute_list_dispatch_threads(cl, size.x, size.y, 1);
		rd->compute_list_end();
	}
	{
		RD::Uniform u_raw(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 2, Vector<RID>{ nearest, raw });
		RD::Uniform u_hist(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 3, Vector<RID>{ linear, hist_prev });
		RD::Uniform u_hist_out(RD::UNIFORM_TYPE_IMAGE, 4, hist_cur);
		RD::Uniform u_visibility(RD::UNIFORM_TYPE_IMAGE, 8, visibility);

		RD::ComputeListID cl = rd->compute_list_begin();
		rd->compute_list_bind_compute_pipeline(cl, pipeline_resolve);
		rd->compute_list_bind_uniform_set(cl, cache->get_cache(shader_resolve, 0, u_depth, u_normal, u_raw, u_hist, u_hist_out, u_params, u_visibility), 0);
		rd->compute_list_dispatch_threads(cl, size.x, size.y, 1);
		rd->compute_list_end();
	}

	rd->draw_command_end_label();

	state.last_frame = p_in.frame;
	state.size = size;
	state.prev_projection = p_in.projection;
	state.prev_transform = p_in.cam_transform;
	return true;
}

RTHybridShadows::~RTHybridShadows() {
	RD *rd = RD::get_singleton();
	if (pipeline_trace.is_valid()) {
		rd->free_rid(pipeline_trace);
	}
	if (pipeline_resolve.is_valid()) {
		rd->free_rid(pipeline_resolve);
	}
	if (bindless_set.is_valid() && rd->uniform_set_is_valid(bindless_set)) {
		rd->free_rid(bindless_set);
	}
	if (params_ubo.is_valid()) {
		rd->free_rid(params_ubo);
	}
	if (shader_version.is_valid()) {
		shader.version_free(shader_version);
	}
}
