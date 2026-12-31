/**************************************************************************/
/*  hair_groom_cards.cpp                                                  */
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

#include "core/io/image.h"
#include "core/templates/hash_map.h"
#include "scene/resources/mesh.h"

// Hair cards: one flat strip for every group of strands, for hair that is far from the camera. The strip follows the mean of its
// strands and carries a texture of many fine strands (make_card_image), so far away it looks like the hair but costs a few
// triangles. Strands are grouped by the cell of a grid that their root is in.

// How much wider than its grid cell a full card is.
static constexpr float OVERLAP = 2.0f;

static float card_hash(uint32_t p_value) {
	uint32_t x = p_value * 747796405u + 2891336453u;
	x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;
	x = (x >> 22u) ^ x;
	return (x >> 8) * (1.0f / 16777216.0f);
}

static uint64_t card_cell(const Vector3 &p_position, float p_inv_cell) {
	const int64_t limit = (1 << 20) - 1;
	const int64_t x = CLAMP((int64_t)Math::floor(p_position.x * p_inv_cell), -limit, limit) + (1 << 20);
	const int64_t y = CLAMP((int64_t)Math::floor(p_position.y * p_inv_cell), -limit, limit) + (1 << 20);
	const int64_t z = CLAMP((int64_t)Math::floor(p_position.z * p_inv_cell), -limit, limit) + (1 << 20);
	return (uint64_t)x | ((uint64_t)y << 21) | ((uint64_t)z << 42);
}

// The grid starts at the lowest corner of the roots, so that moving the groom does not change its cards.
static Vector3 lowest_root(const PackedVector3Array &p_points, const PackedInt32Array &p_offsets) {
	Vector3 lowest;
	bool started = false;
	for (int s = 0; s + 1 < p_offsets.size(); s++) {
		if (p_offsets[s + 1] - p_offsets[s] >= 2) {
			lowest = started ? lowest.min(p_points[p_offsets[s]]) : p_points[p_offsets[s]];
			started = true;
		}
	}
	return lowest;
}

int HairGroom::get_card_count(float p_card_width) const {
	ERR_FAIL_COND_V_MSG(!is_valid(), 0, "The groom is not valid.");
	ERR_FAIL_COND_V_MSG(p_card_width <= CMP_EPSILON, 0, "The card width must be positive.");
	const float inv_cell = 1.0f / p_card_width;
	const Vector3 origin = lowest_root(points, strand_offsets);
	HashMap<uint64_t, int> cells;
	for (int s = 0; s < get_strand_count(); s++) {
		if (strand_offsets[s + 1] - strand_offsets[s] >= 2) {
			cells.insert(card_cell(points[strand_offsets[s]] - origin, inv_cell), 0);
		}
	}
	return cells.size();
}

Ref<ArrayMesh> HairGroom::build_card_mesh_with(const CardOptions &p_options, const PackedFloat32Array *p_occlusion) const {
	ERR_FAIL_COND_V_MSG(!is_valid(), Ref<ArrayMesh>(), "The groom is not valid.");
	ERR_FAIL_COND_V_MSG(p_options.card_width <= CMP_EPSILON, Ref<ArrayMesh>(), "The card width must be positive.");
	ERR_FAIL_COND_V_MSG(p_options.points_per_card < 2, Ref<ArrayMesh>(), "A card needs at least two points per side.");
	ERR_FAIL_COND_V_MSG(p_occlusion && p_occlusion->size() != points.size(), Ref<ArrayMesh>(), "occlusion_values needs one value per point of the groom.");
	const int strands = get_strand_count();
	const int n = p_options.points_per_card;
	const int *offsets = strand_offsets.ptr();

	// Group the strands by the grid cell of their root, in the order the cells are first met (the same every time).
	struct Card {
		LocalVector<int> members;
	};
	LocalVector<Card> cards;
	HashMap<uint64_t, int> cell_to_card;
	const float inv_cell = 1.0f / p_options.card_width;
	const Vector3 origin = lowest_root(points, strand_offsets);
	for (int s = 0; s < strands; s++) {
		if (offsets[s + 1] - offsets[s] < 2) {
			continue;
		}
		const uint64_t key = card_cell(points[offsets[s]] - origin, inv_cell);
		HashMap<uint64_t, int>::Iterator it = cell_to_card.find(key);
		if (!it) {
			it = cell_to_card.insert(key, cards.size());
			cards.push_back(Card());
		}
		cards[it->value].members.push_back(s);
	}
	ERR_FAIL_COND_V_MSG(cards.is_empty(), Ref<ArrayMesh>(), "There is no strand with two points to build cards from.");

	int largest = 1;
	for (const Card &card : cards) {
		largest = MAX(largest, (int)card.members.size());
	}

	Vector<float> occlusion_computed;
	const float *occlusion = nullptr;
	const Vector3 center = p_options.has_center ? p_options.center : get_root_center();
	if (p_occlusion) {
		occlusion = p_occlusion->ptr();
	} else if (p_options.occlusion && p_options.occlusion_cell_size > CMP_EPSILON) {
		const PackedFloat32Array computed = compute_occlusion(p_options.occlusion_cell_size, center, true);
		occlusion_computed.resize(computed.size());
		memcpy(occlusion_computed.ptrw(), computed.ptr(), sizeof(float) * computed.size());
		occlusion = occlusion_computed.ptr();
	}

	// Every strand at the same number of points, so that the points of a card are the means of the points with the same number.
	const Ref<HairGroom> resampled = get_resampled(n);
	ERR_FAIL_COND_V(resampled.is_null(), Ref<ArrayMesh>());
	const Vector3 *rs = resampled->points.ptr();

	const int64_t card_total = cards.size();
	const int64_t vertex_total = card_total * 2 * n;
	ERR_FAIL_COND_V_MSG(vertex_total > 0x7FFFFFFF, Ref<ArrayMesh>(), "There are too many cards for one mesh. Use a bigger card_width.");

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
	indices.resize(card_total * (n - 1) * 6);
	Vector3 *vertex_w = vertices.ptrw();
	Vector3 *normal_w = normals.ptrw();
	float *tangent_w = tangents.ptrw();
	Color *color_w = colors.ptrw();
	Vector2 *uv_w = uvs.ptrw();
	Vector2 *uv2_w = uvs2.ptrw();
	int *index_w = indices.ptrw();

	LocalVector<Vector3> mean;
	LocalVector<float> mean_occlusion;
	AABB bounds;
	bool bounds_started = false;
	int vertex_at = 0;
	int index_at = 0;

	for (int c = 0; c < (int)cards.size(); c++) {
		const LocalVector<int> &members = cards[c].members;
		mean.resize(n);
		mean_occlusion.resize(n);
		for (int k = 0; k < n; k++) {
			mean[k] = Vector3();
			mean_occlusion[k] = 0.0f;
		}
		for (const int s : members) {
			const int a = offsets[s];
			const int count = offsets[s + 1] - a;
			for (int k = 0; k < n; k++) {
				mean[k] += rs[(int64_t)s * n + k];
				if (occlusion) {
					// The same place along the strand in the original points.
					const float at = (float)k / (n - 1) * (count - 1);
					const int i0 = MIN((int)at, count - 2);
					mean_occlusion[k] += Math::lerp(occlusion[a + i0], occlusion[a + i0 + 1], at - i0);
				}
			}
		}
		const float inverse = 1.0f / members.size();
		for (int k = 0; k < n; k++) {
			mean[k] *= inverse;
			mean_occlusion[k] = occlusion ? mean_occlusion[k] * inverse : 1.0f;
		}

		// Few strands in the cell, a narrower card, so that the edge of the hair is not covered by wide cards of single strands.
		const float fill = CLAMP(Math::sqrt((float)members.size() / largest), 0.6f, 1.0f);
		// Cards are wider than their cell, so that neighboring cards overlap and leave no gaps.
		const float width = p_options.card_width * OVERLAP * fill;
		const float random = card_hash(c);

		float arc_total = 0.0f;
		for (int k = 1; k < n; k++) {
			arc_total += mean[k].distance_to(mean[k - 1]);
		}
		float arc = 0.0f;
		Vector3 previous_tangent(0, 1, 0);
		Vector3 previous_normal;
		for (int k = 0; k < n; k++) {
			if (k > 0) {
				arc += mean[k].distance_to(mean[k - 1]);
			}
			Vector3 tangent = mean[MIN(k + 1, n - 1)] - mean[MAX(k - 1, 0)];
			tangent = tangent.length_squared() > CMP_EPSILON2 ? tangent.normalized() : previous_tangent;
			previous_tangent = tangent;

			// The card faces away from the head, carried along the strip like the normal of a strand ribbon.
			Vector3 normal = k == 0 ? mean[0] - center : previous_normal;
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

			const float v = arc_total > CMP_EPSILON ? arc / arc_total : 0.0f;
			const Vector3 offset = side * (0.5f * width * Math::lerp(1.0f, p_options.tip_width_scale, v));
			const float shade = mean_occlusion[k];

			for (int j = 0; j < 2; j++) {
				const float sign = j == 0 ? 1.0f : -1.0f;
				const int vi = vertex_at + 2 * k + j;
				const Vector3 position = mean[k] + offset * sign;
				vertex_w[vi] = position;
				normal_w[vi] = normal;
				tangent_w[vi * 4 + 0] = tangent.x;
				tangent_w[vi * 4 + 1] = tangent.y;
				tangent_w[vi * 4 + 2] = tangent.z;
				tangent_w[vi * 4 + 3] = 1.0f;
				color_w[vi] = Color(shade, shade, shade, 1.0f);
				uv_w[vi] = Vector2(j == 0 ? 1.0f : 0.0f, v);
				uv2_w[vi] = Vector2(random, sign);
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

Ref<ArrayMesh> HairGroom::build_card_mesh(const Dictionary &p_options) const {
	CardOptions options;
	options.card_width = p_options.get("card_width", options.card_width);
	options.points_per_card = p_options.get("points_per_card", options.points_per_card);
	options.tip_width_scale = p_options.get("tip_width_scale", options.tip_width_scale);
	options.occlusion = p_options.get("occlusion", options.occlusion);
	options.occlusion_cell_size = p_options.get("occlusion_cell_size", options.occlusion_cell_size);
	if (p_options.has("center")) {
		options.has_center = true;
		options.center = p_options["center"];
	}
	if (p_options.has("occlusion_values")) {
		const PackedFloat32Array values = p_options["occlusion_values"];
		return build_card_mesh_with(options, &values);
	}
	return build_card_mesh_with(options);
}

// The texture of a card: fine wavy strands side by side, thinner toward the tip, with a soft edge so that the card looks like a lock
// of hair and not like a strip. Red, green and blue hold a gray that varies from strand to strand (it is multiplied with the hair
// color); alpha holds the coverage. It is made by the same rules every time, so that it needs no file.
Ref<Image> HairGroom::make_card_image(int p_width, int p_height, int p_strand_lines) {
	ERR_FAIL_COND_V_MSG(p_width < 4 || p_height < 4 || p_strand_lines < 1, Ref<Image>(), "The card texture needs at least 4x4 pixels and one strand line.");
	const int lines = p_strand_lines;
	const float spacing = 1.0f / lines;

	struct Line {
		float center;
		float wobble;
		float frequency;
		float phase;
		float shade;
	};
	LocalVector<Line> list;
	list.resize(lines);
	for (int j = 0; j < lines; j++) {
		list[j].center = (j + 0.5f) * spacing;
		list[j].wobble = (0.1f + 0.3f * card_hash(j * 4 + 1)) * spacing;
		list[j].frequency = 1.0f + 3.0f * card_hash(j * 4 + 2);
		list[j].phase = Math::TAU * card_hash(j * 4 + 3);
		list[j].shade = 0.55f + 0.45f * card_hash(j * 4 + 4);
	}

	Vector<uint8_t> data;
	data.resize((int64_t)p_width * p_height * 4);
	uint8_t *w = data.ptrw();
	for (int y = 0; y < p_height; y++) {
		const float v = (y + 0.5f) / p_height;
		const float tip = 1.0f - Math::smoothstep(0.8f, 1.0f, v);
		const float half_width = spacing * 0.5f * (1.1f - 0.35f * Math::smoothstep(0.5f, 1.0f, v));
		for (int x = 0; x < p_width; x++) {
			const float u = (x + 0.5f) / p_width;
			float coverage = 0.0f;
			float shade = 0.0f;
			for (int j = 0; j < lines; j++) {
				const float c = list[j].center + list[j].wobble * Math::sin(v * list[j].frequency * Math::TAU + list[j].phase);
				const float d = Math::abs(u - c);
				const float value = 1.0f - Math::smoothstep(half_width * 0.6f, half_width, d);
				if (value > coverage) {
					coverage = value;
					shade = list[j].shade;
				}
			}
			const float edge = Math::smoothstep(0.0f, 0.06f, u) * Math::smoothstep(0.0f, 0.06f, 1.0f - u);
			const float alpha = coverage * edge * tip;
			uint8_t *pixel = w + ((int64_t)y * p_width + x) * 4;
			const uint8_t gray = (uint8_t)CLAMP((int)Math::round(shade * 255.0f), 0, 255);
			pixel[0] = gray;
			pixel[1] = gray;
			pixel[2] = gray;
			pixel[3] = (uint8_t)CLAMP((int)Math::round(alpha * 255.0f), 0, 255);
		}
	}
	return Image::create_from_data(p_width, p_height, false, Image::FORMAT_RGBA8, data);
}
