/**************************************************************************/
/*  mesh_sdf.cpp                                                          */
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

#include "mesh_sdf.h"

#include "core/math/face3.h"

// Slightly off the axes, so the ray does not run along the edges of axis-aligned geometry.
static const Vector3 RAY_DIRECTION = Vector3(1, 0.0137, 0.0071);

bool MeshSDF::compute(const Vector<Face3> &p_faces, MeshSDF &r_sdf) {
	const int face_count = p_faces.size();
	if (face_count == 0 || uint32_t(face_count) > MAX_TRIANGLES) {
		return false;
	}
	const Face3 *faces = p_faces.ptr();

	AABB bounds(faces[0].vertex[0], Vector3());
	for (int i = 0; i < face_count; i++) {
		for (int k = 0; k < 3; k++) {
			bounds.expand_to(faces[i].vertex[k]);
		}
	}
	const real_t longest = bounds.get_longest_axis_size();
	if (longest <= CMP_EPSILON) {
		return false;
	}
	// The margin is two cells wide, so the field's border values are clearly outside.
	const real_t margin = longest * 0.1;
	r_sdf.box = bounds.grow(margin);
	const Vector3 cell = r_sdf.box.size / real_t(SIZE);
	r_sdf.range = float(MAX(cell.x, MAX(cell.y, cell.z)) * 4.0);

	r_sdf.data.resize(SIZE * SIZE * SIZE);
	uint8_t *out = r_sdf.data.ptrw();

	uint32_t inside_count = 0;
	uint32_t bounds_cells = 0;
	for (uint32_t z = 0; z < SIZE; z++) {
		for (uint32_t y = 0; y < SIZE; y++) {
			for (uint32_t x = 0; x < SIZE; x++) {
				const Vector3 p = r_sdf.box.position + (Vector3(x, y, z) + Vector3(0.5, 0.5, 0.5)) * cell;

				real_t best = Math::INF;
				for (int fi = 0; fi < face_count; fi++) {
					const Face3 &f = faces[fi];
					const real_t d = f.get_closest_point_to(p).distance_squared_to(p);
					if (d < best) {
						best = d;
					}
				}
				best = Math::sqrt(best);

				// Inside when a ray along +X crosses an odd number of triangles.
				int crossings = 0;
				for (int fi = 0; fi < face_count; fi++) {
					const Face3 &f = faces[fi];
					if (f.intersects_ray(p, RAY_DIRECTION)) {
						crossings++;
					}
				}
				const bool inside = (crossings & 1) == 1;
				if (inside) {
					inside_count++;
				}
				if (bounds.has_point(p)) {
					bounds_cells++;
				}

				const real_t signed_distance = inside ? -best : best;
				const real_t value = CLAMP(0.5 + signed_distance / (2.0 * r_sdf.range), 0.0, 1.0);
				out[(z * SIZE + y) * SIZE + x] = uint8_t(Math::round(value * 255.0));
			}
		}
	}
	r_sdf.fill = bounds_cells > 0 ? float(inside_count) / float(bounds_cells) : 1.0f;
	return true;
}
