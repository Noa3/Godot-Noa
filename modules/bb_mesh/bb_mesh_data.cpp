/**************************************************************************/
/*  bb_mesh_data.cpp                                                 */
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


#include "bb_mesh_data.h"

#include "core/math/math_funcs.h"
#include "core/object/class_db.h"

#include <thirdparty/meshoptimizer/meshoptimizer.h>

#include <float.h>

namespace {
constexpr size_t MESHLET_MAX_VERTICES = 64;
constexpr size_t MESHLET_MAX_TRIANGLES = 124;
constexpr size_t GROUP_SIZE = 4;

struct Cluster {
	Vector<unsigned int> idx;
	float self[5] = { 0, 0, 0, 0, 0 };
	float parent[5] = { 0, 0, 0, 0, FLT_MAX };
};

// Teilt Dreiecke in Meshlets, liefert globale Indizes je Meshlet.
void split_into_clusters(const unsigned int *p_indices, size_t p_count, const float *p_pos, size_t p_vcount, Vector<Cluster> &r_out, const float p_self[5]) {
	size_t max_m = meshopt_buildMeshletsBound(p_count, MESHLET_MAX_VERTICES, MESHLET_MAX_TRIANGLES);
	Vector<meshopt_Meshlet> meshlets;
	meshlets.resize(max_m);
	Vector<unsigned int> mv;
	mv.resize(max_m * MESHLET_MAX_VERTICES);
	Vector<unsigned char> mt;
	mt.resize(max_m * MESHLET_MAX_TRIANGLES * 3);
	size_t n = meshopt_buildMeshlets(meshlets.ptrw(), mv.ptrw(), mt.ptrw(), p_indices, p_count, p_pos, p_vcount, sizeof(float) * 3, MESHLET_MAX_VERTICES, MESHLET_MAX_TRIANGLES, 0.0f);
	for (size_t i = 0; i < n; i++) {
		const meshopt_Meshlet &m = meshlets[i];
		Cluster c;
		c.idx.resize(m.triangle_count * 3);
		for (unsigned int t = 0; t < m.triangle_count * 3; t++) {
			c.idx.write[t] = mv[m.vertex_offset + mt[m.triangle_offset + t]];
		}
		for (int k = 0; k < 5; k++) {
			c.self[k] = p_self[k];
		}
		r_out.push_back(c);
	}
}
} //namespace

void BBMeshData::_bind_methods() {
	ClassDB::bind_static_method("BBMeshData", D_METHOD("build_from_mesh", "mesh", "surface"), &BBMeshData::build_from_mesh, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("select_indices", "camera_local", "pixel_factor", "threshold_px"), &BBMeshData::select_indices);
	ClassDB::bind_method(D_METHOD("find_threshold_for_budget", "camera_local", "pixel_factor", "triangle_budget"), &BBMeshData::find_threshold_for_budget);
	ClassDB::bind_method(D_METHOD("count_selected_triangles", "camera_local", "pixel_factor", "threshold_px"), &BBMeshData::count_selected_triangles);
	ClassDB::bind_method(D_METHOD("get_cluster_count"), &BBMeshData::get_cluster_count);
	ClassDB::bind_method(D_METHOD("get_full_index_count"), &BBMeshData::get_full_index_count);

	ClassDB::bind_method(D_METHOD("set_surface_arrays", "arrays"), &BBMeshData::set_surface_arrays);
	ClassDB::bind_method(D_METHOD("get_surface_arrays"), &BBMeshData::get_surface_arrays);
	ClassDB::bind_method(D_METHOD("set_indices", "indices"), &BBMeshData::set_indices);
	ClassDB::bind_method(D_METHOD("get_indices"), &BBMeshData::get_indices);
	ClassDB::bind_method(D_METHOD("set_ranges", "ranges"), &BBMeshData::set_ranges);
	ClassDB::bind_method(D_METHOD("get_ranges"), &BBMeshData::get_ranges);
	ClassDB::bind_method(D_METHOD("set_bounds", "bounds"), &BBMeshData::set_bounds);
	ClassDB::bind_method(D_METHOD("get_bounds"), &BBMeshData::get_bounds);
	ClassDB::bind_method(D_METHOD("set_level_count", "level_count"), &BBMeshData::set_level_count);
	ClassDB::bind_method(D_METHOD("get_level_count"), &BBMeshData::get_level_count);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "surface_arrays", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_surface_arrays", "get_surface_arrays");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "indices", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_indices", "get_indices");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "ranges", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_ranges", "get_ranges");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT32_ARRAY, "bounds", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_bounds", "get_bounds");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "level_count", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_level_count", "get_level_count");
}

Ref<BBMeshData> BBMeshData::build_from_mesh(const Ref<Mesh> &p_mesh, int p_surface) {
	ERR_FAIL_COND_V(p_mesh.is_null(), Ref<BBMeshData>());
	ERR_FAIL_INDEX_V(p_surface, p_mesh->get_surface_count(), Ref<BBMeshData>());
	ERR_FAIL_COND_V_MSG(p_mesh->surface_get_primitive_type(p_surface) != Mesh::PRIMITIVE_TRIANGLES, Ref<BBMeshData>(), "BBMeshData: only triangle surfaces are supported.");

	Array arrays = p_mesh->surface_get_arrays(p_surface);
	PackedVector3Array verts = arrays[Mesh::ARRAY_VERTEX];
	ERR_FAIL_COND_V(verts.is_empty(), Ref<BBMeshData>());
	PackedInt32Array src_idx = arrays[Mesh::ARRAY_INDEX];
	if (src_idx.is_empty()) {
		src_idx.resize(verts.size());
		for (int i = 0; i < verts.size(); i++) {
			src_idx.write[i] = i;
		}
	}
	ERR_FAIL_COND_V(src_idx.size() % 3 != 0, Ref<BBMeshData>());

	const size_t vcount = verts.size();
	const float *pos = reinterpret_cast<const float *>(verts.ptr());
	const float mesh_scale = meshopt_simplifyScale(pos, vcount, sizeof(float) * 3);

	Vector<Cluster> all;
	Vector<int> current; // Indizes in `all` des aktuellen Levels.
	{
		float zero[5] = { 0, 0, 0, 0, 0 };
		Vector<unsigned int> idx;
		idx.resize(src_idx.size());
		for (int i = 0; i < src_idx.size(); i++) {
			idx.write[i] = (unsigned int)src_idx[i];
		}
		split_into_clusters(idx.ptr(), idx.size(), pos, vcount, all, zero);
		for (int i = 0; i < all.size(); i++) {
			meshopt_Bounds b = meshopt_computeClusterBounds(all[i].idx.ptr(), all[i].idx.size(), pos, vcount, sizeof(float) * 3);
			all.write[i].self[0] = b.center[0];
			all.write[i].self[1] = b.center[1];
			all.write[i].self[2] = b.center[2];
			all.write[i].self[3] = b.radius;
			current.push_back(i);
		}
	}

	int levels = 1;
	while (current.size() > 1) {
		// 1. Cluster in raeumlich zusammenhaengende Gruppen einteilen.
		Vector<unsigned int> cat;
		Vector<unsigned int> counts;
		for (int ci : current) {
			cat.append_array(all[ci].idx);
			counts.push_back(all[ci].idx.size());
		}
		Vector<unsigned int> part;
		part.resize(cat.size());
		size_t group_count = meshopt_partitionClusters(part.ptrw(), cat.ptr(), cat.size(), counts.ptr(), counts.size(), pos, vcount, sizeof(float) * 3, GROUP_SIZE);

		Vector<Vector<int>> groups;
		groups.resize(group_count);
		for (int i = 0; i < current.size(); i++) {
			groups.write[part[i]].push_back(current[i]);
		}

		// 2. Jede Gruppe zusammenfuehren, auf die Haelfte vereinfachen, neu in Cluster teilen.
		Vector<int> next;
		for (int g = 0; g < groups.size(); g++) {
			const Vector<int> &members = groups[g];
			if (members.is_empty()) {
				continue;
			}
			Vector<unsigned int> merged;
			float max_err = 0.0f;
			Vector<float> sph_c;
			Vector<float> sph_r;
			for (int m : members) {
				merged.append_array(all[m].idx);
				max_err = MAX(max_err, all[m].self[4]);
				sph_c.push_back(all[m].self[0]);
				sph_c.push_back(all[m].self[1]);
				sph_c.push_back(all[m].self[2]);
				sph_r.push_back(all[m].self[3]);
			}
			size_t target = (merged.size() / 2 / 3) * 3;
			Vector<unsigned int> simp;
			simp.resize(merged.size());
			float rel_err = 0.0f;
			size_t simp_count = meshopt_simplify(simp.ptrw(), merged.ptr(), merged.size(), pos, vcount, sizeof(float) * 3, target, FLT_MAX, meshopt_SimplifyLockBorder, &rel_err);
			simp.resize(simp_count);

			if (simp_count >= (size_t)(merged.size() * 0.95f)) {
				// Nicht vereinfachbar (Rand gesperrt): Mitglieder bleiben im naechsten Level unveraendert.
				for (int m : members) {
					next.push_back(m);
				}
				continue;
			}

			meshopt_Bounds sb = meshopt_computeSphereBounds(sph_c.ptr(), members.size(), sizeof(float) * 3, sph_r.ptr(), sizeof(float));
			float grp[5] = { sb.center[0], sb.center[1], sb.center[2], sb.radius, max_err + rel_err * mesh_scale };
			for (int m : members) {
				for (int k = 0; k < 5; k++) {
					all.write[m].parent[k] = grp[k];
				}
			}
			int first = all.size();
			Vector<Cluster> made;
			split_into_clusters(simp.ptr(), simp.size(), pos, vcount, made, grp);
			for (int i = 0; i < made.size(); i++) {
				all.push_back(made[i]);
				next.push_back(first + i);
			}
		}
		if (next.size() >= current.size()) {
			break; // Kein Fortschritt mehr; uebrige Cluster sind die Spitze.
		}
		current = next;
		levels++;
	}

	Ref<BBMeshData> data;
	data.instantiate();
	PackedInt32Array out_idx;
	PackedInt32Array out_ranges;
	PackedFloat32Array out_bounds;
	for (int i = 0; i < all.size(); i++) {
		out_ranges.push_back(out_idx.size());
		out_ranges.push_back(all[i].idx.size());
		for (int t = 0; t < all[i].idx.size(); t++) {
			out_idx.push_back((int32_t)all[i].idx[t]);
		}
		for (int k = 0; k < 5; k++) {
			out_bounds.push_back(all[i].self[k]);
		}
		for (int k = 0; k < 5; k++) {
			out_bounds.push_back(all[i].parent[k]);
		}
	}
	arrays[Mesh::ARRAY_INDEX] = Variant();
	data->surface_arrays = arrays;
	data->indices = out_idx;
	data->ranges = out_ranges;
	data->bounds = out_bounds;
	data->level_count = levels;
	return data;
}

PackedInt32Array BBMeshData::select_indices(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px) const {
	PackedInt32Array out;
	const int n = get_cluster_count();
	const float *b = bounds.ptr();
	const int32_t *rg = ranges.ptr();
	const int32_t *ix = indices.ptr();
	auto projected = [&](const float *s) -> float {
		if (s[4] >= FLT_MAX) {
			return FLT_MAX;
		}
		float d = Vector3(s[0], s[1], s[2]).distance_to(p_camera_local) - s[3];
		d = MAX(d, 0.0001f);
		return s[4] * p_pixel_factor / d;
	};
	for (int i = 0; i < n; i++) {
		const float *self = b + i * BOUNDS_STRIDE;
		const float *par = self + 5;
		if (projected(self) <= p_threshold_px && projected(par) > p_threshold_px) {
			int off = out.size();
			out.resize(off + rg[i * 2 + 1]);
			int32_t *w = out.ptrw() + off;
			for (int t = 0; t < rg[i * 2 + 1]; t++) {
				w[t] = ix[rg[i * 2] + t];
			}
		}
	}
	return out;
}

int BBMeshData::count_selected_triangles(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px) const {
	int total = 0;
	const int n = get_cluster_count();
	const float *b = bounds.ptr();
	const int32_t *rg = ranges.ptr();
	auto projected = [&](const float *s) -> float {
		if (s[4] >= FLT_MAX) {
			return FLT_MAX;
		}
		float d = MAX(Vector3(s[0], s[1], s[2]).distance_to(p_camera_local) - s[3], 0.0001f);
		return s[4] * p_pixel_factor / d;
	};
	for (int i = 0; i < n; i++) {
		const float *self = b + i * BOUNDS_STRIDE;
		if (projected(self) <= p_threshold_px && projected(self + 5) > p_threshold_px) {
			total += rg[i * 2 + 1] / 3;
		}
	}
	return total;
}

float BBMeshData::find_threshold_for_budget(const Vector3 &p_camera_local, float p_pixel_factor, int p_triangle_budget) const {
	// Dreieckszahl sinkt mit steigender Schwelle; kleinste Schwelle suchen, die ins Budget passt.
	float lo = 0.001f, hi = 100000.0f;
	if (count_selected_triangles(p_camera_local, p_pixel_factor, lo) <= p_triangle_budget) {
		return lo;
	}
	for (int i = 0; i < 40; i++) {
		float mid = Math::sqrt(lo * hi);
		if (count_selected_triangles(p_camera_local, p_pixel_factor, mid) <= p_triangle_budget) {
			hi = mid;
		} else {
			lo = mid;
		}
	}
	return hi;
}

int BBMeshData::get_full_index_count() const {
	int total = 0;
	const int n = get_cluster_count();
	for (int i = 0; i < n; i++) {
		if (bounds[i * BOUNDS_STRIDE + 4] == 0.0f && bounds[i * BOUNDS_STRIDE + 3] >= 0.0f && ranges[i * 2 + 1] > 0 && bounds[i * BOUNDS_STRIDE + 4] == 0.0f) {
			// Level-0-Cluster haben Fehler 0.
			total += ranges[i * 2 + 1];
		}
	}
	return total;
}
