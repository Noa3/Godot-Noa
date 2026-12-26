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
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/viewport.h"

Vector<BBMeshInstance *> BBMeshInstance::instances;
uint64_t BBMeshInstance::global_frame = UINT64_MAX;
float BBMeshInstance::global_threshold = 0.0f;
int BBMeshInstance::global_triangles = 0;

bool BBMeshInstance::_get_view(Vector3 &r_camera_local, float &r_pixel_factor) const {
	Viewport *vp = get_viewport();
	if (!vp) {
		return false;
	}
	Camera3D *cam = vp->get_camera_3d();
	if (!cam) {
		return false;
	}
	if (cam->get_projection() == Camera3D::PROJECTION_PERSPECTIVE) {
		r_pixel_factor = vp->get_visible_rect().size.y / (2.0f * Math::tan(Math::deg_to_rad(cam->get_fov()) * 0.5f));
	} else {
		r_pixel_factor = 1e9f; // Orthogonal: finest level.
	}
	r_camera_local = get_global_transform().affine_inverse().xform(cam->get_global_transform().origin);
	return true;
}

// Finds the smallest shared pixel threshold such that all instances together stay within the budget.
// Instances are weighted by their projected error automatically: far or small objects lose detail first.
float BBMeshInstance::_get_global_threshold(int p_budget) {
	const uint64_t frame = Engine::get_singleton()->get_process_frames();
	if (frame == global_frame) {
		return global_threshold;
	}
	global_frame = frame;
	struct View {
		BBMeshInstance *inst;
		Vector3 local;
		float factor;
	};
	Vector<View> views;
	for (BBMeshInstance *inst : instances) {
		View v;
		v.inst = inst;
		if (inst->cluster_data.is_valid() && inst->is_visible_in_tree() && inst->_get_view(v.local, v.factor)) {
			views.push_back(v);
		}
	}
	auto total_at = [&](float p_thr) {
		int total = 0;
		for (const View &v : views) {
			total += v.inst->cluster_data->count_selected_triangles(v.local, v.factor, p_thr);
		}
		return total;
	};
	float lo = 0.001f, hi = 100000.0f;
	if (total_at(lo) <= p_budget) {
		hi = lo;
	} else {
		for (int i = 0; i < 24; i++) {
			float mid = Math::sqrt(lo * hi);
			if (total_at(mid) <= p_budget) {
				hi = mid;
			} else {
				lo = mid;
			}
		}
	}
	global_threshold = hi;
	global_triangles = total_at(hi);
	return hi;
}

void BBMeshInstance::_bind_methods() {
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
	ClassDB::bind_method(D_METHOD("update_now", "camera_world", "pixel_factor"), &BBMeshInstance::update_now);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "cluster_data", PROPERTY_HINT_RESOURCE_TYPE, "BBMeshData"), "set_cluster_data", "get_cluster_data");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "error_threshold_px", PROPERTY_HINT_RANGE, "0.1,16,0.1,or_greater"), "set_error_threshold_px", "get_error_threshold_px");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "triangle_budget", PROPERTY_HINT_RANGE, "0,100000000,1000,or_greater"), "set_triangle_budget", "get_triangle_budget");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "update_interval", PROPERTY_HINT_RANGE, "0,1,0.01,suffix:s"), "set_update_interval", "get_update_interval");
}

void BBMeshInstance::set_cluster_data(const Ref<BBMeshData> &p_data) {
	cluster_data = p_data;
	last_hash = 0;
	dynamic_mesh.unref();
	set_mesh(Ref<Mesh>());
	time_since_update = update_interval;
	set_process(cluster_data.is_valid() && is_inside_tree());
}

void BBMeshInstance::update_now(const Vector3 &p_camera_world, float p_pixel_factor) {
	if (cluster_data.is_null() || cluster_data->get_cluster_count() == 0) {
		return;
	}
	Vector3 local = get_global_transform().affine_inverse().xform(p_camera_world);
	const bool enabled = GLOBAL_GET("rendering/bb_mesh/enabled");
	// The pixel threshold is the quality target. Budgets only cap the triangle count by raising it.
	float thr = error_threshold_px;
	if (!enabled) {
		thr = 0.0001f;
	} else {
		if (triangle_budget > 0) {
			thr = MAX(thr, cluster_data->find_threshold_for_budget(local, p_pixel_factor, triangle_budget));
		}
		const int view_budget = GLOBAL_GET("rendering/bb_mesh/view_triangle_budget");
		if (view_budget > 0) {
			thr = MAX(thr, _get_global_threshold(view_budget));
		}
	}
	PackedInt32Array idx = cluster_data->select_indices(local, p_pixel_factor, thr);
	uint32_t h = idx.size();
	// Cheap hash over the indices; detects a changed selection.
	for (int i = 0; i < idx.size(); i += 7) {
		h = h * 16777619u ^ (uint32_t)idx[i];
	}
	if ((int)h == last_hash && dynamic_mesh.is_valid()) {
		return;
	}
	last_hash = (int)h;
	selected_indices = idx.size();
	if (idx.is_empty()) {
		set_mesh(Ref<Mesh>());
		dynamic_mesh.unref();
		return;
	}
	Array arrays = cluster_data->get_surface_arrays().duplicate();
	arrays[Mesh::ARRAY_INDEX] = idx;
	Ref<ArrayMesh> m;
	m.instantiate();
	m->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	dynamic_mesh = m;
	set_mesh(m);
}

void BBMeshInstance::_update_selection() {
	Vector3 local;
	float pixel_factor;
	if (!_get_view(local, pixel_factor)) {
		return;
	}
	update_now(get_global_transform().xform(local), pixel_factor);
}

void BBMeshInstance::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			instances.push_back(this);
			set_process(cluster_data.is_valid());
		} break;
		case NOTIFICATION_EXIT_TREE: {
			instances.erase(this);
		} break;
		case NOTIFICATION_PROCESS: {
			time_since_update += get_process_delta_time();
			if (time_since_update >= update_interval) {
				time_since_update = 0.0f;
				_update_selection();
			}
		} break;
	}
}
