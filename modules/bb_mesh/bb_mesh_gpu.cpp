/**************************************************************************/
/*  bb_mesh_gpu.cpp                                                       */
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

#include "bb_mesh_gpu.h"

#include "core/object/class_db.h"
#include "servers/rendering/rendering_server.h"

#ifdef RD_ENABLED // The GPU path needs a RenderingDevice; the web template has none.

static const char *bb_mesh_select_shader = R"(
#version 450
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

struct Cluster {
	vec4 self_sphere; // xyz center, w radius
	vec4 parent_sphere;
	float self_error;
	float parent_error;
	uint first_index;
	uint index_count;
	vec4 cone; // xyz axis, w cutoff (> 1: no cone)
};

layout(set = 0, binding = 0, std430) restrict readonly buffer Clusters {
	Cluster clusters[];
};

struct Command {
	uint index_count;
	uint instance_count;
	uint first_index;
	int vertex_offset;
	uint first_instance;
};

layout(set = 0, binding = 1, std430) restrict writeonly buffer Commands {
	Command commands[];
};

layout(set = 0, binding = 2, std430) restrict buffer Count {
	uint count;
};

// Second output set for the shadow passes: error selection only, no view culling.
layout(set = 0, binding = 3, std430) restrict writeonly buffer ShadowCommands {
	Command shadow_commands[];
};

layout(set = 0, binding = 4, std430) restrict buffer ShadowCount {
	uint shadow_count;
};

layout(push_constant, std430) uniform Params {
	vec3 camera; // object space
	float k; // pixel_factor / threshold_px
	uint cluster_count;
	uint instance_slot;
	uint flags; // 1: frustum culling, 2: back face (cone) culling, 4: reset pass, 8: reset also clears the commands
	uint pad;
	vec4 planes[6]; // object space, normals point out of the frustum, unit length
} params;

// The error test: is this cluster part of the selected cut for the camera?
bool lod_selected(Cluster c) {
	if (c.self_error > 0.0) {
		vec3 d = c.self_sphere.xyz - params.camera;
		float need = c.self_sphere.w + c.self_error * params.k;
		if (dot(d, d) < need * need) {
			return false;
		}
	}
	if (c.parent_error < 3.0e38) {
		vec3 d = c.parent_sphere.xyz - params.camera;
		float need = c.parent_sphere.w + c.parent_error * params.k;
		if (dot(d, d) >= need * need) {
			return false;
		}
	}
	return true;
}

// View culling, only applied to the clusters that would be drawn.
bool view_visible(Cluster c) {
	if ((params.flags & 1u) != 0u) {
		for (int p = 0; p < 6; p++) {
			if (dot(params.planes[p].xyz, c.self_sphere.xyz) - params.planes[p].w > c.self_sphere.w) {
				return false;
			}
		}
	}
	if ((params.flags & 2u) != 0u && c.cone.w <= 1.0) {
		vec3 d = c.self_sphere.xyz - params.camera;
		if (dot(d, c.cone.xyz) >= c.cone.w * length(d) + c.self_sphere.w) {
			return false;
		}
	}
	return true;
}

// Neighboring clusters that are both drawn and whose indices follow each other become one draw: the draw count, not
// the triangle count, is what the GPU pays for with clusters of about a hundred triangles. Runs never cross a
// multiple of RUN_ALIGN, so every thread can decide on its own whether it starts a run and how long it is.
const uint RUN_ALIGN = 32u;

bool chains(Cluster prev, Cluster next) {
	return prev.first_index + prev.index_count == next.first_index;
}

void main() {
	uint i = gl_GlobalInvocationID.x;
	if ((params.flags & 4u) != 0u) {
		// Reset pass: empties both outputs (and, for drivers without indirect count, zeroes all draws).
		if (i == 0u) {
			count = 0u;
			shadow_count = 0u;
		}
		if ((params.flags & 8u) != 0u && i < params.cluster_count) {
			commands[i] = Command(0u, 0u, 0u, 0, 0u);
			shadow_commands[i] = Command(0u, 0u, 0u, 0, 0u);
		}
		return;
	}
	if (i >= params.cluster_count) {
		return;
	}
	Cluster c = clusters[i];
	if (!lod_selected(c)) {
		return;
	}
	bool chained_to_prev = false;
	Cluster prev = c;
	if ((i % RUN_ALIGN) != 0u) {
		prev = clusters[i - 1u];
		chained_to_prev = chains(prev, c) && lod_selected(prev);
	}
	bool shadow_start = !chained_to_prev;
	bool view_start = view_visible(c) && !(chained_to_prev && view_visible(prev));
	if (!shadow_start && !view_start) {
		return;
	}
	// Extend the runs to the following clusters, up to the next alignment boundary.
	uint shadow_total = c.index_count;
	uint view_total = c.index_count;
	bool shadow_open = shadow_start;
	bool view_open = view_start;
	Cluster last = c;
	for (uint j = i + 1u; j < min(params.cluster_count, (i / RUN_ALIGN + 1u) * RUN_ALIGN) && (shadow_open || view_open); j++) {
		Cluster n = clusters[j];
		if (!chains(last, n) || !lod_selected(n)) {
			break;
		}
		if (shadow_open) {
			shadow_total += n.index_count;
		}
		if (view_open) {
			if (view_visible(n)) {
				view_total += n.index_count;
			} else {
				view_open = false;
			}
		}
		last = n;
	}
	if (shadow_start) {
		uint shadow_slot = atomicAdd(shadow_count, 1u);
		shadow_commands[shadow_slot] = Command(shadow_total, 1u, c.first_index, 0, params.instance_slot);
	}
	if (view_start) {
		uint slot = atomicAdd(count, 1u);
		commands[slot] = Command(view_total, 1u, c.first_index, 0, params.instance_slot);
	}
}
)";

void BBMeshGPU::_free() {
	if (rd == nullptr) {
		return;
	}
	RID rids[] = { uniform_set, pipeline, shader, cluster_buffer, index_buffer, command_buffer, count_buffer, shadow_command_buffer, shadow_count_buffer };
	for (RID r : rids) {
		if (r.is_valid()) {
			rd->free_rid(r);
		}
	}
	uniform_set = pipeline = shader = cluster_buffer = index_buffer = command_buffer = count_buffer = shadow_command_buffer = shadow_count_buffer = RID();
}

void BBMeshGPU::set_rendering_device(RenderingDevice *p_device) {
	_free();
	rd = p_device;
	local_device = p_device != nullptr;
}

bool BBMeshGPU::create(const Ref<BBMeshData> &p_data) {
	_free();
	data = p_data;
	ERR_FAIL_COND_V(data.is_null(), false);
	if (!local_device) {
		rd = RenderingServer::get_singleton()->get_rendering_device();
	}
	if (rd == nullptr) {
		return false; // Compatibility renderer or headless: use the CPU path.
	}
	cluster_count = data->get_cluster_count();
	ERR_FAIL_COND_V(cluster_count == 0, false);

	const PackedFloat32Array bounds = data->get_bounds();
	const PackedInt32Array ranges = data->get_ranges();
	Vector<uint8_t> table;
	const PackedFloat32Array &cones = data->get_cones();
	table.resize(cluster_count * CLUSTER_STRIDE);
	float *t = reinterpret_cast<float *>(table.ptrw());
	for (int i = 0; i < cluster_count; i++) {
		const float *s = bounds.ptr() + i * BBMeshData::BOUNDS_STRIDE;
		float *o = t + i * (CLUSTER_STRIDE / 4);
		o[0] = s[0];
		o[1] = s[1];
		o[2] = s[2];
		o[3] = s[3];
		o[4] = s[5];
		o[5] = s[6];
		o[6] = s[7];
		o[7] = s[8];
		o[8] = s[4];
		o[9] = s[9];
		reinterpret_cast<uint32_t *>(o)[10] = (uint32_t)ranges[i * 2];
		reinterpret_cast<uint32_t *>(o)[11] = (uint32_t)ranges[i * 2 + 1];
		o[12] = cones[i * 4];
		o[13] = cones[i * 4 + 1];
		o[14] = cones[i * 4 + 2];
		o[15] = cones[i * 4 + 3];
	}
	cluster_buffer = rd->storage_buffer_create(table.size(), table);

	const PackedInt32Array indices = data->get_indices();
	Vector<uint8_t> index_bytes;
	index_bytes.resize(indices.size() * 4);
	memcpy(index_bytes.ptrw(), indices.ptr(), index_bytes.size());
	index_buffer = rd->index_buffer_create(indices.size(), RenderingDevice::INDEX_BUFFER_FORMAT_UINT32, index_bytes);

	command_buffer = rd->storage_buffer_create(cluster_count * COMMAND_STRIDE, Vector<uint8_t>(), RenderingDevice::STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT);
	count_buffer = rd->storage_buffer_create(4, Vector<uint8_t>(), RenderingDevice::STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT);
	shadow_command_buffer = rd->storage_buffer_create(cluster_count * COMMAND_STRIDE, Vector<uint8_t>(), RenderingDevice::STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT);
	shadow_count_buffer = rd->storage_buffer_create(4, Vector<uint8_t>(), RenderingDevice::STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT);

	String error;
	Vector<uint8_t> spirv_bytes = rd->shader_compile_spirv_from_source(RenderingDevice::SHADER_STAGE_COMPUTE, bb_mesh_select_shader, RenderingDevice::SHADER_LANGUAGE_GLSL, &error);
	ERR_FAIL_COND_V_MSG(spirv_bytes.is_empty(), false, "BBMesh: GPU selection shader failed to compile: " + error);
	Vector<RenderingDevice::ShaderStageSPIRVData> stages;
	RenderingDevice::ShaderStageSPIRVData stage;
	stage.shader_stage = RenderingDevice::SHADER_STAGE_COMPUTE;
	stage.spirv = spirv_bytes;
	stages.push_back(stage);
	shader = rd->shader_create_from_spirv(stages, "BBMeshSelect");
	ERR_FAIL_COND_V(!shader.is_valid(), false);
	pipeline = rd->compute_pipeline_create(shader);
	ERR_FAIL_COND_V(!pipeline.is_valid(), false);
	// The buffers never change: one uniform set for the life of the instance.
	Vector<RenderingDevice::Uniform> uniforms;
	const RID buffers[5] = { cluster_buffer, command_buffer, count_buffer, shadow_command_buffer, shadow_count_buffer };
	for (int b = 0; b < 5; b++) {
		RenderingDevice::Uniform u;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
		u.binding = b;
		u.append_id(buffers[b]);
		uniforms.push_back(u);
	}
	uniform_set = rd->uniform_set_create(uniforms, shader, 0);
	return uniform_set.is_valid();
}

void BBMeshGPU::select(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px, uint32_t p_instance_slot) {
	SelectParams params;
	params.camera_local = p_camera_local;
	params.pixel_factor = p_pixel_factor;
	params.threshold_px = p_threshold_px;
	params.instance_slot = p_instance_slot;
	select_view(params, false);
}

void BBMeshGPU::_fill_push_constant(const SelectParams &p_params, uint32_t p_flags, PushConstant &r_pc) const {
	r_pc.camera[0] = p_params.camera_local.x;
	r_pc.camera[1] = p_params.camera_local.y;
	r_pc.camera[2] = p_params.camera_local.z;
	r_pc.k = p_params.pixel_factor / MAX(p_params.threshold_px, 1e-6f);
	r_pc.cluster_count = cluster_count;
	r_pc.instance_slot = p_params.instance_slot;
	r_pc.pad = 0;
	r_pc.flags = p_flags;
	for (int i = 0; i < 6; i++) {
		r_pc.planes[i][0] = p_params.planes[i].normal.x;
		r_pc.planes[i][1] = p_params.planes[i].normal.y;
		r_pc.planes[i][2] = p_params.planes[i].normal.z;
		r_pc.planes[i][3] = p_params.planes[i].d;
	}
}

uint32_t BBMeshGPU::_select_flags(const SelectParams &p_params) {
	// The shadow set is written by the same pass and never view culled: casters outside the frustum or facing away
	// from the camera still throw shadows into it.
	uint32_t flags = 0;
	if (p_params.frustum_culling) {
		flags |= 1u;
	}
	if (p_params.cone_culling) {
		flags |= 2u;
	}
	return flags;
}

bool BBMeshGPU::is_unchanged(const SelectParams &p_params) {
	const bool same = has_last_params && last_params.camera_local == p_params.camera_local && last_params.pixel_factor == p_params.pixel_factor && last_params.threshold_px == p_params.threshold_px && last_params.instance_slot == p_params.instance_slot && last_params.frustum_culling == p_params.frustum_culling && last_params.cone_culling == p_params.cone_culling && (!p_params.frustum_culling || (last_params.planes[0] == p_params.planes[0] && last_params.planes[1] == p_params.planes[1] && last_params.planes[2] == p_params.planes[2] && last_params.planes[3] == p_params.planes[3] && last_params.planes[4] == p_params.planes[4] && last_params.planes[5] == p_params.planes[5]));
	last_params = p_params;
	has_last_params = true;
	return same;
}

void BBMeshGPU::run_batch(const Vector<BatchEntry> &p_entries) {
	if (p_entries.is_empty()) {
		return;
	}
	// Two compute lists for the whole batch: reset every output, then select for every instance (the list end is
	// the barrier between them). A draw list per instance would cost more CPU than the selection saves.
	RenderingDevice *rd = nullptr;
	for (const BatchEntry &e : p_entries) {
		if (e.gpu->is_ready()) {
			rd = e.gpu->rd;
			break;
		}
	}
	if (rd == nullptr) {
		return;
	}
	// Entries behind the count must be empty draws for drivers without indirect count.
	const uint32_t clear_flag = rd->has_feature(RenderingDevice::SUPPORTS_DRAW_INDIRECT_COUNT) ? 0u : 8u;
	for (int pass = 0; pass < 2; pass++) {
		RenderingDevice::ComputeListID cl = rd->compute_list_begin();
		for (const BatchEntry &e : p_entries) {
			BBMeshGPU *g = e.gpu.ptr();
			if (!g->is_ready()) {
				continue;
			}
			PushConstant pc;
			g->_fill_push_constant(e.params, pass == 0 ? (4u | clear_flag) : _select_flags(e.params), pc);
			rd->compute_list_bind_compute_pipeline(cl, g->pipeline);
			rd->compute_list_bind_uniform_set(cl, g->uniform_set, 0);
			rd->compute_list_set_push_constant(cl, &pc, sizeof(pc));
			rd->compute_list_dispatch(cl, pass == 0 && clear_flag == 0 ? 1 : (g->cluster_count + 63) / 64, 1, 1);
		}
		rd->compute_list_end();
	}
}

void BBMeshGPU::run_batch_ptr(uint64_t p_batch) {
	Vector<BatchEntry> *batch = reinterpret_cast<Vector<BatchEntry> *>(p_batch);
	run_batch(*batch);
	memdelete(batch);
}

void BBMeshGPU::select_view(const SelectParams &p_params, bool p_shadow) {
	ERR_FAIL_COND(!is_ready());
	// Writes both command sets; p_shadow only says which one the caller is going to look at.
	Vector<BatchEntry> one;
	BatchEntry e;
	e.gpu = Ref<BBMeshGPU>(this);
	e.params = p_params;
	one.push_back(e);
	run_batch(one);
}

void BBMeshGPU::select_culled(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px, const TypedArray<Plane> &p_planes, bool p_frustum, bool p_cones, bool p_shadow) {
	SelectParams params;
	params.camera_local = p_camera_local;
	params.pixel_factor = p_pixel_factor;
	params.threshold_px = p_threshold_px;
	params.frustum_culling = p_frustum && p_planes.size() == 6;
	params.cone_culling = p_cones;
	for (int i = 0; i < 6 && i < p_planes.size(); i++) {
		params.planes[i] = p_planes[i];
	}
	select_view(params, p_shadow);
}

int BBMeshGPU::read_back_command_count(bool p_shadow) const {
	ERR_FAIL_COND_V(!is_ready(), 0);
	if (local_device) {
		rd->submit();
		rd->sync();
	}
	Vector<uint8_t> d = rd->buffer_get_data(p_shadow ? shadow_count_buffer : count_buffer);
	return (int)*reinterpret_cast<const uint32_t *>(d.ptr());
}

int BBMeshGPU::read_back_index_count(bool p_shadow) const {
	const int n = read_back_command_count(p_shadow);
	if (n == 0) {
		return 0;
	}
	Vector<uint8_t> d = rd->buffer_get_data(p_shadow ? shadow_command_buffer : command_buffer, 0, n * COMMAND_STRIDE);
	const uint32_t *c = reinterpret_cast<const uint32_t *>(d.ptr());
	int total = 0;
	for (int i = 0; i < n; i++) {
		total += (int)c[i * 5];
	}
	return total;
}

void BBMeshGPU::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_rendering_device", "device"), &BBMeshGPU::set_rendering_device);
	ClassDB::bind_method(D_METHOD("create", "data"), &BBMeshGPU::create);
	ClassDB::bind_method(D_METHOD("is_ready"), &BBMeshGPU::is_ready);
	ClassDB::bind_method(D_METHOD("select", "camera_local", "pixel_factor", "threshold_px", "instance_slot"), &BBMeshGPU::select, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("select_culled", "camera_local", "pixel_factor", "threshold_px", "planes", "frustum", "cones", "shadow"), &BBMeshGPU::select_culled);
	ClassDB::bind_method(D_METHOD("read_back_command_count", "shadow"), &BBMeshGPU::read_back_command_count, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("read_back_index_count", "shadow"), &BBMeshGPU::read_back_index_count, DEFVAL(false));
}

BBMeshGPU::~BBMeshGPU() {
	_free();
}

#endif // RD_ENABLED
