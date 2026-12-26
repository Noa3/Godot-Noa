/**************************************************************************/
/*  bb_mesh_data.h                                                        */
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

#include "core/io/resource.h"
#include "scene/resources/mesh.h"

// Hierarchy of triangle clusters (cluster LOD built from publicly known methods:
// meshlets, grouping, simplification with a locked border).
// All clusters reference the same original vertices; only the indices differ.
class BBMeshData : public Resource {
	GDCLASS(BBMeshData, Resource);

public:
	// Floats pro Cluster in `bounds`: self(cx,cy,cz,r,err), parent(cx,cy,cz,r,err).
	static constexpr int BOUNDS_STRIDE = 10;

private:
	Array surface_arrays; // Vertex data without ARRAY_INDEX.
	PackedInt32Array indices; // Indices of all clusters, one after another.
	PackedInt32Array ranges; // Per cluster: offset, index count.
	PackedFloat32Array bounds;
	int level_count = 0;

protected:
	static void _bind_methods();

public:
	void set_surface_arrays(const Array &p_arrays) { surface_arrays = p_arrays; }
	Array get_surface_arrays() const { return surface_arrays; }
	void set_indices(const PackedInt32Array &p_v) { indices = p_v; }
	PackedInt32Array get_indices() const { return indices; }
	void set_ranges(const PackedInt32Array &p_v) { ranges = p_v; }
	PackedInt32Array get_ranges() const { return ranges; }
	void set_bounds(const PackedFloat32Array &p_v) { bounds = p_v; }
	PackedFloat32Array get_bounds() const { return bounds; }
	void set_level_count(int p_v) { level_count = p_v; }
	int get_level_count() const { return level_count; }

	int get_cluster_count() const { return ranges.size() / 2; }

	// Builds the hierarchy from a mesh surface (triangles only).
	static Ref<BBMeshData> build_from_mesh(const Ref<Mesh> &p_mesh, int p_surface = 0);

	// Selects clusters for a camera (local coordinates). `p_pixel_factor` =
	// viewport height / (2 * tan(fov / 2)). Returns the combined index buffer.
	PackedInt32Array select_indices(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px) const;

	// Budget mode: picks the finest level whose triangle count stays <= p_triangle_budget
	// (binary search over the pixel threshold). Returns the threshold used.
	float find_threshold_for_budget(const Vector3 &p_camera_local, float p_pixel_factor, int p_triangle_budget) const;
	int count_selected_triangles(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px) const;

	int get_full_index_count() const;
};
