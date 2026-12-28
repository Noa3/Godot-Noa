/**************************************************************************/
/*  render_raytracing_scene_request.cpp                                   */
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

#include "render_raytracing_scene_request.h"

#include "core/string/print_string.h"

using namespace RendererSceneRenderImplementation;

void RTSceneRequests::request(uint64_t p_owner, const RTSceneRequest &p_request, uint64_t p_frame) {
	Entry &entry = entries[p_owner];
	entry.request = p_request;
	entry.frame = p_frame;
}

bool RTSceneRequests::is_requested(RID p_viewport, uint64_t p_frame) const {
	for (const KeyValue<uint64_t, Entry> &kv : entries) {
		if (p_frame > kv.value.frame + EXPIRY_FRAMES) {
			continue;
		}
		if (p_viewport.is_null() || kv.value.request.viewport.is_null() || kv.value.request.viewport == p_viewport) {
			return true;
		}
	}
	return false;
}

RTSceneRequest RTSceneRequests::merged(RID p_viewport, uint64_t p_frame) const {
	RTSceneRequest result;
	result.layer_mask = 0;
	result.gi_only = true;
	result.needs_materials = false;
	result.max_dynamic_update_interval = UINT32_MAX;
	bool any = false;
	for (const KeyValue<uint64_t, Entry> &kv : entries) {
		if (p_frame > kv.value.frame + EXPIRY_FRAMES) {
			continue;
		}
		const RTSceneRequest &r = kv.value.request;
		if (!(p_viewport.is_null() || r.viewport.is_null() || r.viewport == p_viewport)) {
			continue;
		}
		any = true;
		result.layer_mask |= r.layer_mask;
		result.gi_only = result.gi_only && r.gi_only;
		result.needs_materials = result.needs_materials || r.needs_materials;
		result.max_dynamic_update_interval = MIN(result.max_dynamic_update_interval, MAX(r.max_dynamic_update_interval, 1u));
	}
	if (!any) {
		return RTSceneRequest();
	}
	return result;
}

void RTSceneRequests::expire(uint64_t p_frame) {
	LocalVector<uint64_t> expired;
	for (const KeyValue<uint64_t, Entry> &kv : entries) {
		if (p_frame > kv.value.frame + EXPIRY_FRAMES) {
			expired.push_back(kv.key);
		}
	}
	for (uint64_t key : expired) {
		entries.erase(key);
	}
	if (entries.is_empty()) {
		clear_info();
	}
}

bool RTSceneRequests::get_info(RTSceneInfo &r_info) const {
	if (!info.valid) {
		return false;
	}
	r_info = info;
	return true;
}

RTSceneRequestTest::RTSceneRequestTest() {
	Vector<String> modes;
	modes.push_back("\n");
	shader.initialize(modes);
	shader_version = shader.version_create();
	shader_rid = shader.version_get_shader(shader_version, 0);
	pipeline = RD::get_singleton()->compute_pipeline_create(shader_rid);
	RD::get_singleton()->set_resource_name(pipeline, "RT Scene Request Test Pipeline");
	Vector<uint8_t> zero;
	zero.resize(sizeof(uint32_t) * 4);
	zero.fill(0);
	result_buffer = RD::get_singleton()->storage_buffer_create(zero.size(), zero);
}

RTSceneRequestTest::~RTSceneRequestTest() {
	if (result_buffer.is_valid()) {
		RD::get_singleton()->free_rid(result_buffer);
	}
	if (shader_version.is_valid()) {
		shader.version_free(shader_version);
	}
}

void RTSceneRequestTest::run(const RTSceneInfo &p_info, const Vector3 &p_origin, uint64_t p_frame) {
	if (!p_info.valid || p_info.tlas.is_null() || pipeline.is_null()) {
		return;
	}
	RD *rd = RD::get_singleton();
	const uint32_t GRID = 32;

	if (p_frame % 120 == 60) {
		// Read last window's result (this stalls the frame; it is a debug pass).
		const Vector<uint8_t> data = rd->buffer_get_data(result_buffer);
		if (data.size() >= int(sizeof(uint32_t) * 2)) {
			const uint32_t *values = reinterpret_cast<const uint32_t *>(data.ptr());
			const uint32_t hits = values[0];
			print_line(vformat("RT scene request test: %d of %d rays hit, mean distance %.2f m, scene built in frame %d.", hits, GRID * GRID, hits ? double(values[1]) / 1000.0 / double(hits) : 0.0, (int64_t)p_info.frame));
		}
		rd->buffer_clear(result_buffer, 0, sizeof(uint32_t) * 4);
	}

	Vector<RD::Uniform> uniforms;
	uniforms.push_back(RD::Uniform(RD::UNIFORM_TYPE_ACCELERATION_STRUCTURE, 0, p_info.tlas));
	uniforms.push_back(RD::Uniform(RD::UNIFORM_TYPE_STORAGE_BUFFER, 1, result_buffer));
	RID uniform_set = rd->uniform_set_create(uniforms, shader_rid, 0, true);
	ERR_FAIL_COND(uniform_set.is_null());

	struct Push {
		float origin[3];
		float spacing;
	} push = { { (float)p_origin.x, (float)p_origin.y, (float)p_origin.z }, 2.0f };

	RD::ComputeListID cl = rd->compute_list_begin();
	rd->compute_list_bind_compute_pipeline(cl, pipeline);
	rd->compute_list_bind_uniform_set(cl, uniform_set, 0);
	rd->compute_list_set_push_constant(cl, &push, sizeof(push));
	rd->compute_list_dispatch_threads(cl, GRID, GRID, 1);
	rd->compute_list_end();
	rd->free_rid(uniform_set);
}
