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

layout(push_constant, std430) uniform Params {
	vec3 camera; // object space
	float k; // pixel_factor / threshold_px
	uint cluster_count;
	uint instance_slot;
	uint flags; // 1: frustum culling, 2: back face (cone) culling
	uint pad;
	vec4 planes[6]; // object space, normals point out of the frustum, unit length
} params;

void main() {
	uint i = gl_GlobalInvocationID.x;
	if (i >= params.cluster_count) {
		return;
	}
	Cluster c = clusters[i];
	if (c.self_error > 0.0) {
		vec3 d = c.self_sphere.xyz - params.camera;
		float need = c.self_sphere.w + c.self_error * params.k;
		if (dot(d, d) < need * need) {
			return;
		}
	}
	if (c.parent_error < 3.0e38) {
		vec3 d = c.parent_sphere.xyz - params.camera;
		float need = c.parent_sphere.w + c.parent_error * params.k;
		if (dot(d, d) >= need * need) {
			return;
		}
	}
	// Culling, only for the clusters that would be drawn.
	if ((params.flags & 1u) != 0u) {
		for (int p = 0; p < 6; p++) {
			if (dot(params.planes[p].xyz, c.self_sphere.xyz) - params.planes[p].w > c.self_sphere.w) {
				return;
			}
		}
	}
	if ((params.flags & 2u) != 0u && c.cone.w <= 1.0) {
		vec3 d = c.self_sphere.xyz - params.camera;
		if (dot(d, c.cone.xyz) >= c.cone.w * length(d) + c.self_sphere.w) {
			return;
		}
	}
	uint slot = atomicAdd(count, 1u);
	commands[slot] = Command(c.index_count, 1u, c.first_index, 0, params.instance_slot);
}
)";

void BBMeshGPU::_free() {
	if (rd == nullptr) {
		return;
	}
	RID rids[] = { pipeline, shader, cluster_buffer, index_buffer, command_buffer, count_buffer, shadow_command_buffer, shadow_count_buffer };
	for (RID r : rids) {
		if (r.is_valid()) {
			rd->free_rid(r);
		}
	}
	pipeline = shader = cluster_buffer = index_buffer = command_buffer = count_buffer = shadow_command_buffer = shadow_count_buffer = RID();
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
	return pipeline.is_valid();
}

void BBMeshGPU::select(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px, uint32_t p_instance_slot) {
	SelectParams params;
	params.camera_local = p_camera_local;
	params.pixel_factor = p_pixel_factor;
	params.threshold_px = p_threshold_px;
	params.instance_slot = p_instance_slot;
	select_view(params, false);
}

void BBMeshGPU::select_view(const SelectParams &p_params, bool p_shadow) {
	ERR_FAIL_COND(!is_ready());
	const RID commands = p_shadow ? shadow_command_buffer : command_buffer;
	const RID counts = p_shadow ? shadow_count_buffer : count_buffer;
	// Entries behind the count must be empty draws for drivers without indirect count.
	rd->buffer_clear(commands, 0, cluster_count * COMMAND_STRIDE);
	rd->buffer_clear(counts, 0, 4);

	Vector<RenderingDevice::Uniform> uniforms;
	const RID buffers[3] = { cluster_buffer, commands, counts };
	for (int b = 0; b < 3; b++) {
		RenderingDevice::Uniform u;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
		u.binding = b;
		u.append_id(buffers[b]);
		uniforms.push_back(u);
	}
	RID set = rd->uniform_set_create(uniforms, shader, 0);

	struct Params {
		float camera[3];
		float k;
		uint32_t cluster_count;
		uint32_t instance_slot;
		uint32_t flags;
		uint32_t pad;
		float planes[6][4];
	} params;
	static_assert(sizeof(Params) == 128, "push constant size");
	params.camera[0] = p_params.camera_local.x;
	params.camera[1] = p_params.camera_local.y;
	params.camera[2] = p_params.camera_local.z;
	params.k = p_params.pixel_factor / MAX(p_params.threshold_px, 1e-6f);
	params.cluster_count = cluster_count;
	params.instance_slot = p_params.instance_slot;
	params.pad = 0;
	// Shadow selections must not be culled with the camera's view: casters outside the frustum or facing away
	// from the camera still throw shadows into it.
	params.flags = 0;
	if (!p_shadow && p_params.frustum_culling) {
		params.flags |= 1u;
	}
	if (!p_shadow && p_params.cone_culling) {
		params.flags |= 2u;
	}
	for (int i = 0; i < 6; i++) {
		params.planes[i][0] = p_params.planes[i].normal.x;
		params.planes[i][1] = p_params.planes[i].normal.y;
		params.planes[i][2] = p_params.planes[i].normal.z;
		params.planes[i][3] = p_params.planes[i].d;
	}

	RenderingDevice::ComputeListID cl = rd->compute_list_begin();
	rd->compute_list_bind_compute_pipeline(cl, pipeline);
	rd->compute_list_bind_uniform_set(cl, set, 0);
	rd->compute_list_set_push_constant(cl, &params, sizeof(params));
	rd->compute_list_dispatch(cl, (cluster_count + 63) / 64, 1, 1);
	rd->compute_list_end();
	rd->free_rid(set);
}

void BBMeshGPU::run_pending() {
	if (!is_ready()) {
		return;
	}
	select_view(pending, false);
	select_view(pending, true);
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
