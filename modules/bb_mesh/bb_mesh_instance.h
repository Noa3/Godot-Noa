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

#include "scene/3d/mesh_instance_3d.h"

// Displays a BBMeshData. Every `update_interval` seconds the clusters whose projected
// error is below the threshold are selected.
// Prototype: selection runs on the CPU; the index buffer is rebuilt when the selection changes.
class BBMeshInstance : public MeshInstance3D {
	GDCLASS(BBMeshInstance, MeshInstance3D);

	Ref<BBMeshData> cluster_data;
	float error_threshold_px = 1.0f;
	int triangle_budget = 0; // 0 = off, otherwise the triangle budget replaces the pixel threshold.
	float update_interval = 0.1f;
	float time_since_update = 0.0f;
	int last_selected = -1;
	int last_hash = 0;
	int selected_indices = 0;
	Ref<ArrayMesh> dynamic_mesh;

	void _update_selection();
	bool _get_view(Vector3 &r_camera_local, float &r_pixel_factor) const;

	// View-wide triangle budget: one shared pixel threshold for all instances.
	static Vector<BBMeshInstance *> instances;
	static uint64_t global_frame;
	static float global_threshold;
	static int global_triangles;
	static float _get_global_threshold(int p_budget);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_cluster_data(const Ref<BBMeshData> &p_data);
	Ref<BBMeshData> get_cluster_data() const { return cluster_data; }
	void set_error_threshold_px(float p_v) {
		error_threshold_px = MAX(p_v, 0.01f);
		last_hash = 0;
	}
	float get_error_threshold_px() const { return error_threshold_px; }
	void set_triangle_budget(int p_v) {
		triangle_budget = MAX(p_v, 0);
		last_hash = 0;
	}
	int get_triangle_budget() const { return triangle_budget; }
	void set_update_interval(float p_v) { update_interval = MAX(p_v, 0.0f); }
	float get_update_interval() const { return update_interval; }
	static int get_view_triangle_count() { return global_triangles; }
	int get_selected_triangle_count() const { return selected_indices / 3; }
	void update_now(const Vector3 &p_camera_world, float p_pixel_factor);
};
