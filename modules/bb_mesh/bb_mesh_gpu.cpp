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

// Modes (push constant): 0 select set A (with hiz: only clusters that were visible last frame), 1 resolve (test the
// others against the depth pyramid, write set B, update the visibility bits), 2 shadow set (error selection only).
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

layout(set = 0, binding = 3, std430) restrict writeonly buffer CommandsB {
	Command commands_b[];
};

layout(set = 0, binding = 4, std430) restrict buffer CountB {
	uint count_b;
};

layout(set = 0, binding = 5, std430) restrict buffer Visible {
	uint visible[];
};

layout(set = 0, binding = 7, std430) restrict writeonly buffer CommandsPlain {
	Command commands_plain[];
};

layout(set = 0, binding = 8, std430) restrict buffer CountPlain {
	uint count_plain;
};

layout(set = 0, binding = 6, std430) restrict readonly buffer ParamBlock {
	vec4 planes[6]; // object space, normals point out of the frustum, unit length
	mat4 clip_from_object; // pyramid view-projection * model, mode 1
	vec4 camera_k; // xyz camera (object space), w = pixel_factor / threshold_px
	uvec4 misc; // cluster_count, instance_slot, flags, pyramid mip count
	vec4 pyramid; // size of mip 0 (xy)
} params;

layout(set = 1, binding = 0) uniform sampler2D pyramid_tex;

layout(push_constant, std430) uniform Push {
	uint mode;
	uint pad0;
	uint pad1;
	uint pad2;
} push;

const uint FLAG_FRUSTUM = 1u;
const uint FLAG_CONES = 2u;
const uint FLAG_HIZ = 4u;
const uint FLAG_PYRAMID = 8u;

// Is the cluster part of the cut for this camera, and inside its view?
bool candidate(Cluster c, bool view_culling) {
	vec3 camera = params.camera_k.xyz;
	float k = params.camera_k.w;
	if (c.self_error > 0.0) {
		vec3 d = c.self_sphere.xyz - camera;
		float need = c.self_sphere.w + c.self_error * k;
		if (dot(d, d) < need * need) {
			return false;
		}
	}
	if (c.parent_error < 3.0e38) {
		vec3 d = c.parent_sphere.xyz - camera;
		float need = c.parent_sphere.w + c.parent_error * k;
		if (dot(d, d) >= need * need) {
			return false;
		}
	}
	if (!view_culling) {
		return true;
	}
	if ((params.misc.z & FLAG_FRUSTUM) != 0u) {
		for (int p = 0; p < 6; p++) {
			if (dot(params.planes[p].xyz, c.self_sphere.xyz) - params.planes[p].w > c.self_sphere.w) {
				return false;
			}
		}
	}
	if ((params.misc.z & FLAG_CONES) != 0u && c.cone.w <= 1.0) {
		vec3 d = c.self_sphere.xyz - camera;
		if (dot(d, c.cone.xyz) >= c.cone.w * length(d) + c.self_sphere.w) {
			return false;
		}
	}
	return true;
}

// Conservative occlusion test of the cluster's bounding box against the farthest-depth pyramid (reversed Z).
bool occluded(Cluster c) {
	vec3 lo = c.self_sphere.xyz - vec3(c.self_sphere.w);
	vec3 hi = c.self_sphere.xyz + vec3(c.self_sphere.w);
	vec2 uv_min = vec2(1e30);
	vec2 uv_max = vec2(-1e30);
	float nearest = 0.0;
	for (int i = 0; i < 8; i++) {
		vec3 corner = vec3((i & 1) != 0 ? hi.x : lo.x, (i & 2) != 0 ? hi.y : lo.y, (i & 4) != 0 ? hi.z : lo.z);
		vec4 clip = params.clip_from_object * vec4(corner, 1.0);
		if (clip.w <= 0.0001) {
			return false;
		}
		vec3 ndc = clip.xyz / clip.w;
		vec2 uv = ndc.xy * 0.5 + 0.5;
		uv_min = min(uv_min, uv);
		uv_max = max(uv_max, uv);
		nearest = max(nearest, ndc.z);
	}
	if (any(greaterThan(uv_min, vec2(1.0))) || any(lessThan(uv_max, vec2(0.0)))) {
		return false;
	}
	uv_min = clamp(uv_min, vec2(0.0), vec2(1.0));
	uv_max = clamp(uv_max, vec2(0.0), vec2(1.0));
	vec2 extent_px = (uv_max - uv_min) * params.pyramid.xy;
	float mip = clamp(ceil(log2(max(max(extent_px.x, extent_px.y), 1.0))), 0.0, float(params.misc.w) - 1.0);
	float farthest = textureLod(pyramid_tex, vec2(uv_min.x, uv_min.y), mip).x;
	farthest = min(farthest, textureLod(pyramid_tex, vec2(uv_max.x, uv_min.y), mip).x);
	farthest = min(farthest, textureLod(pyramid_tex, vec2(uv_min.x, uv_max.y), mip).x);
	farthest = min(farthest, textureLod(pyramid_tex, vec2(uv_max.x, uv_max.y), mip).x);
	return nearest < farthest;
}

void main() {
	uint i = gl_GlobalInvocationID.x;
	if (i >= params.misc.x) {
		return;
	}
	Cluster c = clusters[i];
	bool hiz = (params.misc.z & FLAG_HIZ) != 0u;
	if (push.mode == 2u) {
		if (candidate(c, false)) {
			uint slot = atomicAdd(count, 1u);
			commands[slot] = Command(c.index_count, 1u, c.first_index, 0, params.misc.y);
		}
		return;
	}
	bool cand = candidate(c, true);
	if (push.mode == 0u) {
		if (!cand) {
			if (hiz) {
				visible[i] = 0u;
			}
			return;
		}
		if (hiz) {
			// The plain set (all candidates) serves frames in which the two-pass scheme cannot run.
			uint plain_slot = atomicAdd(count_plain, 1u);
			commands_plain[plain_slot] = Command(c.index_count, 1u, c.first_index, 0, params.misc.y);
			if (visible[i] == 0u) {
				return; // Tested by the resolve step after the depth pre-pass.
			}
		}
		uint slot = atomicAdd(count, 1u);
		commands[slot] = Command(c.index_count, 1u, c.first_index, 0, params.misc.y);
	} else {
		if (!hiz || !cand) {
			return;
		}
		bool hidden = (params.misc.z & FLAG_PYRAMID) != 0u && occluded(c);
		uint was = visible[i];
		visible[i] = hidden ? 0u : 1u;
		if (!hidden && was == 0u) {
			uint slot = atomicAdd(count_b, 1u);
			commands_b[slot] = Command(c.index_count, 1u, c.first_index, 0, params.misc.y);
		}
	}
}
)";

void BBMeshGPU::_free() {
	if (registered) {
		RendererRD::MeshStorage *ms = RendererRD::MeshStorage::get_singleton();
		if (ms) {
			ms->cluster_draw_provider_remove(this);
		}
		registered = false;
	}
	select_done = false;
	if (rd == nullptr) {
		return;
	}
	RID rids[] = { uniform_set_main, uniform_set_shadow, pipeline, shader, cluster_buffer, command_buffer[0], command_buffer[1], command_buffer[2], count_buffer[0], count_buffer[1], count_buffer[2], command_buffer[3], count_buffer[3], visible_buffer, params_buffer, default_pyramid, pyramid_sampler };
	for (RID r : rids) {
		if (r.is_valid()) {
			rd->free_rid(r);
		}
	}
	uniform_set_main = uniform_set_shadow = pipeline = shader = cluster_buffer = visible_buffer = params_buffer = default_pyramid = pyramid_sampler = RID();
	for (int i = 0; i < 4; i++) {
		command_buffer[i] = count_buffer[i] = RID();
	}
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

	for (int i = 0; i < 4; i++) {
		command_buffer[i] = rd->storage_buffer_create(cluster_count * COMMAND_STRIDE, Vector<uint8_t>(), RenderingDevice::STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT);
		count_buffer[i] = rd->storage_buffer_create(4, Vector<uint8_t>(), RenderingDevice::STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT);
	}
	Vector<uint8_t> zeros;
	zeros.resize(cluster_count * 4);
	zeros.fill(0);
	visible_buffer = rd->storage_buffer_create(zeros.size(), zeros);
	params_buffer = rd->storage_buffer_create(sizeof(float) * 52);

	// A 1x1 black pyramid for the dispatches that do not use one, and its sampler.
	RenderingDevice::TextureFormat tf;
	tf.format = RenderingDevice::DATA_FORMAT_R32_SFLOAT;
	tf.width = 1;
	tf.height = 1;
	tf.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_CAN_UPDATE_BIT;
	Vector<uint8_t> black;
	black.resize(4);
	black.fill(0);
	default_pyramid = rd->texture_create(tf, RenderingDevice::TextureView(), Vector<Vector<uint8_t>>{ black });
	RenderingDevice::SamplerState ss;
	ss.min_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
	ss.mag_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
	ss.mip_filter = RenderingDevice::SAMPLER_FILTER_NEAREST;
	ss.repeat_u = ss.repeat_v = ss.repeat_w = RenderingDevice::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
	pyramid_sampler = rd->sampler_create(ss);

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

	// Set 0 for the main passes writes set A and B; the one for the shadow set writes the shadow commands as "A".
	for (int variant = 0; variant < 2; variant++) {
		Vector<RenderingDevice::Uniform> uniforms;
		const RID buffers[9] = { cluster_buffer, command_buffer[variant == 0 ? SET_A : SET_SHADOW], count_buffer[variant == 0 ? SET_A : SET_SHADOW], command_buffer[SET_B], count_buffer[SET_B], visible_buffer, params_buffer, command_buffer[SET_PLAIN], count_buffer[SET_PLAIN] };
		for (int b = 0; b < 9; b++) {
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.binding = b;
			u.append_id(buffers[b]);
			uniforms.push_back(u);
		}
		(variant == 0 ? uniform_set_main : uniform_set_shadow) = rd->uniform_set_create(uniforms, shader, 0);
	}

	if (!local_device) {
		RendererRD::MeshStorage *ms = RendererRD::MeshStorage::get_singleton();
		if (ms) {
			ms->cluster_draw_provider_add(this);
			registered = true;
		}
	}
	return true;
}

void BBMeshGPU::_write_params(const SelectParams &p_params, uint32_t p_flags) {
	float block[52] = {};
	for (int i = 0; i < 6; i++) {
		block[i * 4 + 0] = p_params.planes[i].normal.x;
		block[i * 4 + 1] = p_params.planes[i].normal.y;
		block[i * 4 + 2] = p_params.planes[i].normal.z;
		block[i * 4 + 3] = p_params.planes[i].d;
	}
	// 24..39: clip_from_object, written by resolve_cluster_draws().
	block[40] = p_params.camera_local.x;
	block[41] = p_params.camera_local.y;
	block[42] = p_params.camera_local.z;
	block[43] = p_params.pixel_factor / MAX(p_params.threshold_px, 1e-6f);
	uint32_t *misc = reinterpret_cast<uint32_t *>(block + 44);
	misc[0] = cluster_count;
	misc[1] = p_params.instance_slot;
	misc[2] = p_flags;
	misc[3] = 1;
	rd->buffer_update(params_buffer, 0, sizeof(float) * 24, block);
	rd->buffer_update(params_buffer, sizeof(float) * 40, sizeof(float) * 12, block + 40);
}

void BBMeshGPU::_dispatch(uint32_t p_mode, RID p_uniform_set, RID p_pyramid_set) {
	const uint32_t push[4] = { p_mode, 0, 0, 0 };
	RenderingDevice::ComputeListID cl = rd->compute_list_begin();
	rd->compute_list_bind_compute_pipeline(cl, pipeline);
	rd->compute_list_bind_uniform_set(cl, p_uniform_set, 0);
	rd->compute_list_bind_uniform_set(cl, p_pyramid_set, 1);
	rd->compute_list_set_push_constant(cl, push, sizeof(push));
	rd->compute_list_dispatch(cl, (cluster_count + 63) / 64, 1, 1);
	rd->compute_list_end();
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
	const CommandSet set = p_shadow ? SET_SHADOW : SET_A;
	// Entries behind the count must be empty draws for drivers without indirect count.
	rd->buffer_clear(command_buffer[set], 0, cluster_count * COMMAND_STRIDE);
	rd->buffer_clear(count_buffer[set], 0, 4);

	RID pyramid_set;
	{
		Vector<RenderingDevice::Uniform> uniforms;
		RenderingDevice::Uniform u;
		u.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
		u.binding = 0;
		u.append_id(pyramid_sampler);
		u.append_id(default_pyramid);
		uniforms.push_back(u);
		pyramid_set = rd->uniform_set_create(uniforms, shader, 1);
	}
	if (!p_shadow) {
		// The shadow set is selected from the same parameters right after; the resolve step reads them again.
		pending = p_params;
		// Shadow selections must not be culled with the camera's view: casters outside the frustum or facing away
		// from the camera still throw shadows into it (mode 2 ignores the flags).
		uint32_t flags = 0;
		if (p_params.frustum_culling) {
			flags |= 1u;
		}
		if (p_params.cone_culling) {
			flags |= 2u;
		}
		if (p_params.occlusion_culling) {
			flags |= 4u;
		}
		last_flags = flags;
		_write_params(p_params, flags);
		// Set B is refilled by the resolve step; until then it is empty.
		rd->buffer_clear(command_buffer[SET_B], 0, cluster_count * COMMAND_STRIDE);
		rd->buffer_clear(count_buffer[SET_B], 0, 4);
		if (p_params.occlusion_culling) {
			rd->buffer_clear(command_buffer[SET_PLAIN], 0, cluster_count * COMMAND_STRIDE);
			rd->buffer_clear(count_buffer[SET_PLAIN], 0, 4);
		}
		_dispatch(0, uniform_set_main, pyramid_set);
		select_done = true;
	} else {
		_dispatch(2, uniform_set_shadow, pyramid_set);
	}
	rd->free_rid(pyramid_set);
}

void BBMeshGPU::resolve_cluster_draws(RID p_pyramid, const Projection &p_clip_from_world, const Size2i &p_pyramid_size, int p_mip_count) {
	if (!is_ready() || !select_done || !pending.occlusion_culling) {
		return;
	}
	// Everything of set B: clusters that are not in A (not visible last frame) and are not hidden by the pyramid.
	rd->buffer_clear(command_buffer[SET_B], 0, cluster_count * COMMAND_STRIDE);
	rd->buffer_clear(count_buffer[SET_B], 0, 4);
	const bool pyramid_valid = p_pyramid.is_valid() && p_mip_count > 0;
	float block[20] = {};
	const Projection clip_from_object = p_clip_from_world * Projection(pending.model);
	for (int c = 0; c < 4; c++) {
		for (int r = 0; r < 4; r++) {
			block[c * 4 + r] = clip_from_object.columns[c][r];
		}
	}
	uint32_t misc[4] = { (uint32_t)cluster_count, pending.instance_slot, last_flags | (pyramid_valid ? 8u : 0u), (uint32_t)MAX(p_mip_count, 1) };
	float pyramid_size[4] = { (float)p_pyramid_size.x, (float)p_pyramid_size.y, 0, 0 };
	rd->buffer_update(params_buffer, sizeof(float) * 24, sizeof(float) * 16, block);
	rd->buffer_update(params_buffer, sizeof(float) * 44, sizeof(float) * 4, misc);
	rd->buffer_update(params_buffer, sizeof(float) * 48, sizeof(float) * 4, pyramid_size);

	Vector<RenderingDevice::Uniform> uniforms;
	RenderingDevice::Uniform u;
	u.uniform_type = RenderingDevice::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE;
	u.binding = 0;
	u.append_id(pyramid_sampler);
	u.append_id(pyramid_valid ? p_pyramid : default_pyramid);
	uniforms.push_back(u);
	RID pyramid_set = rd->uniform_set_create(uniforms, shader, 1);
	_dispatch(1, uniform_set_main, pyramid_set);
	rd->free_rid(pyramid_set);
}

void BBMeshGPU::run_pending() {
	if (!is_ready()) {
		return;
	}
	const SelectParams params = pending;
	select_view(params, false);
	select_view(params, true);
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

int BBMeshGPU::read_back_command_count(int p_set) const {
	ERR_FAIL_COND_V(!is_ready(), 0);
	ERR_FAIL_INDEX_V(p_set, 4, 0);
	if (local_device) {
		rd->submit();
		rd->sync();
	}
	Vector<uint8_t> d = rd->buffer_get_data(count_buffer[p_set]);
	return (int)*reinterpret_cast<const uint32_t *>(d.ptr());
}

int BBMeshGPU::read_back_index_count(int p_set) const {
	const int n = read_back_command_count(p_set);
	if (n == 0) {
		return 0;
	}
	Vector<uint8_t> d = rd->buffer_get_data(command_buffer[p_set], 0, n * COMMAND_STRIDE);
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
	ClassDB::bind_method(D_METHOD("read_back_command_count", "set"), &BBMeshGPU::read_back_command_count, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("read_back_index_count", "set"), &BBMeshGPU::read_back_index_count, DEFVAL(0));
}

BBMeshGPU::~BBMeshGPU() {
	_free();
}

#endif // RD_ENABLED
