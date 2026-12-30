/**************************************************************************/
/*  render_raytracing_denoiser.cpp                                        */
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

#include "render_raytracing_denoiser.h"

#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "servers/rendering/renderer_rd/storage_rd/render_data_rd.h"
#include "servers/rendering/renderer_rd/storage_rd/render_scene_data_rd.h"
#include "core/config/project_settings.h"
#include "servers/rendering/renderer_compositor.h"
#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"
#include "servers/rendering/rendering_server_globals.h"

#define RB_SCOPE_PT_DENOISE SNAME("pt_denoise")

namespace {

// History sets alternate with the frame number. A view that skips a frame simply starts a new history.
StringName _hist_name(const char *p_name, uint32_t p_set) {
	return StringName(String(p_name) + (p_set ? "_b" : "_a"));
}

} // namespace

RenderRaytracingDenoiser::RenderRaytracingDenoiser() {
	Vector<String> modes;
	modes.push_back("\n#define MODE_LINEARIZE\n");
	modes.push_back("\n#define MODE_TEMPORAL\n");
	modes.push_back("\n#define MODE_ATROUS\n");
	modes.push_back("\n#define MODE_TEMPORAL\n#define STABLE_HISTORY\n");
	shader.initialize(modes);
	shader_version = shader.version_create();
	static const char *names[MODE_MAX] = { "Linearize", "Temporal", "A-trous", "Temporal Stable" };
	for (int i = 0; i < MODE_MAX; i++) {
		shader_rid[i] = shader.version_get_shader(shader_version, i);
		pipeline[i] = RD::get_singleton()->compute_pipeline_create(shader_rid[i]);
		RD::get_singleton()->set_resource_name(pipeline[i], String("PT Denoise ") + names[i] + " Pipeline");
	}
}

RenderRaytracingDenoiser::~RenderRaytracingDenoiser() {
	shader.version_free(shader_version);
}

void RenderRaytracingDenoiser::free_buffers(RenderSceneBuffersRD *p_render_buffers) {
	if (p_render_buffers) {
		p_render_buffers->clear_context(RB_SCOPE_PT_DENOISE);
		last_frame.erase(p_render_buffers);
	}
}

void RenderRaytracingDenoiser::_ensure_buffers(RenderSceneBuffersRD *p_rb) {
	if (p_rb->has_texture(RB_SCOPE_PT_DENOISE, SNAME("lin_depth"))) {
		return;
	}
	const uint32_t usage = RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT | RD::TEXTURE_USAGE_CAN_COPY_TO_BIT;
	p_rb->create_texture(RB_SCOPE_PT_DENOISE, SNAME("lin_depth"), RD::DATA_FORMAT_R32_SFLOAT, usage, RD::TEXTURE_SAMPLES_1);
	p_rb->create_texture(RB_SCOPE_PT_DENOISE, SNAME("ping"), RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1);
	p_rb->create_texture(RB_SCOPE_PT_DENOISE, SNAME("pong"), RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1);
	p_rb->create_texture(RB_SCOPE_PT_DENOISE, SNAME("result"), RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1);
	for (uint32_t set = 0; set < 2; set++) {
		RID irr = p_rb->create_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_irr", set), RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1);
		RID mom = p_rb->create_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_mom", set), RD::DATA_FORMAT_R16G16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1);
		RID nrm = p_rb->create_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_nrm", set), RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1);
		RID dep = p_rb->create_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_depth", set), RD::DATA_FORMAT_R32_SFLOAT, usage, RD::TEXTURE_SAMPLES_1);
		// History length 0 marks an invalid history, so cleared textures start every pixel fresh.
		RD::get_singleton()->texture_clear(irr, Color(0, 0, 0, 0), 0, 1, 0, 1);
		RD::get_singleton()->texture_clear(mom, Color(0, 0, 0, 0), 0, 1, 0, 1);
		RD::get_singleton()->texture_clear(nrm, Color(0, 0, 0, 0), 0, 1, 0, 1);
		RD::get_singleton()->texture_clear(dep, Color(0, 0, 0, 0), 0, 1, 0, 1);
	}
}

// The short history of rendering/pathtracing/denoiser_stable_history, created when that setting is first used.
void RenderRaytracingDenoiser::_ensure_short_history(RenderSceneBuffersRD *p_rb) {
	if (p_rb->has_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_short", 0))) {
		return;
	}
	const uint32_t usage = RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT | RD::TEXTURE_USAGE_CAN_COPY_TO_BIT;
	for (uint32_t set = 0; set < 2; set++) {
		RID tex = p_rb->create_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_short", set), RD::DATA_FORMAT_R16G16B16A16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1);
		RD::get_singleton()->texture_clear(tex, Color(0, 0, 0, 0), 0, 1, 0, 1);
	}
	// The long history was built without it: start both over so they agree.
	for (uint32_t set = 0; set < 2; set++) {
		RD::get_singleton()->texture_clear(p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_irr", set)), Color(0, 0, 0, 0), 0, 1, 0, 1);
	}
}

RID RenderRaytracingDenoiser::process(RenderSceneBuffersRD *p_rb, const RenderDataRD *p_render_data, const Inputs &p_in) {
	ERR_FAIL_NULL_V(p_rb, RID());
	ERR_FAIL_NULL_V(p_render_data, RID());
	if (!p_in.noisy_color.is_valid() || !p_in.ndc_depth.is_valid() || !p_in.normal_roughness.is_valid() || !p_in.diffuse_albedo.is_valid() || !p_in.specular_albedo.is_valid() || !p_in.velocity.is_valid() || !p_in.specular_velocity.is_valid()) {
		return RID();
	}

	UniformSetCacheRD *cache = UniformSetCacheRD::get_singleton();
	ERR_FAIL_NULL_V(cache, RID());
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();
	ERR_FAIL_NULL_V(material_storage, RID());

	_ensure_buffers(p_rb);
	const bool stable = GLOBAL_GET_CACHED(bool, "rendering/pathtracing/denoiser_stable_history");
	if (stable) {
		_ensure_short_history(p_rb);
	}

	const Size2i size = p_rb->get_internal_size();
	const uint32_t cur = RSG::rasterizer->get_frame_number() & 1u;
	const uint32_t prev = cur ^ 1u;

	// Not used last frame: the old history no longer shows what is on screen.
	const uint64_t frame = RSG::rasterizer->get_frame_number();
	HashMap<RenderSceneBuffersRD *, uint64_t>::Iterator last = last_frame.find(p_rb);
	if (last && frame - last->value > 1) {
		for (uint32_t set = 0; set < 2; set++) {
			RD::get_singleton()->texture_clear(p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_irr", set)), Color(0, 0, 0, 0), 0, 1, 0, 1);
		}
	}
	last_frame[p_rb] = frame;

	RID lin_depth = p_rb->get_texture(RB_SCOPE_PT_DENOISE, SNAME("lin_depth"));
	RID ping = p_rb->get_texture(RB_SCOPE_PT_DENOISE, SNAME("ping"));
	RID pong = p_rb->get_texture(RB_SCOPE_PT_DENOISE, SNAME("pong"));
	RID result = p_rb->get_texture(RB_SCOPE_PT_DENOISE, SNAME("result"));
	RID hist_irr_prev = p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_irr", prev));
	RID hist_mom_prev = p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_mom", prev));
	RID hist_nrm_prev = p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_nrm", prev));
	RID hist_depth_prev = p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_depth", prev));
	RID hist_irr_cur = p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_irr", cur));
	RID hist_mom_cur = p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_mom", cur));
	RID hist_nrm_cur = p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_nrm", cur));
	RID hist_depth_cur = p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_depth", cur));

	// Matrices: unprojection of this frame (jitter included, like the trace) and current view to previous view.
	const RenderSceneDataRD *sd = static_cast<const RenderSceneDataRD *>(p_render_data->scene_data);
	struct Matrices {
		float inv_projection[16];
		float cur_to_prev[16];
	} matrices;
	RendererRD::MaterialStorage::store_camera(sd->get_cam_projection().inverse(), matrices.inv_projection);
	const Transform3D prev_view = sd->prev_cam_transform.affine_inverse();
	RendererRD::MaterialStorage::store_camera(Projection(prev_view * sd->cam_transform), matrices.cur_to_prev);
	Vector<uint8_t> matrix_bytes;
	matrix_bytes.resize(sizeof(Matrices));
	memcpy(matrix_bytes.ptrw(), &matrices, sizeof(Matrices));
	RID mats_ubo = RD::get_singleton()->uniform_buffer_create(sizeof(Matrices), matrix_bytes);
	RD::get_singleton()->set_resource_name(mats_ubo, "PT Denoise Matrices");

	RID nearest = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	auto tex = [&](uint32_t p_binding, RID p_texture) {
		return RD::Uniform(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, p_binding, Vector<RID>({ nearest, p_texture }));
	};
	auto img = [&](uint32_t p_binding, RID p_texture) {
		return RD::Uniform(RD::UNIFORM_TYPE_IMAGE, p_binding, p_texture);
	};
	RD::Uniform u_mats(RD::UNIFORM_TYPE_UNIFORM_BUFFER, 0, mats_ubo);

	PushConstant pc = {};
	pc.size[0] = size.x;
	pc.size[1] = size.y;
	pc.max_history = 24.0f;
	pc.luminance_sigma = 4.0f;
	pc.spatial_strength = 1.0f;

	// rendering/pathtracing/denoiser_quality: 0 low (2 passes of 3x3), 1 medium (3 passes of 3x3), 2 high (4 passes of 5x5).
	const int quality = CLAMP(int(GLOBAL_GET_CACHED(int, "rendering/pathtracing/denoiser_quality")), 0, 2);
	const int atrous_iterations = quality == 0 ? 2 : (quality == 1 ? 3 : 4);
	pc.kernel_radius = quality == 2 ? 2 : 1;

	RD::get_singleton()->draw_command_begin_label("PT Denoise");
	RD::ComputeListID cl = RD::get_singleton()->compute_list_begin();

	// 1. View-space distance of every pixel.
	RD::get_singleton()->compute_list_bind_compute_pipeline(cl, pipeline[MODE_LINEARIZE]);
	RD::get_singleton()->compute_list_bind_uniform_set(cl, cache->get_cache(shader_rid[MODE_LINEARIZE], 0, u_mats, tex(1, p_in.ndc_depth), img(6, lin_depth)), 0);
	RD::get_singleton()->compute_list_set_push_constant(cl, &pc, sizeof(PushConstant));
	RD::get_singleton()->compute_list_dispatch_threads(cl, size.x, size.y, 1);
	RD::get_singleton()->compute_list_add_barrier(cl);

	// 2. Temporal accumulation into ping, and the new history.
	if (stable) {
		RID hist_short_prev = p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_short", prev));
		RID hist_short_cur = p_rb->get_texture(RB_SCOPE_PT_DENOISE, _hist_name("hist_short", cur));
		RD::get_singleton()->compute_list_bind_compute_pipeline(cl, pipeline[MODE_TEMPORAL_STABLE]);
		RD::get_singleton()->compute_list_bind_uniform_set(cl, cache->get_cache(shader_rid[MODE_TEMPORAL_STABLE], 0, u_mats, tex(1, p_in.ndc_depth), tex(2, p_in.normal_roughness), tex(3, p_in.diffuse_albedo), tex(4, p_in.specular_albedo), tex(5, lin_depth), tex(6, p_in.noisy_color), tex(7, p_in.velocity), tex(8, p_in.specular_velocity), tex(9, hist_irr_prev), tex(10, hist_mom_prev), tex(11, hist_nrm_prev), tex(12, hist_depth_prev), img(13, ping), img(14, hist_irr_cur), img(15, hist_mom_cur), img(16, hist_nrm_cur), img(17, hist_depth_cur), tex(18, hist_short_prev), img(19, hist_short_cur)), 0);
	} else {
		RD::get_singleton()->compute_list_bind_compute_pipeline(cl, pipeline[MODE_TEMPORAL]);
		RD::get_singleton()->compute_list_bind_uniform_set(cl, cache->get_cache(shader_rid[MODE_TEMPORAL], 0, u_mats, tex(1, p_in.ndc_depth), tex(2, p_in.normal_roughness), tex(3, p_in.diffuse_albedo), tex(4, p_in.specular_albedo), tex(5, lin_depth), tex(6, p_in.noisy_color), tex(7, p_in.velocity), tex(8, p_in.specular_velocity), tex(9, hist_irr_prev), tex(10, hist_mom_prev), tex(11, hist_nrm_prev), tex(12, hist_depth_prev), img(13, ping), img(14, hist_irr_cur), img(15, hist_mom_cur), img(16, hist_nrm_cur), img(17, hist_depth_cur)), 0);
	}
	RD::get_singleton()->compute_list_set_push_constant(cl, &pc, sizeof(PushConstant));
	RD::get_singleton()->compute_list_dispatch_threads(cl, size.x, size.y, 1);
	RD::get_singleton()->compute_list_add_barrier(cl);

	// 3. A-trous wavelet filter. The last iteration multiplies the albedo back and writes the result.
	RID src = ping;
	RID dst = pong;
	RD::get_singleton()->compute_list_bind_compute_pipeline(cl, pipeline[MODE_ATROUS]);
	for (int i = 0; i < atrous_iterations; i++) {
		const bool last = i == atrous_iterations - 1;
		pc.step_size = 1 << i;
		pc.final_pass = last ? 1 : 0;
		RID out = last ? result : dst;
		RD::get_singleton()->compute_list_bind_uniform_set(cl, cache->get_cache(shader_rid[MODE_ATROUS], 0, u_mats, tex(1, p_in.ndc_depth), tex(2, p_in.normal_roughness), tex(3, p_in.diffuse_albedo), tex(4, p_in.specular_albedo), tex(5, lin_depth), tex(6, src), tex(7, p_in.noisy_color), img(8, out)), 0);
		RD::get_singleton()->compute_list_set_push_constant(cl, &pc, sizeof(PushConstant));
		RD::get_singleton()->compute_list_dispatch_threads(cl, size.x, size.y, 1);
		RD::get_singleton()->compute_list_add_barrier(cl);
		SWAP(src, dst);
	}

	RD::get_singleton()->compute_list_end();
	RD::get_singleton()->draw_command_end_label();
	RD::get_singleton()->free_rid(mats_ubo);
	return result;
}
