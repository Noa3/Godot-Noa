/**************************************************************************/
/*  depth_pyramid.cpp                                                     */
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

#include "depth_pyramid.h"

#include "core/config/engine.h"
#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"

using namespace RendererRD;

#define RB_SCOPE_DEPTH_PYRAMID SNAME("rb_depth_pyramid")
#define RB_DEPTH_PYRAMID_BUFFERS SNAME("depth_pyramid_buffers")

uint64_t DepthPyramid::request_frame[DepthPyramid::KIND_MAX] = {};
uint64_t DepthPyramid::invalidation_generation = 1;

void DepthPyramid::Buffers::configure(RenderSceneBuffersRD *p_render_buffers) {
	// Textures are created on demand in build(); a reconfigure (resize) drops all state.
	for (int k = 0; k < KIND_MAX; k++) {
		created[k] = false;
		built_frame[k] = 0;
	}
	size = Size2i();
	mip_count = 0;
	view_count = 0;
}

void DepthPyramid::Buffers::free_data() {
	// The textures belong to the render buffers and are freed with them.
	for (int k = 0; k < KIND_MAX; k++) {
		created[k] = false;
		built_frame[k] = 0;
	}
}

DepthPyramid::DepthPyramid() {
	Vector<String> modes;
	for (int i = 0; i < MODE_MAX; i++) {
		String define = "\n";
		if (i & MODE_NEAREST) {
			define += "#define MODE_NEAREST\n";
		}
		if (i & MODE_ODD_WIDTH) {
			define += "#define MODE_ODD_WIDTH\n";
		}
		if (i & MODE_ODD_HEIGHT) {
			define += "#define MODE_ODD_HEIGHT\n";
		}
		modes.push_back(define);
	}
	shader.initialize(modes);
	shader_version = shader.version_create();
	for (int i = 0; i < MODE_MAX; i++) {
		pipelines[i].create_compute_pipeline(shader.version_get_shader(shader_version, i));
	}
}

DepthPyramid::~DepthPyramid() {
	for (int i = 0; i < MODE_MAX; i++) {
		pipelines[i].free();
	}
	shader.version_free(shader_version);
}

StringName DepthPyramid::_texture_name(Kind p_kind, uint32_t p_index) {
	static const char *names[KIND_MAX][2] = { { "farthest_0", "farthest_1" }, { "nearest_0", "nearest_1" } };
	return StringName(names[p_kind][p_index]);
}

void DepthPyramid::request(Kind p_kind) {
	request_frame[p_kind] = Engine::get_singleton()->get_process_frames();
}

bool DepthPyramid::is_requested(Kind p_kind) {
	const uint64_t frame = Engine::get_singleton()->get_process_frames();
	return request_frame[p_kind] != 0 && frame - request_frame[p_kind] <= 2;
}

void DepthPyramid::invalidate_all() {
	invalidation_generation++;
}

Ref<DepthPyramid::Buffers> DepthPyramid::_get_buffers(Ref<RenderSceneBuffersRD> p_render_buffers, bool p_create) const {
	if (p_render_buffers->has_custom_data(RB_DEPTH_PYRAMID_BUFFERS)) {
		return p_render_buffers->get_custom_data(RB_DEPTH_PYRAMID_BUFFERS);
	}
	if (!p_create) {
		return Ref<Buffers>();
	}
	Ref<Buffers> buffers;
	buffers.instantiate();
	buffers->configure(p_render_buffers.ptr());
	p_render_buffers->set_custom_data(RB_DEPTH_PYRAMID_BUFFERS, buffers);
	return buffers;
}

void DepthPyramid::build(Ref<RenderSceneBuffersRD> p_render_buffers, const Projection *p_view_projections, uint32_t p_view_count, uint32_t p_force_mask) {
	ERR_FAIL_COND(p_render_buffers.is_null());
	ERR_FAIL_COND(p_view_count == 0 || p_view_count > MAX_VIEWS);

	bool any = false;
	for (int k = 0; k < KIND_MAX; k++) {
		any = any || is_requested(Kind(k)) || ((p_force_mask >> k) & 1u);
	}
	if (!any) {
		return;
	}

	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RID nearest_sampler = RendererRD::MaterialStorage::get_singleton()->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	Ref<Buffers> buffers = _get_buffers(p_render_buffers, true);
	const Size2i depth_size = p_render_buffers->get_internal_size();
	const Size2i size = Size2i(MAX(1, depth_size.width / 2), MAX(1, depth_size.height / 2));
	uint32_t mips = 1;
	for (uint32_t w = size.width, h = size.height; w > 1 || h > 1; w = MAX(1u, w / 2), h = MAX(1u, h / 2)) {
		mips++;
	}

	RD::get_singleton()->draw_command_begin_label("Depth Pyramid");

	for (int k = 0; k < KIND_MAX; k++) {
		if (!is_requested(Kind(k)) && !((p_force_mask >> k) & 1u)) {
			continue;
		}
		if (buffers->created[k] && (buffers->size != size || buffers->view_count != p_view_count || buffers->mip_count != mips)) {
			// Size changed since the textures were made: the render buffers were reconfigured, start over.
			buffers->created[k] = false;
		}
		if (!buffers->created[k]) {
			for (uint32_t i = 0; i < 2; i++) {
				p_render_buffers->create_texture(RB_SCOPE_DEPTH_PYRAMID, _texture_name(Kind(k), i), RD::DATA_FORMAT_R32_SFLOAT, RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT, RD::TEXTURE_SAMPLES_1, size, p_view_count, mips);
			}
			buffers->created[k] = true;
			buffers->built_frame[k] = 0;
			buffers->latest[k] = 1; // The first build writes index 0.
		}
		buffers->size = size;
		buffers->mip_count = mips;
		buffers->view_count = p_view_count;

		// Write into the older texture, then make it the latest.
		const uint32_t target = 1 - buffers->latest[k];
		const StringName name = _texture_name(Kind(k), target);

		for (uint32_t v = 0; v < p_view_count; v++) {
			RID source = p_render_buffers->get_depth_texture(v);
			Size2i source_size = depth_size;
			for (uint32_t m = 0; m < mips; m++) {
				const Size2i dest_size = Size2i(MAX(1, size.width >> m), MAX(1, size.height >> m));
				int32_t mode = (k == KIND_NEAREST) ? MODE_NEAREST : 0;
				if (source_size.width % 2 != 0 && source_size.width > 1) {
					mode |= MODE_ODD_WIDTH;
				}
				if (source_size.height % 2 != 0 && source_size.height > 1) {
					mode |= MODE_ODD_HEIGHT;
				}

				PushConstant push_constant;
				push_constant.dest_size[0] = dest_size.width;
				push_constant.dest_size[1] = dest_size.height;
				push_constant.source_size[0] = source_size.width;
				push_constant.source_size[1] = source_size.height;

				RID dest = p_render_buffers->get_texture_slice(RB_SCOPE_DEPTH_PYRAMID, name, v, m);
				RD::Uniform u_source(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>{ nearest_sampler, source });
				RD::Uniform u_dest(RD::UNIFORM_TYPE_IMAGE, 1, dest);

				RID shader_rid = shader.version_get_shader(shader_version, mode);
				RD::ComputeListID compute_list = RD::get_singleton()->compute_list_begin();
				RD::get_singleton()->compute_list_bind_compute_pipeline(compute_list, pipelines[mode].get_rid());
				RD::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader_rid, 0, u_source, u_dest), 0);
				RD::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(push_constant));
				RD::get_singleton()->compute_list_dispatch_threads(compute_list, dest_size.width, dest_size.height, 1);
				RD::get_singleton()->compute_list_end();

				// The next mip reads this one.
				source = dest;
				source_size = dest_size;
			}
			buffers->view_projection[k][target][v] = p_view_projections[v];
		}

		buffers->latest[k] = target;
		buffers->built_frame[k] = Engine::get_singleton()->get_process_frames();
		buffers->generation[k] = invalidation_generation;
	}

	RD::get_singleton()->draw_command_end_label();
}

bool DepthPyramid::is_valid(Ref<RenderSceneBuffersRD> p_render_buffers, Kind p_kind) const {
	Ref<Buffers> buffers = _get_buffers(p_render_buffers, false);
	if (buffers.is_null() || !buffers->created[p_kind] || buffers->built_frame[p_kind] == 0) {
		return false;
	}
	if (buffers->generation[p_kind] != invalidation_generation) {
		return false;
	}
	return Engine::get_singleton()->get_process_frames() - buffers->built_frame[p_kind] <= 2;
}

RID DepthPyramid::get_texture(Ref<RenderSceneBuffersRD> p_render_buffers, Kind p_kind) const {
	Ref<Buffers> buffers = _get_buffers(p_render_buffers, false);
	if (buffers.is_null() || !buffers->created[p_kind]) {
		return RID();
	}
	return p_render_buffers->get_texture(RB_SCOPE_DEPTH_PYRAMID, _texture_name(p_kind, buffers->latest[p_kind]));
}

RID DepthPyramid::get_texture_slice(Ref<RenderSceneBuffersRD> p_render_buffers, Kind p_kind, uint32_t p_view, uint32_t p_mip) const {
	Ref<Buffers> buffers = _get_buffers(p_render_buffers, false);
	if (buffers.is_null() || !buffers->created[p_kind]) {
		return RID();
	}
	return p_render_buffers->get_texture_slice(RB_SCOPE_DEPTH_PYRAMID, _texture_name(p_kind, buffers->latest[p_kind]), p_view, p_mip);
}

Size2i DepthPyramid::get_size(Ref<RenderSceneBuffersRD> p_render_buffers) const {
	Ref<Buffers> buffers = _get_buffers(p_render_buffers, false);
	return buffers.is_valid() ? buffers->size : Size2i();
}

uint32_t DepthPyramid::get_mip_count(Ref<RenderSceneBuffersRD> p_render_buffers) const {
	Ref<Buffers> buffers = _get_buffers(p_render_buffers, false);
	return buffers.is_valid() ? buffers->mip_count : 0;
}

Projection DepthPyramid::get_view_projection(Ref<RenderSceneBuffersRD> p_render_buffers, Kind p_kind, uint32_t p_view) const {
	Ref<Buffers> buffers = _get_buffers(p_render_buffers, false);
	ERR_FAIL_COND_V(buffers.is_null() || p_view >= MAX_VIEWS, Projection());
	return buffers->view_projection[p_kind][buffers->latest[p_kind]][p_view];
}
