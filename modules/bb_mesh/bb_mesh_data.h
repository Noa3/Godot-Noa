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
#include "servers/rendering/rendering_server_types.h"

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
	float bounding_radius = 0.0f;
	mutable RenderingServerTypes::SurfaceData surface_cache; // Converted vertex data, built once.
	mutable bool surface_cache_valid = false;
	mutable uint64_t surface_cache_last_use_msec = 0; // Godot-Noa: for the shared memory budget.
	mutable PackedFloat32Array cones; // Per cluster (axis xyz, cutoff), built on first use, see get_cones().
	mutable bool cones_valid = false;

protected:
	static void _bind_methods();

public:
	void set_surface_arrays(const Array &p_arrays) {
		surface_arrays = p_arrays;
		cones_valid = false;
		surface_cache_valid = false; // The converted copy no longer matches.
	}
	Array get_surface_arrays() const { return surface_arrays; }
	void set_indices(const PackedInt32Array &p_v) {
		indices = p_v;
		cones_valid = false;
	}
	PackedInt32Array get_indices() const { return indices; }
	void set_ranges(const PackedInt32Array &p_v) {
		ranges = p_v;
		cones_valid = false;
	}
	PackedInt32Array get_ranges() const { return ranges; }
	void set_bounds(const PackedFloat32Array &p_v) {
		bounds = p_v;
		update_bounding_radius();
	}
	PackedFloat32Array get_bounds() const { return bounds; }
	void set_level_count(int p_v) { level_count = p_v; }
	int get_level_count() const { return level_count; }

	// The ranges and the bounds are set separately (also from scripts), only clusters that have both can be used.
	int get_cluster_count() const { return MIN(ranges.size() / 2, bounds.size() / BOUNDS_STRIDE); }

	// Builds the hierarchy from a mesh surface (triangles only).
	static Ref<BBMeshData> build_from_mesh(const Ref<Mesh> &p_mesh, int p_surface = 0);

	// Selects clusters for a camera (local coordinates). `p_pixel_factor` =
	// viewport height / (2 * tan(fov / 2)). Returns the combined index buffer.
	PackedInt32Array select_indices(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px) const;

	// Fast path used by BBMeshInstance: writes the selected indices (16 or 32 bit) straight into
	// `r_out` (room for at least get_total_index_count() indices). Returns the index count.
	int select_into(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px, uint8_t *r_out, bool p_index16) const;
	// Camera independent cut through the hierarchy: clusters whose own error is <= p_max_error
	// (object space units) while their parent's is larger. Used for ray tracing, where the geometry
	// must stay stable so that acceleration structures are not rebuilt.
	int select_stable_into(float p_max_error, uint8_t *r_out, bool p_index16) const;
	PackedInt32Array select_stable_indices(float p_max_error) const;
	int get_total_index_count() const { return indices.size(); }

	// Budget mode: picks the finest level whose triangle count stays <= p_triangle_budget.
	// Uses a histogram over the threshold (one pass over the clusters, no repeated selection).
	float find_threshold_for_budget(const Vector3 &p_camera_local, float p_pixel_factor, int p_triangle_budget) const;
	int count_selected_triangles(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px) const;

	// Histogram support (also used for a budget shared by many instances).
	static constexpr int HIST_BINS = 512;
	void add_to_histogram(const Vector3 &p_camera_local, float p_pixel_factor, int64_t *r_diff) const; // r_diff has HIST_BINS + 1 entries.
	static float threshold_from_histogram(const int64_t *p_diff, int64_t p_triangle_budget);

	// Godot-Noa, normal cones for back face culling of whole clusters (4 floats per cluster: unit axis xyz and cutoff).
	// A cluster is back facing from a point p when dot(c - p, axis) >= cutoff * |c - p| + r for its bounding
	// sphere (c, r). Cutoff > 1 means the triangles of the cluster do not share a cone: never culled. Front faces
	// are clockwise (Godot's winding). Built from the vertices and indices on first use.
	const PackedFloat32Array &get_cones() const;

	// Vertex data already converted to the server's format (built on first use). Only the index data
	// has to be filled in per surface.
	const RenderingServerTypes::SurfaceData &get_surface_cache() const;
	// Godot-Noa, shared memory budget (main thread only): bytes held by the converted copy, when it was last asked for,
	// and dropping it (it is built again from surface_arrays on the next get_surface_cache()). Returns the bytes freed.
	uint64_t get_cache_bytes() const;
	uint64_t get_cache_last_use_msec() const { return surface_cache_last_use_msec; }
	uint64_t clear_cache();

	BBMeshData();
	~BBMeshData();

	// Radius of a sphere around the local origin that contains the whole mesh.
	float get_bounding_radius() const { return bounding_radius; }
	void update_bounding_radius();
	int get_full_index_count() const;
};
