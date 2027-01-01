/**************************************************************************/
/*  bb_mesh_data.cpp                                                      */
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

#include "bb_mesh_budget.h"

#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "servers/rendering/rendering_server.h"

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

// Splits triangles into meshlets and returns global indices per meshlet.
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
	ClassDB::bind_method(D_METHOD("select_stable_indices", "max_error"), &BBMeshData::select_stable_indices);
	ClassDB::bind_method(D_METHOD("get_bounding_radius"), &BBMeshData::get_bounding_radius);
	ClassDB::bind_method(D_METHOD("get_cluster_count"), &BBMeshData::get_cluster_count);
	ClassDB::bind_method(D_METHOD("get_cache_bytes"), &BBMeshData::get_cache_bytes);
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

const PackedFloat32Array &BBMeshData::get_cones() const {
	if (cones_valid) {
		return cones;
	}
	const int cluster_count = get_cluster_count();
	cones.resize(cluster_count * 4);
	float *out = cones.ptrw();
	PackedVector3Array verts;
	if (surface_arrays.size() > Mesh::ARRAY_VERTEX) {
		verts = surface_arrays[Mesh::ARRAY_VERTEX];
	}
	for (int c = 0; c < cluster_count; c++) {
		float *o = out + c * 4;
		o[0] = o[1] = o[2] = 0.0f;
		o[3] = 2.0f; // No cone.
		const int first = ranges[c * 2];
		const int count = ranges[c * 2 + 1];
		if (count < 3 || first < 0 || first + count > indices.size()) {
			continue;
		}
		// Axis: the sum of the unit normals of the triangles (clockwise winding = front).
		Vector3 axis;
		bool bad = false;
		LocalVector<Vector3> normals;
		for (int i = first; i + 2 < first + count; i += 3) {
			const int a = indices[i], b = indices[i + 1], d = indices[i + 2];
			if (a >= verts.size() || b >= verts.size() || d >= verts.size()) {
				bad = true;
				break;
			}
			Vector3 n = (verts[d] - verts[a]).cross(verts[b] - verts[a]);
			const float len = n.length();
			if (len < 1e-20f) {
				continue; // Degenerate triangle: no direction, draws nothing.
			}
			n /= len;
			normals.push_back(n);
			axis += n;
		}
		if (bad || normals.is_empty() || axis.length_squared() < 1e-12f) {
			continue;
		}
		axis.normalize();
		float min_dot = 1.0f;
		for (const Vector3 &n : normals) {
			min_dot = MIN(min_dot, n.dot(axis));
		}
		if (min_dot <= 0.05f) {
			continue; // Too wide to ever cull.
		}
		o[0] = axis.x;
		o[1] = axis.y;
		o[2] = axis.z;
		o[3] = Math::sqrt(MAX(1.0f - min_dot * min_dot, 0.0f)); // Cutoff, as in meshoptimizer's meshlet bounds.
	}
	cones_valid = true;
	return cones;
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
	Vector<int> current; // Indices into `all` for the current level.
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
		// 1. Partition clusters into spatially connected groups.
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

		// 2. Merge each group, simplify to half, and split into new clusters.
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
				// Cannot be simplified (border locked): members carry over unchanged.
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
			break; // No more progress; the remaining clusters form the top.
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
	data->update_bounding_radius();
	data->level_count = levels;
	return data;
}

namespace {
// Monotonic fast log2 (piecewise linear) and its exact inverse; only used for histogram binning.
constexpr float HIST_LOG_MIN = -10.0f; // 2^-10 px
constexpr float HIST_LOG_SPAN = 27.0f; // up to 2^17 px

inline float fast_log2(float x) {
	union {
		float f;
		uint32_t u;
	} v = { x };
	return (float)((int)(v.u >> 23) - 127) + (float)(v.u & 0x7FFFFF) * (1.0f / 8388608.0f);
}

inline float fast_exp2(float v) {
	float e = Math::floor(v);
	return Math::pow(2.0f, e) * (1.0f + (v - e));
}

// First bin index k with t_k >= value (t_k = threshold of bin k).
inline int hist_bin_ceil(float p_value) {
	if (p_value <= 0.0f) {
		return 0;
	}
	if (p_value >= FLT_MAX) {
		return BBMeshData::HIST_BINS;
	}
	float k = (fast_log2(p_value) - HIST_LOG_MIN) * (BBMeshData::HIST_BINS / HIST_LOG_SPAN);
	return CLAMP((int)Math::ceil(k), 0, BBMeshData::HIST_BINS);
}
} //namespace

BBMeshData::BBMeshData() {
	BBMeshBudget::track(this);
}

BBMeshData::~BBMeshData() {
	BBMeshBudget::untrack(this);
}

uint64_t BBMeshData::get_cache_bytes() const {
	if (!surface_cache_valid) {
		return 0;
	}
	return uint64_t(surface_cache.vertex_data.size()) + surface_cache.attribute_data.size() + surface_cache.skin_data.size() + surface_cache.index_data.size() + surface_cache.blend_shape_data.size();
}

uint64_t BBMeshData::clear_cache() {
	const uint64_t bytes = get_cache_bytes();
	surface_cache = RenderingServerTypes::SurfaceData();
	surface_cache_valid = false;
	return bytes;
}

const RenderingServerTypes::SurfaceData &BBMeshData::get_surface_cache() const {
	surface_cache_last_use_msec = OS::get_singleton()->get_ticks_msec();
	if (!surface_cache_valid) {
		Array arrays = surface_arrays.duplicate();
		PackedInt32Array dummy;
		dummy.resize(3);
		dummy.fill(0);
		arrays[Mesh::ARRAY_INDEX] = dummy;
		RS::get_singleton()->mesh_create_surface_data_from_arrays(&surface_cache, RSE::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), RSE::ARRAY_FLAG_USE_DYNAMIC_UPDATE);
		surface_cache_valid = true;
	}
	return surface_cache;
}

void BBMeshData::update_bounding_radius() {
	float r = 0.0f;
	const int n = bounds.size() / BOUNDS_STRIDE;
	const float *b = bounds.ptr();
	for (int i = 0; i < n; i++) {
		const float *s = b + i * BOUNDS_STRIDE;
		r = MAX(r, Vector3(s[0], s[1], s[2]).length() + s[3]);
	}
	bounding_radius = r;
}

// A cluster is selected iff its own projected error <= threshold < its parent's projected error.
// With d = distance to the bounding sphere center: err * f / (d - r) <= thr  <=>  d >= r + err * f / thr.
// Compared on squared distances, so no square root per cluster.
int BBMeshData::select_into(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px, uint8_t *r_out, bool p_index16) const {
	const int n = get_cluster_count();
	const float *b = bounds.ptr();
	const int32_t *rg = ranges.ptr();
	const int32_t *ix = indices.ptr();
	const float k = p_pixel_factor / MAX(p_threshold_px, 1e-6f);
	int out = 0;
	for (int i = 0; i < n; i++) {
		const float *s = b + i * BOUNDS_STRIDE;
		const float dx = s[0] - p_camera_local.x, dy = s[1] - p_camera_local.y, dz = s[2] - p_camera_local.z;
		const float d2 = dx * dx + dy * dy + dz * dz;
		if (s[4] > 0.0f) {
			const float need = s[3] + s[4] * k;
			if (d2 < need * need) {
				continue; // Too coarse for this distance.
			}
		}
		if (s[9] < FLT_MAX) {
			const float px = s[5] - p_camera_local.x, py = s[6] - p_camera_local.y, pz = s[7] - p_camera_local.z;
			const float pd2 = px * px + py * py + pz * pz;
			const float pneed = s[8] + s[9] * k;
			if (pd2 >= pneed * pneed) {
				continue; // The parent is already good enough.
			}
		}
		const int32_t *src = ix + rg[i * 2];
		const int cnt = rg[i * 2 + 1];
		if (p_index16) {
			uint16_t *w = reinterpret_cast<uint16_t *>(r_out) + out;
			for (int t = 0; t < cnt; t++) {
				w[t] = (uint16_t)src[t];
			}
		} else {
			memcpy(reinterpret_cast<uint32_t *>(r_out) + out, src, sizeof(int32_t) * cnt);
		}
		out += cnt;
	}
	return out;
}

int BBMeshData::select_stable_into(float p_max_error, uint8_t *r_out, bool p_index16) const {
	const int n = get_cluster_count();
	const float *b = bounds.ptr();
	const int32_t *rg = ranges.ptr();
	const int32_t *ix = indices.ptr();
	int out = 0;
	for (int i = 0; i < n; i++) {
		const float *s = b + i * BOUNDS_STRIDE;
		if (s[4] > p_max_error || s[9] <= p_max_error) {
			continue;
		}
		const int32_t *src = ix + rg[i * 2];
		const int cnt = rg[i * 2 + 1];
		if (p_index16) {
			uint16_t *w = reinterpret_cast<uint16_t *>(r_out) + out;
			for (int t = 0; t < cnt; t++) {
				w[t] = (uint16_t)src[t];
			}
		} else {
			memcpy(reinterpret_cast<uint32_t *>(r_out) + out, src, sizeof(int32_t) * cnt);
		}
		out += cnt;
	}
	return out;
}

PackedInt32Array BBMeshData::select_indices(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px) const {
	PackedInt32Array out;
	out.resize(indices.size());
	int n = select_into(p_camera_local, p_pixel_factor, p_threshold_px, reinterpret_cast<uint8_t *>(out.ptrw()), false);
	out.resize(n);
	return out;
}

PackedInt32Array BBMeshData::select_stable_indices(float p_max_error) const {
	PackedInt32Array out;
	out.resize(indices.size());
	int n = select_stable_into(p_max_error, reinterpret_cast<uint8_t *>(out.ptrw()), false);
	out.resize(n);
	return out;
}

int BBMeshData::count_selected_triangles(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px) const {
	const int n = get_cluster_count();
	const float *b = bounds.ptr();
	const int32_t *rg = ranges.ptr();
	const float k = p_pixel_factor / MAX(p_threshold_px, 1e-6f);
	int total = 0;
	for (int i = 0; i < n; i++) {
		const float *s = b + i * BOUNDS_STRIDE;
		const float dx = s[0] - p_camera_local.x, dy = s[1] - p_camera_local.y, dz = s[2] - p_camera_local.z;
		if (s[4] > 0.0f) {
			const float need = s[3] + s[4] * k;
			if (dx * dx + dy * dy + dz * dz < need * need) {
				continue;
			}
		}
		if (s[9] < FLT_MAX) {
			const float px = s[5] - p_camera_local.x, py = s[6] - p_camera_local.y, pz = s[7] - p_camera_local.z;
			const float pneed = s[8] + s[9] * k;
			if (px * px + py * py + pz * pz >= pneed * pneed) {
				continue;
			}
		}
		total += rg[i * 2 + 1] / 3;
	}
	return total;
}

void BBMeshData::add_to_histogram(const Vector3 &p_camera_local, float p_pixel_factor, int64_t *r_diff) const {
	const int n = get_cluster_count();
	const float *b = bounds.ptr();
	const int32_t *rg = ranges.ptr();
	auto projected = [&](const float *s) -> float {
		if (s[4] <= 0.0f) {
			return 0.0f;
		}
		if (s[4] >= FLT_MAX) {
			return FLT_MAX;
		}
		const float dx = s[0] - p_camera_local.x, dy = s[1] - p_camera_local.y, dz = s[2] - p_camera_local.z;
		const float d = MAX(Math::sqrt(dx * dx + dy * dy + dz * dz) - s[3], 0.0001f);
		return s[4] * p_pixel_factor / d;
	};
	for (int i = 0; i < n; i++) {
		const float *s = b + i * BOUNDS_STRIDE;
		const int lo = hist_bin_ceil(projected(s));
		const int hi = hist_bin_ceil(projected(s + 5));
		if (hi > lo) {
			const int64_t tris = rg[i * 2 + 1] / 3;
			r_diff[lo] += tris;
			r_diff[hi] -= tris;
		}
	}
}

float BBMeshData::threshold_from_histogram(const int64_t *p_diff, int64_t p_triangle_budget) {
	int64_t run = 0;
	for (int k = 0; k < HIST_BINS; k++) {
		run += p_diff[k];
		if (run <= p_triangle_budget) {
			return fast_exp2(HIST_LOG_MIN + k * (HIST_LOG_SPAN / HIST_BINS));
		}
	}
	return fast_exp2(HIST_LOG_MIN + HIST_LOG_SPAN);
}

float BBMeshData::find_threshold_for_budget(const Vector3 &p_camera_local, float p_pixel_factor, int p_triangle_budget) const {
	int64_t diff[HIST_BINS + 1] = {};
	add_to_histogram(p_camera_local, p_pixel_factor, diff);
	return threshold_from_histogram(diff, p_triangle_budget);
}

int BBMeshData::get_full_index_count() const {
	int total = 0;
	const int n = get_cluster_count();
	for (int i = 0; i < n; i++) {
		if (bounds[i * BOUNDS_STRIDE + 4] == 0.0f && bounds[i * BOUNDS_STRIDE + 3] >= 0.0f && ranges[i * 2 + 1] > 0 && bounds[i * BOUNDS_STRIDE + 4] == 0.0f) {
			// Level-0 clusters have error 0.
			total += ranges[i * 2 + 1];
		}
	}
	return total;
}
