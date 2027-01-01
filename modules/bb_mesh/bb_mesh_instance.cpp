/**************************************************************************/
/*  bb_mesh_instance.cpp                                                  */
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

#include "bb_mesh_instance.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/viewport.h"
#include "scene/resources/material.h"
#include "servers/rendering/rendering_server.h"

#ifdef RD_ENABLED
#include "servers/rendering/renderer_rd/storage_rd/mesh_storage.h"
#endif

#include <algorithm>

Vector<BBMeshInstance *> BBMeshInstance::instances;
uint64_t BBMeshInstance::scheduler_frame = UINT64_MAX;
uint64_t BBMeshInstance::global_frame = UINT64_MAX;
float BBMeshInstance::global_threshold = 0.0f;
double BBMeshInstance::scheduler_ms = 0.0;

static Vector<uint8_t> scratch; // Shared index scratch buffer.

bool BBMeshInstance::_get_view(View &r_view) const {
	Viewport *vp = get_viewport();
	if (!vp) {
		return false;
	}
	Camera3D *cam = vp->get_camera_3d();
	if (!cam) {
		return false;
	}
	if (cam->get_projection() == Camera3D::PROJECTION_PERSPECTIVE) {
		r_view.factor = vp->get_visible_rect().size.y / (2.0f * Math::tan(Math::deg_to_rad(cam->get_fov()) * 0.5f));
	} else {
		r_view.factor = 1e9f; // Orthogonal: finest level.
	}
	r_view.local = get_global_transform().affine_inverse().xform(cam->get_global_transform().origin);
	return true;
}

// Re-select only when the camera moved by more than 2 % of its distance to the mesh surface,
// or when settings changed. At a 1 px threshold this changes the projected error by about 2 %.
bool BBMeshInstance::_ray_tracing_active() {
	return (bool)GLOBAL_GET("rendering/bb_mesh/enabled") && RS::get_singleton()->get_effective_raytracing_mode() != RSE::RAYTRACING_MODE_OFF;
}

bool BBMeshInstance::_needs_update(const View &p_view, float p_global_threshold) const {
	if (_ray_tracing_active()) {
		// Ray tracing: the geometry must not change with the camera (it would rebuild the BLAS).
		return dirty || dynamic_mesh.is_null() || !rt_stable;
	}
	if (rt_stable) {
		return true; // Ray tracing was switched off: go back to the camera dependent selection.
	}
	if (dirty || dynamic_mesh.is_null() || p_view.factor != last_factor) {
		return true;
	}
	if (p_global_threshold > 0.0f && (p_global_threshold > last_global_threshold * 1.05f || p_global_threshold < last_global_threshold * 0.95f)) {
		return true;
	}
	const float radius = cluster_data->get_bounding_radius();
	const float dist = MAX(p_view.local.length() - radius, 0.01f * radius);
	return (p_view.local - last_local).length() > 0.02f * dist;
}

void BBMeshInstance::_create_surface(int p_count, bool p_exact) {
	// Capacity with some slack, so later selections usually fit without recreating the surface.
	capacity = MIN(((int)(p_count * 1.6f) / 3 + 1) * 3, MAX(cluster_data->get_total_index_count(), 3));
	capacity = MAX(capacity, p_count);
	if (p_exact) {
		capacity = p_count; // No padding triangles in the ray tracing geometry.
	}
	const int stride = index16 ? 2 : 4;
	// The vertex data is converted only once per BBMeshData; here only the index data is filled in.
	RenderingServerTypes::SurfaceData sd = cluster_data->get_surface_cache();
	sd.index_data.resize(capacity * stride);
	memcpy(sd.index_data.ptrw(), scratch.ptr(), p_count * stride);
	memset(sd.index_data.ptrw() + p_count * stride, 0, (capacity - p_count) * stride);
	sd.index_count = capacity;
	if (dynamic_mesh.is_null()) {
		dynamic_mesh.instantiate();
		dynamic_mesh->add_surface(sd.format, Mesh::PRIMITIVE_TRIANGLES, sd.vertex_data, sd.attribute_data, sd.skin_data, sd.vertex_count, sd.index_data, sd.index_count, sd.aabb, sd.blend_shape_data, sd.bone_aabbs, sd.lods, sd.uv_scale);
		set_mesh(dynamic_mesh);
	} else {
		// Replace the server-side surface directly; the ArrayMesh keeps its single surface entry.
		RS::get_singleton()->mesh_clear(dynamic_mesh->get_rid());
		RS::get_singleton()->mesh_add_surface(dynamic_mesh->get_rid(), sd);
	}
	last_count = p_count;
}

void BBMeshInstance::_apply(const View &p_view, float p_global_threshold) {
	const bool enabled = GLOBAL_GET("rendering/bb_mesh/enabled");
	if (enabled && _ray_tracing_active()) {
		// Stable simplified version for the acceleration structures: camera independent, built once.
		index16 = true;
		PackedVector3Array rt_verts = cluster_data->get_surface_arrays()[Mesh::ARRAY_VERTEX];
		index16 = rt_verts.size() <= 65536;
		const int rt_needed = cluster_data->get_total_index_count() * (index16 ? 2 : 4);
		if (scratch.size() < rt_needed) {
			scratch.resize(rt_needed);
		}
		const float max_error = (float)(double)GLOBAL_GET("rendering/bb_mesh/rt_error_fraction") * cluster_data->get_bounding_radius();
		const int rt_count = cluster_data->select_stable_into(max_error, scratch.ptrw(), index16);
		dirty = false;
		rt_stable = true;
		last_update_frame = Engine::get_singleton()->get_process_frames();
		selected_indices = rt_count;
		if (rt_count > 0) {
			_create_surface(rt_count, true);
		}
		return;
	}
	rt_stable = false;
	// The pixel threshold is the quality target. Budgets only cap the triangle count by raising it.
	float thr = error_threshold_px;
	if (!enabled) {
		thr = 0.0001f;
	} else {
		if (triangle_budget > 0) {
			thr = MAX(thr, cluster_data->find_threshold_for_budget(p_view.local, p_view.factor, triangle_budget));
		}
		thr = MAX(thr, p_global_threshold);
	}

	index16 = true;
	Array arrays = cluster_data->get_surface_arrays();
	PackedVector3Array verts = arrays[Mesh::ARRAY_VERTEX];
	index16 = verts.size() <= 65536;
	const int needed = cluster_data->get_total_index_count() * (index16 ? 2 : 4);
	if (scratch.size() < needed) {
		scratch.resize(needed);
	}
	const int count = cluster_data->select_into(p_view.local, p_view.factor, thr, scratch.ptrw(), index16);

	last_local = p_view.local;
	last_factor = p_view.factor;
	last_global_threshold = p_global_threshold;
	dirty = false;
	last_update_frame = Engine::get_singleton()->get_process_frames();
	selected_indices = count;
	if (count == 0) {
		return;
	}

	if (dynamic_mesh.is_null() || count > capacity || count < capacity / 3) {
		_create_surface(count, false);
		return;
	}
	// Fits: rewrite only the index region (selected indices + zero padding over the previous tail).
	const int stride = index16 ? 2 : 4;
	const int write_count = MAX(count, last_count);
	if (write_count > count) {
		memset(scratch.ptrw() + count * stride, 0, (write_count - count) * stride);
	}
	Vector<uint8_t> bytes;
	bytes.resize(write_count * stride);
	memcpy(bytes.ptrw(), scratch.ptr(), write_count * stride);
	RS::get_singleton()->mesh_surface_update_index_region(dynamic_mesh->get_rid(), 0, 0, bytes);
	last_count = count;
}

#ifdef RD_ENABLED
bool BBMeshInstance::_gpu_wanted() const {
	if (!(bool)GLOBAL_GET("rendering/bb_mesh/enabled") || !(bool)GLOBAL_GET("rendering/bb_mesh/gpu") || _ray_tracing_active()) {
		return false;
	}
	// Only the clustered Forward+ renderer has the indirect draw hook.
	return RenderingServer::get_singleton()->get_current_rendering_method() == "forward_plus" && RenderingServer::get_singleton()->get_rendering_device() != nullptr;
}

// Back face culling of clusters is only right when the material culls back faces (and is not double sided).
bool BBMeshInstance::_cones_valid_for_material() const {
	if (cone_culling == 1) {
		return true;
	}
	if (cone_culling == 2) {
		return false;
	}
	Ref<Material> m = get_active_material(0);
	if (m.is_null()) {
		return true; // The default material culls back faces.
	}
	Ref<BaseMaterial3D> bm = m;
	return bm.is_valid() && bm->get_cull_mode() == BaseMaterial3D::CULL_BACK;
}

void BBMeshInstance::_gpu_render_thread_set(Ref<BBMeshGPU> p_gpu, RID p_mesh, bool p_plain) {
	RendererRD::MeshStorage *ms = RendererRD::MeshStorage::get_singleton();
	if (ms && p_gpu->is_ready()) {
		ms->mesh_surface_set_cluster_draw(p_mesh, 0, p_gpu->get_command_buffer(BBMeshGPU::SET_A), p_gpu->get_count_buffer(BBMeshGPU::SET_A), p_gpu->get_command_buffer(BBMeshGPU::SET_SHADOW), p_gpu->get_count_buffer(BBMeshGPU::SET_SHADOW), p_gpu->get_max_draw_count(), p_gpu->get_command_buffer(BBMeshGPU::SET_B), p_gpu->get_count_buffer(BBMeshGPU::SET_B), p_plain ? p_gpu->get_command_buffer(BBMeshGPU::SET_PLAIN) : RID(), p_plain ? p_gpu->get_count_buffer(BBMeshGPU::SET_PLAIN) : RID());
	}
}

void BBMeshInstance::_gpu_render_thread_clear(RID p_mesh) {
	RendererRD::MeshStorage *ms = RendererRD::MeshStorage::get_singleton();
	if (ms) {
		ms->mesh_surface_set_cluster_draw(p_mesh, 0, RID(), RID(), RID(), RID(), 0);
	}
}

void BBMeshInstance::_gpu_setup() {
	// One surface with the indices of all clusters, one after another: the GPU picks ranges of it.
	Array arrays = cluster_data->get_surface_arrays();
	PackedVector3Array verts = arrays[Mesh::ARRAY_VERTEX];
	index16 = verts.size() <= 65536;
	const PackedInt32Array all = cluster_data->get_indices();
	const int stride = index16 ? 2 : 4;
	RenderingServerTypes::SurfaceData sd = cluster_data->get_surface_cache();
	sd.index_data.resize(all.size() * stride);
	if (index16) {
		uint16_t *w = reinterpret_cast<uint16_t *>(sd.index_data.ptrw());
		for (int i = 0; i < all.size(); i++) {
			w[i] = (uint16_t)all[i];
		}
	} else {
		memcpy(sd.index_data.ptrw(), all.ptr(), all.size() * stride);
	}
	sd.index_count = all.size();
	dynamic_mesh.instantiate();
	dynamic_mesh->add_surface(sd.format, Mesh::PRIMITIVE_TRIANGLES, sd.vertex_data, sd.attribute_data, sd.skin_data, sd.vertex_count, sd.index_data, sd.index_count, sd.aabb, sd.blend_shape_data, sd.bone_aabbs, sd.lods, sd.uv_scale);
	set_mesh(dynamic_mesh);
	capacity = all.size();
	selected_indices = 0;

	gpu.instantiate();
	RS::get_singleton()->call_on_render_thread(callable_mp(gpu.ptr(), &BBMeshGPU::create).bind(cluster_data));
	RS::get_singleton()->call_on_render_thread(callable_mp_static(&BBMeshInstance::_gpu_render_thread_set).bind(gpu, dynamic_mesh->get_rid(), false));
	gpu_active = true;
}

void BBMeshInstance::_gpu_teardown() {
	if (!gpu_active) {
		return;
	}
	if (dynamic_mesh.is_valid()) {
		RS::get_singleton()->call_on_render_thread(callable_mp_static(&BBMeshInstance::_gpu_render_thread_clear).bind(dynamic_mesh->get_rid()));
	}
	gpu.unref();
	gpu_active = false;
	// Back to the CPU path: the surface holds all clusters, it is rebuilt on the next selection.
	dynamic_mesh.unref();
	set_mesh(Ref<Mesh>());
	capacity = 0;
	last_count = 0;
	dirty = true;
}

void BBMeshInstance::_gpu_update(float p_global_threshold, bool p_culling, bool p_occlusion, bool p_plain_only, Vector<BBMeshGPU::BatchEntry> &r_batch) {
	View view;
	if (!_get_view(view) || !gpu.is_valid()) {
		return;
	}
	Camera3D *cam = get_viewport()->get_camera_3d();
	const Transform3D xf = get_global_transform();
	BBMeshGPU::SelectParams params;
	params.camera_local = view.local;
	params.pixel_factor = view.factor;
	params.threshold_px = MAX(error_threshold_px, p_global_threshold);
	params.camera_world = cam ? cam->get_global_transform().origin : Vector3();
	params.model = xf;
	if (p_culling) {
		// Culling in object space needs a uniform scale and no mirroring (the planes and the normal cones are
		// not valid otherwise); everything is then simply drawn.
		const Vector3 sc = xf.basis.get_scale_abs();
		const float lo = MIN(sc.x, MIN(sc.y, sc.z)), hi = MAX(sc.x, MAX(sc.y, sc.z));
		const bool uniform = lo > 1e-6f && hi / lo < 1.01f;
		if (uniform && cam) {
			// One frustum per camera and frame, not per instance.
			static Camera3D *frustum_cam = nullptr;
			static uint64_t frustum_frame = UINT64_MAX;
			static Vector<Plane> world;
			const uint64_t now = Engine::get_singleton()->get_process_frames();
			if (frustum_cam != cam || frustum_frame != now) {
				world = cam->get_frustum();
				frustum_cam = cam;
				frustum_frame = now;
			}
			if (world.size() == 6) {
				params.frustum_culling = true;
				for (int i = 0; i < 6; i++) {
					Vector3 n = xf.basis.xform_inv(world[i].normal);
					const float d = world[i].d - world[i].normal.dot(xf.origin);
					const float len = n.length();
					params.planes[i] = Plane(n / len, d / len);
				}
			}
			// The cone test assumes view rays from the camera position: not valid for an orthogonal camera
			// (parallel rays) and not for mirrored transforms (front faces turn around).
			// Occlusion culling (two-pass Hi-Z) projects the cluster boxes with the model matrix: any transform works,
			// but it needs a camera and the frustum planes' scale rules do not apply.
			params.occlusion_culling = p_occlusion;
			params.cone_culling = cam->get_projection() == Camera3D::PROJECTION_PERSPECTIVE && xf.basis.determinant() > 0.0f && _cones_valid_for_material();
		}
	}
	params.force_plain = params.occlusion_culling && p_plain_only;
	if (params.occlusion_culling != gpu_plain_set) {
		// Frames without a depth pyramid draw the plain set; it exists only while occlusion culling is on.
		gpu_plain_set = params.occlusion_culling;
		RS::get_singleton()->call_on_render_thread(callable_mp_static(&BBMeshInstance::_gpu_render_thread_set).bind(gpu, dynamic_mesh->get_rid(), gpu_plain_set));
	}
	// With occlusion culling the visible bits change every frame, so set A has to be rebuilt every frame too.
	if (!params.occlusion_culling && gpu->is_unchanged(params)) {
		return; // Same view as last frame: the command buffers are still right.
	}
	BBMeshGPU::BatchEntry entry;
	entry.gpu = gpu;
	entry.params = params;
	r_batch.push_back(entry);
}

int BBMeshInstance::get_gpu_cluster_count(int p_set) const {
	if (!gpu.is_valid() || !gpu->is_ready()) {
		return 0;
	}
	return p_set >= 0 ? gpu->read_back_command_count(p_set) : gpu->read_back_command_count(BBMeshGPU::SET_A) + gpu->read_back_command_count(BBMeshGPU::SET_B);
}

int BBMeshInstance::get_gpu_triangle_count(int p_set) const {
	if (!gpu.is_valid() || !gpu->is_ready()) {
		return 0;
	}
	return p_set >= 0 ? gpu->read_back_index_count(p_set) / 3 : (gpu->read_back_index_count(BBMeshGPU::SET_A) + gpu->read_back_index_count(BBMeshGPU::SET_B)) / 3;
}
#else
int BBMeshInstance::get_gpu_cluster_count(int p_set) const {
	return 0;
}

int BBMeshInstance::get_gpu_triangle_count(int p_set) const {
	return 0;
}
#endif

float BBMeshInstance::_compute_global_threshold(int p_budget) {
	const uint64_t frame = Engine::get_singleton()->get_process_frames();
	// The shared threshold changes slowly; recompute it only every few frames.
	if (global_frame != UINT64_MAX && frame - global_frame < 8) {
		return global_threshold;
	}
	global_frame = frame;
	int64_t diff[BBMeshData::HIST_BINS + 1] = {};
	for (BBMeshInstance *inst : instances) {
		View v;
		if (inst->cluster_data.is_valid() && inst->is_visible_in_tree() && inst->_get_view(v)) {
			inst->cluster_data->add_to_histogram(v.local, v.factor, diff);
		}
	}
	global_threshold = BBMeshData::threshold_from_histogram(diff, p_budget);
	return global_threshold;
}

int BBMeshInstance::get_view_triangle_count() {
	int total = 0;
	for (BBMeshInstance *inst : instances) {
		if (inst->is_visible_in_tree()) {
			total += inst->selected_indices / 3;
		}
	}
	return total;
}

// Runs once per frame for all instances. Instances that waited longest go first, up to a work limit.
void BBMeshInstance::_run_scheduler() {
	const uint64_t frame = Engine::get_singleton()->get_process_frames();
	if (frame == scheduler_frame) {
		return;
	}
	scheduler_frame = frame;
	const uint64_t t_start = OS::get_singleton()->get_ticks_usec();
	const bool enabled = GLOBAL_GET("rendering/bb_mesh/enabled");
	const int view_budget = enabled ? (int)GLOBAL_GET("rendering/bb_mesh/view_triangle_budget") : 0;
	const int64_t max_tests = GLOBAL_GET("rendering/bb_mesh/max_cluster_tests_per_frame");
	const float gthr = view_budget > 0 ? _compute_global_threshold(view_budget) : 0.0f;

	struct Job {
		BBMeshInstance *inst;
		View view;
	};
	Vector<Job> jobs;
#ifdef RD_ENABLED
	const bool gpu_culling = GLOBAL_GET("rendering/bb_mesh/gpu_culling");
	const bool gpu_occlusion = GLOBAL_GET("rendering/bb_mesh/gpu_occlusion");
	const bool gpu_plain_only = GLOBAL_GET("rendering/bb_mesh/gpu_occlusion_plain_only");
	Vector<BBMeshGPU::BatchEntry> gpu_batch;
#endif
	for (BBMeshInstance *inst : instances) {
#ifdef RD_ENABLED
		if (inst->cluster_data.is_valid() && inst->cluster_data->get_cluster_count() > 0) {
			const bool want = inst->_gpu_wanted() && inst->is_inside_tree();
			if (inst->gpu_active && !want) {
				inst->_gpu_teardown();
			} else if (!inst->gpu_active && want) {
				inst->_gpu_setup();
			}
			if (inst->gpu_active) {
				if (inst->is_visible_in_tree()) {
					inst->_gpu_update(gthr, gpu_culling, gpu_occlusion, gpu_plain_only, gpu_batch);
				}
				continue;
			}
		}
#endif
		if (inst->cluster_data.is_null() || inst->cluster_data->get_cluster_count() == 0 || !inst->is_visible_in_tree() || inst->time_since_update < inst->update_interval) {
			continue;
		}
		Job j;
		j.inst = inst;
		if (inst->_get_view(j.view) && inst->_needs_update(j.view, gthr)) {
			jobs.push_back(j);
		}
	}
#ifdef RD_ENABLED
	if (!gpu_batch.is_empty()) {
		// One call for all instances; the batch is freed on the render thread.
		Vector<BBMeshGPU::BatchEntry> *heap_batch = memnew(Vector<BBMeshGPU::BatchEntry>(gpu_batch));
		RS::get_singleton()->call_on_render_thread(callable_mp_static(&BBMeshGPU::run_batch_ptr).bind((uint64_t)(uintptr_t)heap_batch));
	}
#endif
	std::stable_sort(jobs.ptrw(), jobs.ptrw() + jobs.size(), [](const Job &a, const Job &b) { return a.inst->last_update_frame < b.inst->last_update_frame; });
	int64_t work = 0;
	for (const Job &j : jobs) {
		if (work >= max_tests && j.inst->dynamic_mesh.is_valid()) {
			break; // Deferred; it will be first in line next frame.
		}
		j.inst->_apply(j.view, gthr);
		j.inst->time_since_update = 0.0f;
		work += j.inst->cluster_data->get_cluster_count();
	}
	scheduler_ms = (OS::get_singleton()->get_ticks_usec() - t_start) / 1000.0;
}

void BBMeshInstance::_bind_methods() {
	ClassDB::bind_static_method("BBMeshInstance", D_METHOD("get_scheduler_time_ms"), &BBMeshInstance::get_scheduler_time_ms);
	ClassDB::bind_static_method("BBMeshInstance", D_METHOD("get_view_triangle_count"), &BBMeshInstance::get_view_triangle_count);
	ClassDB::bind_method(D_METHOD("set_cluster_data", "data"), &BBMeshInstance::set_cluster_data);
	ClassDB::bind_method(D_METHOD("get_cluster_data"), &BBMeshInstance::get_cluster_data);
	ClassDB::bind_method(D_METHOD("set_error_threshold_px", "pixels"), &BBMeshInstance::set_error_threshold_px);
	ClassDB::bind_method(D_METHOD("get_error_threshold_px"), &BBMeshInstance::get_error_threshold_px);
	ClassDB::bind_method(D_METHOD("set_triangle_budget", "triangles"), &BBMeshInstance::set_triangle_budget);
	ClassDB::bind_method(D_METHOD("get_triangle_budget"), &BBMeshInstance::get_triangle_budget);
	ClassDB::bind_method(D_METHOD("set_update_interval", "seconds"), &BBMeshInstance::set_update_interval);
	ClassDB::bind_method(D_METHOD("get_update_interval"), &BBMeshInstance::get_update_interval);
	ClassDB::bind_method(D_METHOD("get_selected_triangle_count"), &BBMeshInstance::get_selected_triangle_count);
	ClassDB::bind_method(D_METHOD("is_gpu_active"), &BBMeshInstance::is_gpu_active);
	ClassDB::bind_method(D_METHOD("get_gpu_cluster_count", "set"), &BBMeshInstance::get_gpu_cluster_count, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("get_gpu_triangle_count", "set"), &BBMeshInstance::get_gpu_triangle_count, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("set_cone_culling", "mode"), &BBMeshInstance::set_cone_culling);
	ClassDB::bind_method(D_METHOD("get_cone_culling"), &BBMeshInstance::get_cone_culling);
	ClassDB::bind_method(D_METHOD("update_now", "camera_world", "pixel_factor"), &BBMeshInstance::update_now);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "cluster_data", PROPERTY_HINT_RESOURCE_TYPE, "BBMeshData"), "set_cluster_data", "get_cluster_data");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "error_threshold_px", PROPERTY_HINT_RANGE, "0.1,16,0.1,or_greater"), "set_error_threshold_px", "get_error_threshold_px");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "triangle_budget", PROPERTY_HINT_RANGE, "0,100000000,1000,or_greater"), "set_triangle_budget", "get_triangle_budget");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cone_culling", PROPERTY_HINT_ENUM, "Automatic,On,Off"), "set_cone_culling", "get_cone_culling");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "update_interval", PROPERTY_HINT_RANGE, "0,1,0.01,suffix:s"), "set_update_interval", "get_update_interval");
}

void BBMeshInstance::set_cluster_data(const Ref<BBMeshData> &p_data) {
#ifdef RD_ENABLED
	_gpu_teardown();
#endif
	cluster_data = p_data;
	dirty = true;
	dynamic_mesh.unref();
	capacity = 0;
	last_count = 0;
	set_mesh(Ref<Mesh>());
	set_process(cluster_data.is_valid() && is_inside_tree());
}

void BBMeshInstance::update_now(const Vector3 &p_camera_world, float p_pixel_factor) {
	if (cluster_data.is_null() || cluster_data->get_cluster_count() == 0) {
		return;
	}
	View v;
	v.local = get_global_transform().affine_inverse().xform(p_camera_world);
	v.factor = p_pixel_factor;
	const int view_budget = (int)GLOBAL_GET("rendering/bb_mesh/view_triangle_budget");
	_apply(v, view_budget > 0 ? _compute_global_threshold(view_budget) : 0.0f);
}

void BBMeshInstance::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			instances.push_back(this);
			set_process(cluster_data.is_valid());
		} break;
		case NOTIFICATION_EXIT_TREE: {
#ifdef RD_ENABLED
			_gpu_teardown();
#endif
			instances.erase(this);
		} break;
		case NOTIFICATION_PROCESS: {
			time_since_update += get_process_delta_time();
			_run_scheduler();
		} break;
	}
}
