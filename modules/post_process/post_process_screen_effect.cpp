/**************************************************************************/
/*  post_process_screen_effect.cpp                                        */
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

#include "post_process_screen_effect.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "servers/rendering/renderer_rd/effects/copy_effects.h"
#include "servers/rendering/renderer_rd/framebuffer_cache_rd.h"
#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "servers/rendering/renderer_rd/storage_rd/render_data_rd.h"
#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"
#include "servers/rendering/rendering_server.h"

void PostProcessScreenEffect::_bind_methods() {
}

void PostProcessScreenEffect::_validate_property(PropertyInfo &p_property) const {
	// The callback type is fixed (after anti-aliasing and upscaling, before tone mapping).
	if (p_property.name == "effect_callback_type") {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

void PostProcessScreenEffect::_render(int p_effect_callback_type, const RenderData *p_render_data) {
	FrameContext frame;
	frame.render_data = Object::cast_to<RenderDataRD>(const_cast<RenderData *>(p_render_data));
	ERR_FAIL_NULL(frame.render_data);
	frame.buffers = frame.render_data->render_buffers;
	ERR_FAIL_COND(frame.buffers.is_null());
	frame.scene_data = Object::cast_to<RenderSceneDataRD>(frame.render_data->get_render_scene_data());
	ERR_FAIL_NULL(frame.scene_data);
	frame.frame_number = Engine::get_singleton()->get_frames_drawn();
	_render_frame(frame);
}

void PostProcessScreenEffect::_ensure_frame_buffers(uint32_t p_view_count) {
	RD *rd = RD::get_singleton();
	ERR_FAIL_NULL(rd);
	ERR_FAIL_COND(frame_data_size == 0);
	while (frame_buffers.size() < p_view_count) {
		frame_buffers.push_back(rd->uniform_buffer_create(frame_data_size));
	}
}

void PostProcessScreenEffect::_update_frame_buffer(uint32_t p_view, const void *p_data) {
	ERR_FAIL_UNSIGNED_INDEX(p_view, frame_buffers.size());
	RD::get_singleton()->buffer_update(frame_buffers[p_view], 0, frame_data_size, p_data);
}

void PostProcessScreenEffect::_run_pass(RID p_shader, RID p_pipeline, const Vector<RID> &p_inputs, uint32_t p_linear_mask, const Vector<RID> &p_outputs, RID p_frame_buffer, const Size2i &p_size, const Vector<RID> &p_buffers, int p_groups_x_override) {
	RD *rd = RD::get_singleton();
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();
	ERR_FAIL_NULL(rd);
	ERR_FAIL_NULL(uniform_set_cache);
	ERR_FAIL_NULL(material_storage);

	const RID nearest = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_NEAREST, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	const RID linear = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);

	LocalVector<RD::Uniform> inputs;
	for (int i = 0; i < p_inputs.size(); i++) {
		inputs.push_back(RD::Uniform(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, i, Vector<RID>({ (p_linear_mask & (1u << i)) ? linear : nearest, p_inputs[i] })));
	}
	LocalVector<RD::Uniform> outputs;
	for (int i = 0; i < p_outputs.size(); i++) {
		outputs.push_back(RD::Uniform(RD::UNIFORM_TYPE_IMAGE, i, p_outputs[i]));
	}
	LocalVector<RD::Uniform> buffers;
	for (int i = 0; i < p_buffers.size(); i++) {
		buffers.push_back(RD::Uniform(RD::UNIFORM_TYPE_STORAGE_BUFFER, i, p_buffers[i]));
	}
	RD::Uniform u_frame(RD::UNIFORM_TYPE_UNIFORM_BUFFER, 0, p_frame_buffer);

	RD::ComputeListID list = rd->compute_list_begin();
	rd->compute_list_bind_compute_pipeline(list, p_pipeline);
	// A pass without inputs or outputs does not have that set.
	if (!inputs.is_empty()) {
		rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache_vec(p_shader, 0, inputs), 0);
	}
	if (!outputs.is_empty()) {
		rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache_vec(p_shader, 1, outputs), 1);
	}
	rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(p_shader, 2, u_frame), 2);
	if (!buffers.is_empty()) {
		rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache_vec(p_shader, 3, buffers), 3);
	}
	if (p_groups_x_override > 0) {
		rd->compute_list_dispatch(list, p_groups_x_override, 1, 1);
	} else {
		rd->compute_list_dispatch(list, (p_size.x + 7) / 8, (p_size.y + 7) / 8, 1);
	}
	rd->compute_list_end();
}

bool PostProcessScreenEffect::_needs_write_back(const Ref<RenderSceneBuffersRD> &p_buffers) const {
	return !p_buffers->get_can_be_storage();
}

void PostProcessScreenEffect::_draw_back(RID p_source, RID p_color) {
	RendererRD::CopyEffects *copy_effects = RendererRD::CopyEffects::get_singleton();
	ERR_FAIL_NULL(copy_effects);
	copy_effects->copy_raster(p_source, FramebufferCacheRD::get_singleton()->get_cache(p_color));
}

void PostProcessScreenEffect::_free_buffers(const Array &p_buffers) {
	RD *rd = RD::get_singleton();
	if (!rd) {
		return;
	}
	for (int i = 0; i < p_buffers.size(); i++) {
		rd->free_rid(p_buffers[i]);
	}
}

RID PostProcessScreenEffect::_create_zeroed_storage_buffer(uint32_t p_size) {
	RD *rd = RD::get_singleton();
	ERR_FAIL_NULL_V(rd, RID());
	RID buffer = rd->storage_buffer_create(p_size);
	rd->buffer_clear(buffer, 0, p_size);
	return buffer;
}

void PostProcessScreenEffect::_free_later(const LocalVector<RID> &p_buffers) {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs && !p_buffers.is_empty()) {
		Array buffers;
		for (const RID &buffer : p_buffers) {
			buffers.push_back(buffer);
		}
		rs->call_on_render_thread(callable_mp_static(&PostProcessScreenEffect::_free_buffers).bind(buffers));
	}
}

PostProcessScreenEffect::~PostProcessScreenEffect() {
	_free_later(frame_buffers);
}

PostProcessScreenEffect::PostProcessScreenEffect() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs != nullptr && get_rid().is_valid()) {
		// Replaces the script callback of the base class with the native one.
		rs->compositor_effect_set_callback(get_rid(), RSE::COMPOSITOR_EFFECT_CALLBACK_TYPE_POST_UPSCALE, callable_mp(this, &PostProcessScreenEffect::_render));
	}
}
