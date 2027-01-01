/**************************************************************************/
/*  bb_mesh_instance.h                                                    */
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

#pragma once

#include "bb_mesh_data.h"
#include "bb_mesh_gpu.h"

#include "scene/3d/mesh_instance_3d.h"

// Displays a BBMeshData. The cluster selection runs on the CPU, but only when needed:
//  - not while the camera has barely moved (relative to its distance),
//  - at most `rendering/bb_mesh/max_cluster_tests_per_frame` clusters are tested per frame
//    (the instance that waited longest goes first),
//  - the mesh is created once; later updates only rewrite the index buffer.
class BBMeshInstance : public MeshInstance3D {
	GDCLASS(BBMeshInstance, MeshInstance3D);

	Ref<BBMeshData> cluster_data;
	float error_threshold_px = 1.0f;
	int triangle_budget = 0; // 0 = off, otherwise it caps this instance's triangle count.
	float update_interval = 0.0f;
	float time_since_update = 0.0f;

	Ref<ArrayMesh> dynamic_mesh;
	int capacity = 0; // Index count of the surface.
	int last_count = 0; // Indices written last time (including no padding).
	bool index16 = true;
	int selected_indices = 0;
	bool dirty = true;
	bool rt_stable = false; // Showing the stable (camera independent) selection used while ray tracing.
	Vector3 last_local;
	float last_factor = 0.0f;
	float last_global_threshold = 0.0f;
	uint64_t last_update_frame = 0;

	int cone_culling = 0; // 0 = automatic (from the material), 1 = on, 2 = off.

#ifdef RD_ENABLED
	// GPU path (rendering/bb_mesh/gpu, Forward+): the surface holds the indices of all clusters and a compute shader
	// writes the draw commands every frame; see BBMeshGPU and the cluster draw hook in RenderForwardClustered.
	Ref<BBMeshGPU> gpu;
	bool gpu_active = false;
	bool gpu_plain_set = false; // The renderer has the plain command set (occlusion culling on).
	bool _gpu_wanted() const;
	void _gpu_setup();
	void _gpu_teardown();
	void _gpu_update(float p_global_threshold, bool p_culling, bool p_occlusion, bool p_plain_only, Vector<BBMeshGPU::BatchEntry> &r_batch);
	bool _cones_valid_for_material() const;
	static void _gpu_render_thread_set(Ref<BBMeshGPU> p_gpu, RID p_mesh, bool p_plain);
	static void _gpu_render_thread_clear(RID p_mesh);
#endif

	struct View {
		Vector3 local;
		float factor = 0.0f;
	};

	bool _get_view(View &r_view) const;
	bool _needs_update(const View &p_view, float p_global_threshold) const;
	void _apply(const View &p_view, float p_global_threshold);
	void _create_surface(int p_count, bool p_exact);
	static bool _ray_tracing_active();

	// Shared by all instances.
	static Vector<BBMeshInstance *> instances;
	static uint64_t scheduler_frame;
	static uint64_t global_frame;
	static double scheduler_ms;
	static float global_threshold;
	static void _run_scheduler();
	static float _compute_global_threshold(int p_budget);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_cluster_data(const Ref<BBMeshData> &p_data);
	Ref<BBMeshData> get_cluster_data() const { return cluster_data; }
	void set_error_threshold_px(float p_v) {
		error_threshold_px = MAX(p_v, 0.01f);
		dirty = true;
	}
	float get_error_threshold_px() const { return error_threshold_px; }
	void set_triangle_budget(int p_v) {
		triangle_budget = MAX(p_v, 0);
		dirty = true;
	}
	int get_triangle_budget() const { return triangle_budget; }
	void set_update_interval(float p_v) { update_interval = MAX(p_v, 0.0f); }
	float get_update_interval() const { return update_interval; }
	int get_selected_triangle_count() const { return selected_indices / 3; }
	bool is_gpu_active() const {
#ifdef RD_ENABLED
		return gpu_active;
#else
		return false;
#endif
	}
	// Stalls the GPU: number of clusters / triangles the last GPU selection drew in the color pass (tests).
	int get_gpu_cluster_count(int p_set = -1) const; // -1: sets A and B, 0: A (drawn first), 2: B (turned visible).
	int get_gpu_triangle_count(int p_set = -1) const;
	void set_cone_culling(int p_mode) { cone_culling = CLAMP(p_mode, 0, 2); }
	int get_cone_culling() const { return cone_culling; }
	static int get_view_triangle_count();
	// CPU time of the last BBMesh scheduler run (selection and index updates), in milliseconds.
	static double get_scheduler_time_ms() { return scheduler_ms; }
	void update_now(const Vector3 &p_camera_world, float p_pixel_factor);
};
