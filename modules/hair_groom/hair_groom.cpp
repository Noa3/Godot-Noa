/**************************************************************************/
/*  hair_groom.cpp                                                        */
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

#include "hair_groom.h"

#include "hair_groom_formats.h"

#include "core/object/class_db.h"
#include "core/templates/hash_map.h"
#include "scene/resources/mesh.h"

void HairGroom::set_strand_offsets(const PackedInt32Array &p_offsets) {
	strand_offsets = p_offsets;
	aabb_valid = false;
	emit_changed();
}

void HairGroom::set_points(const PackedVector3Array &p_points) {
	points = p_points;
	aabb_valid = false;
	emit_changed();
}

void HairGroom::set_widths(const PackedFloat32Array &p_widths) {
	widths = p_widths;
	emit_changed();
}

bool HairGroom::is_valid() const {
	if (strand_offsets.is_empty()) {
		return points.is_empty() && widths.is_empty();
	}
	const int *o = strand_offsets.ptr();
	if (o[0] != 0 || o[strand_offsets.size() - 1] != points.size()) {
		return false;
	}
	for (int i = 1; i < strand_offsets.size(); i++) {
		if (o[i] < o[i - 1]) {
			return false;
		}
	}
	return widths.is_empty() || widths.size() == points.size();
}

int HairGroom::get_strand_count() const {
	return strand_offsets.is_empty() ? 0 : strand_offsets.size() - 1;
}

int HairGroom::get_strand_point_count(int p_strand) const {
	ERR_FAIL_INDEX_V(p_strand, get_strand_count(), 0);
	return strand_offsets[p_strand + 1] - strand_offsets[p_strand];
}

PackedVector3Array HairGroom::get_strand_points(int p_strand) const {
	ERR_FAIL_INDEX_V(p_strand, get_strand_count(), PackedVector3Array());
	ERR_FAIL_COND_V(!is_valid(), PackedVector3Array());
	return points.slice(strand_offsets[p_strand], strand_offsets[p_strand + 1]);
}

float HairGroom::get_strand_length(int p_strand) const {
	ERR_FAIL_INDEX_V(p_strand, get_strand_count(), 0.0f);
	ERR_FAIL_COND_V(!is_valid(), 0.0f);
	const Vector3 *p = points.ptr();
	float length = 0.0f;
	for (int i = strand_offsets[p_strand] + 1; i < strand_offsets[p_strand + 1]; i++) {
		length += p[i].distance_to(p[i - 1]);
	}
	return length;
}

float HairGroom::get_average_strand_length() const {
	const int count = get_strand_count();
	if (count == 0 || !is_valid()) {
		return 0.0f;
	}
	double total = 0.0;
	for (int s = 0; s < count; s++) {
		total += get_strand_length(s);
	}
	return total / count;
}

float HairGroom::get_average_width() const {
	if (widths.is_empty()) {
		return DEFAULT_WIDTH;
	}
	double total = 0.0;
	int used = 0;
	for (const float w : widths) {
		if (w > 0.0f) {
			total += w;
			used++;
		}
	}
	return used > 0 ? total / used : DEFAULT_WIDTH;
}

AABB HairGroom::get_aabb() const {
	if (!aabb_valid) {
		aabb = AABB();
		if (!points.is_empty()) {
			const Vector3 *p = points.ptr();
			aabb.position = p[0];
			for (int i = 1; i < points.size(); i++) {
				aabb.expand_to(p[i]);
			}
		}
		aabb_valid = true;
	}
	return aabb;
}

Ref<HairGroom> HairGroom::get_resampled(int p_points_per_strand) const {
	ERR_FAIL_COND_V_MSG(p_points_per_strand < 2, Ref<HairGroom>(), "A strand needs at least two points.");
	ERR_FAIL_COND_V_MSG(!is_valid(), Ref<HairGroom>(), "The groom is not valid.");
	const int strands = get_strand_count();
	const int n = p_points_per_strand;

	PackedInt32Array out_offsets;
	PackedVector3Array out_points;
	PackedFloat32Array out_widths;
	out_offsets.resize(strands + 1);
	out_points.resize((int64_t)strands * n);
	if (!widths.is_empty()) {
		out_widths.resize((int64_t)strands * n);
	}

	const Vector3 *src = points.ptr();
	const float *src_widths = widths.is_empty() ? nullptr : widths.ptr();
	Vector3 *dst = out_points.ptrw();
	float *dst_widths = out_widths.is_empty() ? nullptr : out_widths.ptrw();
	LocalVector<float> cumulative;

	for (int s = 0; s < strands; s++) {
		const int a = strand_offsets[s];
		const int count = strand_offsets[s + 1] - a;
		out_offsets.write[s] = s * n;
		if (count < 2) {
			for (int i = 0; i < n; i++) {
				dst[s * n + i] = count == 1 ? src[a] : Vector3();
				if (dst_widths) {
					dst_widths[s * n + i] = count == 1 ? src_widths[a] : 0.0f;
				}
			}
			continue;
		}
		cumulative.resize(count);
		cumulative[0] = 0.0f;
		for (int k = 1; k < count; k++) {
			cumulative[k] = cumulative[k - 1] + src[a + k].distance_to(src[a + k - 1]);
		}
		const float total = cumulative[count - 1];
		int seg = 0;
		for (int i = 0; i < n; i++) {
			const float t = total * i / (n - 1);
			while (seg < count - 2 && cumulative[seg + 1] < t) {
				seg++;
			}
			const float seg_length = cumulative[seg + 1] - cumulative[seg];
			const float u = seg_length > CMP_EPSILON ? CLAMP((t - cumulative[seg]) / seg_length, 0.0f, 1.0f) : 0.0f;
			const Vector3 p0 = src[a + seg];
			const Vector3 p1 = src[a + seg + 1];
			const Vector3 pre = seg > 0 ? src[a + seg - 1] : p0 * 2.0f - p1;
			const Vector3 post = seg + 2 < count ? src[a + seg + 2] : p1 * 2.0f - p0;
			dst[s * n + i] = p0.cubic_interpolate(p1, pre, post, u);
			if (dst_widths) {
				dst_widths[s * n + i] = Math::lerp(src_widths[a + seg], src_widths[a + seg + 1], u);
			}
		}
	}
	out_offsets.write[strands] = strands * n;

	Ref<HairGroom> result;
	result.instantiate();
	result->set_strand_offsets(out_offsets);
	result->set_points(out_points);
	result->set_widths(out_widths);
	return result;
}

Ref<HairGroom> HairGroom::get_thinned(int p_max_strands) const {
	ERR_FAIL_COND_V_MSG(p_max_strands < 1, Ref<HairGroom>(), "At least one strand must stay.");
	ERR_FAIL_COND_V_MSG(!is_valid(), Ref<HairGroom>(), "The groom is not valid.");
	const int strands = get_strand_count();
	Ref<HairGroom> result;
	result.instantiate();
	if (p_max_strands >= strands) {
		result->set_strand_offsets(strand_offsets);
		result->set_points(points);
		result->set_widths(widths);
		return result;
	}
	// Every k-th strand at an even stride, so that the strands stay spread over the whole groom and the choice is the same every time.
	PackedInt32Array out_offsets;
	PackedVector3Array out_points;
	PackedFloat32Array out_widths;
	out_offsets.push_back(0);
	for (int k = 0; k < p_max_strands; k++) {
		const int s = (int)((int64_t)k * strands / p_max_strands);
		const int a = strand_offsets[s];
		const int b = strand_offsets[s + 1];
		for (int i = a; i < b; i++) {
			out_points.push_back(points[i]);
			if (!widths.is_empty()) {
				out_widths.push_back(widths[i]);
			}
		}
		out_offsets.push_back(out_points.size());
	}
	result->set_strand_offsets(out_offsets);
	result->set_points(out_points);
	result->set_widths(out_widths);
	return result;
}

Ref<HairGroom> HairGroom::get_transformed(const Transform3D &p_transform) const {
	ERR_FAIL_COND_V_MSG(!is_valid(), Ref<HairGroom>(), "The groom is not valid.");
	PackedVector3Array out_points = points;
	Vector3 *p = out_points.ptrw();
	for (int i = 0; i < out_points.size(); i++) {
		p[i] = p_transform.xform(p[i]);
	}
	PackedFloat32Array out_widths = widths;
	const Vector3 s = p_transform.basis.get_scale();
	const float factor = (Math::abs(s.x) + Math::abs(s.y) + Math::abs(s.z)) / 3.0f;
	float *w = out_widths.is_empty() ? nullptr : out_widths.ptrw();
	for (int i = 0; i < out_widths.size(); i++) {
		w[i] *= factor;
	}
	Ref<HairGroom> result;
	result.instantiate();
	result->set_strand_offsets(strand_offsets);
	result->set_points(out_points);
	result->set_widths(out_widths);
	return result;
}

// A hash of the strand number that gives every strand its own number between 0 and 1 (the shader's strand_variation reads it).
static float strand_random(uint32_t p_strand) {
	uint32_t x = p_strand * 747796405u + 2891336453u;
	x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;
	x = (x >> 22u) ^ x;
	return (x >> 8) * (1.0f / 16777216.0f);
}

static _FORCE_INLINE_ uint64_t cell_key(const Vector3 &p_position, float p_inv_cell) {
	const int64_t limit = (1 << 20) - 1;
	const int64_t x = CLAMP((int64_t)Math::floor(p_position.x * p_inv_cell), -limit, limit) + (1 << 20);
	const int64_t y = CLAMP((int64_t)Math::floor(p_position.y * p_inv_cell), -limit, limit) + (1 << 20);
	const int64_t z = CLAMP((int64_t)Math::floor(p_position.z * p_inv_cell), -limit, limit) + (1 << 20);
	return (uint64_t)x | ((uint64_t)y << 21) | ((uint64_t)z << 42);
}

// How much hair lies over each point as seen from outside. The hair is put into a grid of small cells (every cell holds the strand
// length in it) and from each point a short ray is followed away from the head center. The sum along the ray is the optical depth,
// and 0.1^(depth / depth of the 95th percentile) is the light that is left: 1 at the surface, 0.1 at the deepest points. Real strand
// shadows are far finer than any shadow map, so the shader uses this number (COLOR.a) for the darkening inside the hair.
static void compute_occlusion(const Vector3 *p_points, const int *p_offsets, int p_strands, int p_point_count, const Vector3 &p_center, float p_cell, Vector<float> &r_alpha) {
	const float inv_cell = 1.0f / p_cell;
	HashMap<uint64_t, float> density;
	for (int s = 0; s < p_strands; s++) {
		for (int i = p_offsets[s] + 1; i < p_offsets[s + 1]; i++) {
			const Vector3 a = p_points[i - 1];
			const Vector3 b = p_points[i];
			const float length = a.distance_to(b);
			const int steps = MAX(1, (int)Math::ceil(length / (p_cell * 0.5f)));
			const float share = length / steps;
			for (int k = 0; k < steps; k++) {
				density[cell_key(a.lerp(b, (k + 0.5f) / steps), inv_cell)] += share;
			}
		}
	}

	Vector<float> depth;
	depth.resize(p_point_count);
	float *d = depth.ptrw();
	constexpr int RAY_STEPS = 8;
	for (int i = 0; i < p_point_count; i++) {
		Vector3 dir = p_points[i] - p_center;
		dir = dir.length_squared() > CMP_EPSILON ? dir.normalized() : Vector3(0, 1, 0);
		float sum = 0.0f;
		for (int k = 1; k <= RAY_STEPS; k++) {
			const float *cell = density.getptr(cell_key(p_points[i] + dir * (p_cell * k), inv_cell));
			if (cell) {
				sum += *cell;
			}
		}
		d[i] = sum;
	}

	Vector<float> sorted = depth;
	sorted.sort();
	const float reference = sorted[(int)(0.95f * (p_point_count - 1))];
	r_alpha.resize(p_point_count);
	float *alpha = r_alpha.ptrw();
	for (int i = 0; i < p_point_count; i++) {
		alpha[i] = reference > CMP_EPSILON ? Math::pow(0.1f, MIN(d[i] / reference, 2.0f)) : 1.0f;
	}
}

Ref<ArrayMesh> HairGroom::build_ribbon_mesh_with(const MeshOptions &p_options) const {
	ERR_FAIL_COND_V_MSG(!is_valid(), Ref<ArrayMesh>(), "The groom is not valid.");
	const int strands = get_strand_count();
	const int *offsets = strand_offsets.ptr();
	const Vector3 *src = points.ptr();

	int64_t vertex_total = 0;
	int64_t segment_total = 0;
	Vector3 root_sum;
	int used_strands = 0;
	for (int s = 0; s < strands; s++) {
		const int n = offsets[s + 1] - offsets[s];
		if (n >= 2) {
			vertex_total += 2 * (int64_t)n;
			segment_total += n - 1;
			root_sum += src[offsets[s]];
			used_strands++;
		}
	}
	ERR_FAIL_COND_V_MSG(used_strands == 0, Ref<ArrayMesh>(), "The groom has no strand with two points.");
	ERR_FAIL_COND_V_MSG(vertex_total > 0x7FFFFFFF || segment_total * 6 > 0x7FFFFFFF, Ref<ArrayMesh>(), "The groom is too big for one mesh. Thin it out first (get_thinned).");

	const Vector3 center = p_options.has_center ? p_options.center : root_sum / used_strands;

	Vector<float> occlusion;
	if (p_options.occlusion && p_options.occlusion_cell_size > CMP_EPSILON) {
		compute_occlusion(src, offsets, strands, points.size(), center, p_options.occlusion_cell_size, occlusion);
	}

	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedFloat32Array tangents;
	PackedColorArray colors;
	PackedVector2Array uvs;
	PackedVector2Array uvs2;
	PackedInt32Array indices;
	vertices.resize(vertex_total);
	normals.resize(vertex_total);
	tangents.resize(vertex_total * 4);
	colors.resize(vertex_total);
	uvs.resize(vertex_total);
	uvs2.resize(vertex_total);
	indices.resize(segment_total * 6);
	Vector3 *vertex_w = vertices.ptrw();
	Vector3 *normal_w = normals.ptrw();
	float *tangent_w = tangents.ptrw();
	Color *color_w = colors.ptrw();
	Vector2 *uv_w = uvs.ptrw();
	Vector2 *uv2_w = uvs2.ptrw();
	int *index_w = indices.ptrw();

	const bool file_widths = p_options.width <= 0.0f && !widths.is_empty();
	LocalVector<float> arc;
	int vertex_at = 0;
	int index_at = 0;
	int used = 0;
	AABB bounds;
	bool bounds_started = false;

	for (int s = 0; s < strands; s++) {
		const int a = offsets[s];
		const int n = offsets[s + 1] - a;
		if (n < 2) {
			continue;
		}
		arc.resize(n);
		arc[0] = 0.0f;
		for (int k = 1; k < n; k++) {
			arc[k] = arc[k - 1] + src[a + k].distance_to(src[a + k - 1]);
		}
		const float total = arc[n - 1];
		const float random = strand_random(used);
		Vector3 previous_tangent(0, 1, 0);
		Vector3 previous_normal;

		for (int k = 0; k < n; k++) {
			const Vector3 p = src[a + k];
			Vector3 tangent = src[a + MIN(k + 1, n - 1)] - src[a + MAX(k - 1, 0)];
			tangent = tangent.length_squared() > CMP_EPSILON2 ? tangent.normalized() : previous_tangent;
			previous_tangent = tangent;

			// The ribbon faces away from the head: at the root its normal is the direction from the center, made square to the strand.
			// From there the normal is carried along the strand (it only turns as much as the strand turns), so that it stays smooth
			// also where a strand runs straight away from the center and "away from the head" says nothing.
			Vector3 normal = k == 0 ? p - center : previous_normal;
			normal -= tangent * normal.dot(tangent);
			if (normal.length_squared() < CMP_EPSILON2) {
				normal = tangent.cross(Vector3(0, 1, 0));
				if (normal.length_squared() < CMP_EPSILON2) {
					normal = tangent.cross(Vector3(1, 0, 0));
				}
			}
			normal = normal.normalized();
			previous_normal = normal;
			const Vector3 side = tangent.cross(normal).normalized();

			const float v = total > CMP_EPSILON ? arc[k] / total : 0.0f;
			float width;
			if (file_widths) {
				const float w = widths[a + k];
				width = (w > 0.0f ? w : DEFAULT_WIDTH) * p_options.width_scale;
			} else {
				const float base = p_options.width > 0.0f ? p_options.width : DEFAULT_WIDTH;
				width = base * p_options.width_scale * Math::lerp(1.0f, p_options.tip_width_scale, v);
			}
			const Vector3 offset = side * (0.5f * width);
			const float alpha = occlusion.is_empty() ? 1.0f : occlusion[a + k];

			for (int j = 0; j < 2; j++) {
				const float sign = j == 0 ? 1.0f : -1.0f;
				const int vi = vertex_at + 2 * k + j;
				const Vector3 position = p + offset * sign;
				vertex_w[vi] = position;
				normal_w[vi] = normal;
				tangent_w[vi * 4 + 0] = tangent.x;
				tangent_w[vi * 4 + 1] = tangent.y;
				tangent_w[vi * 4 + 2] = tangent.z;
				tangent_w[vi * 4 + 3] = 1.0f;
				color_w[vi] = Color(1, 1, 1, alpha);
				uv_w[vi] = Vector2(random, v);
				uv2_w[vi] = Vector2(sign, 0.0f);
				if (bounds_started) {
					bounds.expand_to(position);
				} else {
					bounds = AABB(position, Vector3());
					bounds_started = true;
				}
			}
			if (k + 1 < n) {
				const int v0 = vertex_at + 2 * k;
				index_w[index_at++] = v0;
				index_w[index_at++] = v0 + 1;
				index_w[index_at++] = v0 + 2;
				index_w[index_at++] = v0 + 1;
				index_w[index_at++] = v0 + 3;
				index_w[index_at++] = v0 + 2;
			}
		}
		vertex_at += 2 * n;
		used++;
	}

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_NORMAL] = normals;
	arrays[Mesh::ARRAY_TANGENT] = tangents;
	arrays[Mesh::ARRAY_COLOR] = colors;
	arrays[Mesh::ARRAY_TEX_UV] = uvs;
	arrays[Mesh::ARRAY_TEX_UV2] = uvs2;
	arrays[Mesh::ARRAY_INDEX] = indices;

	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	mesh->set_custom_aabb(bounds);
	return mesh;
}

Ref<ArrayMesh> HairGroom::build_ribbon_mesh(const Dictionary &p_options) const {
	MeshOptions options;
	options.width = p_options.get("width", options.width);
	options.width_scale = p_options.get("width_scale", options.width_scale);
	options.tip_width_scale = p_options.get("tip_width_scale", options.tip_width_scale);
	options.occlusion = p_options.get("occlusion", options.occlusion);
	options.occlusion_cell_size = p_options.get("occlusion_cell_size", options.occlusion_cell_size);
	if (p_options.has("center")) {
		options.has_center = true;
		options.center = p_options["center"];
	}
	return build_ribbon_mesh_with(options);
}

PackedStringArray HairGroom::get_supported_extensions() {
	PackedStringArray extensions;
	extensions.push_back("abc");
	extensions.push_back("usda");
	extensions.push_back("usd");
	return extensions;
}

Ref<HairGroom> HairGroom::load_from_file_with(const String &p_path, const LoadOptions &p_options, Error *r_error) {
	const String extension = p_path.get_extension().to_lower();
	HairGroomFormats::Scene scene;
	Error err = ERR_FILE_UNRECOGNIZED;
	if (extension == "abc") {
		err = HairGroomFormats::load_alembic(p_path, scene);
	} else if (extension == "usda" || extension == "usd") {
		err = HairGroomFormats::load_usda(p_path, scene);
	} else if (extension == "usdc" || extension == "usdz") {
		ERR_PRINT(vformat("Cannot read '%s': only USD in its text form (.usda) is supported. Convert it first, for example with: usdcat in.usdc -o out.usda", p_path));
	} else {
		ERR_PRINT(vformat("Cannot read '%s': hair grooms come as Alembic (.abc) or USD text (.usda).", p_path));
	}
	Ref<HairGroom> groom;
	if (err == OK) {
		err = HairGroomFormats::assemble(scene, p_options, groom);
		if (err != OK) {
			ERR_PRINT(vformat("Cannot read '%s': it holds no hair curves.", p_path));
		}
	}
	if (r_error) {
		*r_error = err;
	}
	return err == OK ? groom : Ref<HairGroom>();
}

Ref<HairGroom> HairGroom::load_from_file(const String &p_path, const Dictionary &p_options) {
	LoadOptions options;
	options.scale = p_options.get("scale", options.scale);
	options.apply_units = p_options.get("apply_units", options.apply_units);
	if (p_options.has("up_axis")) {
		const Variant axis = p_options["up_axis"];
		if (axis.get_type() == Variant::STRING || axis.get_type() == Variant::STRING_NAME) {
			const String text = String(axis).to_lower();
			options.up_axis = text == "z" ? UP_AXIS_Z : (text == "y" ? UP_AXIS_Y : UP_AXIS_AUTO);
		} else {
			options.up_axis = (UpAxis)CLAMP((int)axis, 0, 2);
		}
	}
	return load_from_file_with(p_path, options);
}

void HairGroom::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_strand_offsets", "offsets"), &HairGroom::set_strand_offsets);
	ClassDB::bind_method(D_METHOD("get_strand_offsets"), &HairGroom::get_strand_offsets);
	ClassDB::bind_method(D_METHOD("set_points", "points"), &HairGroom::set_points);
	ClassDB::bind_method(D_METHOD("get_points"), &HairGroom::get_points);
	ClassDB::bind_method(D_METHOD("set_widths", "widths"), &HairGroom::set_widths);
	ClassDB::bind_method(D_METHOD("get_widths"), &HairGroom::get_widths);

	ClassDB::bind_method(D_METHOD("is_valid"), &HairGroom::is_valid);
	ClassDB::bind_method(D_METHOD("get_strand_count"), &HairGroom::get_strand_count);
	ClassDB::bind_method(D_METHOD("get_point_count"), &HairGroom::get_point_count);
	ClassDB::bind_method(D_METHOD("get_strand_point_count", "strand"), &HairGroom::get_strand_point_count);
	ClassDB::bind_method(D_METHOD("get_strand_points", "strand"), &HairGroom::get_strand_points);
	ClassDB::bind_method(D_METHOD("get_strand_length", "strand"), &HairGroom::get_strand_length);
	ClassDB::bind_method(D_METHOD("get_average_strand_length"), &HairGroom::get_average_strand_length);
	ClassDB::bind_method(D_METHOD("get_average_width"), &HairGroom::get_average_width);
	ClassDB::bind_method(D_METHOD("get_aabb"), &HairGroom::get_aabb);

	ClassDB::bind_method(D_METHOD("get_resampled", "points_per_strand"), &HairGroom::get_resampled);
	ClassDB::bind_method(D_METHOD("get_thinned", "max_strands"), &HairGroom::get_thinned);
	ClassDB::bind_method(D_METHOD("get_transformed", "transform"), &HairGroom::get_transformed);
	ClassDB::bind_method(D_METHOD("build_ribbon_mesh", "options"), &HairGroom::build_ribbon_mesh, DEFVAL(Dictionary()));

	ClassDB::bind_static_method("HairGroom", D_METHOD("load_from_file", "path", "options"), &HairGroom::load_from_file, DEFVAL(Dictionary()));
	ClassDB::bind_static_method("HairGroom", D_METHOD("get_supported_extensions"), &HairGroom::get_supported_extensions);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "strand_offsets", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_strand_offsets", "get_strand_offsets");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR3_ARRAY, "points", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_points", "get_points");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT32_ARRAY, "widths", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_widths", "get_widths");

	BIND_ENUM_CONSTANT(UP_AXIS_AUTO);
	BIND_ENUM_CONSTANT(UP_AXIS_Y);
	BIND_ENUM_CONSTANT(UP_AXIS_Z);
}
