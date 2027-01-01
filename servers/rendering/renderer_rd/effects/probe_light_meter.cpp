/**************************************************************************/
/*  probe_light_meter.cpp                                                 */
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

#include "probe_light_meter.h"

#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"

using namespace RendererRD;

ProbeLightMeter::ProbeLightMeter() {
	Vector<String> modes;
	modes.push_back("");
	meter_shader.initialize(modes);
	meter_version = meter_shader.version_create();
	meter_pipeline = RD::get_singleton()->compute_pipeline_create(meter_shader.version_get_shader(meter_version, 0));

	patch_shader.initialize(modes);
	patch_version = patch_shader.version_create();
	patch_pipeline = RD::get_singleton()->compute_pipeline_create(patch_shader.version_get_shader(patch_version, 0));

	RD::SamplerState state;
	state.mag_filter = RD::SAMPLER_FILTER_NEAREST;
	state.min_filter = RD::SAMPLER_FILTER_NEAREST;
	state.mip_filter = RD::SAMPLER_FILTER_NEAREST;
	state.repeat_u = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
	state.repeat_v = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
	state.repeat_w = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
	sampler = RD::get_singleton()->sampler_create(state);
}

ProbeLightMeter::~ProbeLightMeter() {
	meter_shader.version_free(meter_version);
	patch_shader.version_free(patch_version);
	RD::get_singleton()->free_rid(sampler);
}

RID ProbeLightMeter::create_buffer(uint32_t p_layer_count) {
	Vector<uint8_t> zeros;
	zeros.resize_initialized(MAX(p_layer_count, 1u) * sizeof(float));
	return RD::get_singleton()->storage_buffer_create(zeros.size(), zeros);
}

void ProbeLightMeter::measure(RID p_cube, RID p_buffer, uint32_t p_layer, uint32_t p_layer_count) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	ERR_FAIL_NULL(uniform_set_cache);
	RID shader = meter_shader.version_get_shader(meter_version, 0);
	ERR_FAIL_COND(shader.is_null());

	MeterPushConstant push_constant = {};
	push_constant.layer = p_layer;
	push_constant.grid = 16;
	push_constant.layer_count = p_layer_count;

	RD::Uniform u_cube(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ sampler, p_cube }));
	RD::Uniform u_meter(RD::UNIFORM_TYPE_STORAGE_BUFFER, 1, p_buffer);

	RD::get_singleton()->draw_command_begin_label("Reflection probe light meter");
	RD::ComputeListID compute_list = RD::get_singleton()->compute_list_begin();
	RD::get_singleton()->compute_list_bind_compute_pipeline(compute_list, meter_pipeline);
	RD::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_cube, u_meter), 0);
	RD::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(MeterPushConstant));
	RD::get_singleton()->compute_list_dispatch(compute_list, 1, 1, 1);
	RD::get_singleton()->compute_list_end();
	RD::get_singleton()->draw_command_end_label();
}

void ProbeLightMeter::patch(RID p_buffer, uint32_t p_layer_count, RID p_reflection_buffer, uint32_t p_count, uint32_t p_stride_bytes, uint32_t p_index_offset_bytes, uint32_t p_target_offset_bytes) {
	if (p_count == 0) {
		return;
	}
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	ERR_FAIL_NULL(uniform_set_cache);
	RID shader = patch_shader.version_get_shader(patch_version, 0);
	ERR_FAIL_COND(shader.is_null());

	PatchPushConstant push_constant = {};
	push_constant.count = p_count;
	push_constant.stride = p_stride_bytes / 4;
	push_constant.index_offset = p_index_offset_bytes / 4;
	push_constant.target_offset = p_target_offset_bytes / 4;
	push_constant.layer_count = p_layer_count;

	RD::Uniform u_meter(RD::UNIFORM_TYPE_STORAGE_BUFFER, 0, p_buffer);
	RD::Uniform u_reflections(RD::UNIFORM_TYPE_STORAGE_BUFFER, 1, p_reflection_buffer);

	RD::get_singleton()->draw_command_begin_label("Reflection probe light patch");
	RD::ComputeListID compute_list = RD::get_singleton()->compute_list_begin();
	RD::get_singleton()->compute_list_bind_compute_pipeline(compute_list, patch_pipeline);
	RD::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader, 0, u_meter, u_reflections), 0);
	RD::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(PatchPushConstant));
	RD::get_singleton()->compute_list_dispatch_threads(compute_list, p_count, 1, 1);
	RD::get_singleton()->compute_list_end();
	RD::get_singleton()->draw_command_end_label();
}
