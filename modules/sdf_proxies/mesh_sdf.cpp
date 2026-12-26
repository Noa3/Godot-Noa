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

#include "core/io/compression.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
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

static const uint32_t FORMAT_VERSION = 1;

String MeshSDF::content_key(const Vector<Face3> &p_faces) {
	// FNV-1a over the float bits of all vertices.
	uint64_t hash = 1469598103934665603ULL ^ FORMAT_VERSION ^ (uint64_t(SIZE) << 8);
	const Face3 *faces = p_faces.ptr();
	for (int i = 0; i < p_faces.size(); i++) {
		for (int k = 0; k < 3; k++) {
			const float c[3] = { float(faces[i].vertex[k].x), float(faces[i].vertex[k].y), float(faces[i].vertex[k].z) };
			for (int a = 0; a < 3; a++) {
				uint32_t bits;
				memcpy(&bits, &c[a], sizeof(bits));
				hash = (hash ^ bits) * 1099511628211ULL;
			}
		}
	}
	return String::num_uint64(hash, 16).lpad(16, "0");
}

String MeshSDF::cache_path(const String &p_key) {
	return "res://.godot/bblight_fields/" + p_key + ".fld";
}

Vector<uint8_t> MeshSDF::serialize() const {
	Vector<uint8_t> compressed;
	const int64_t max_size = Compression::get_max_compressed_buffer_size(data.size(), Compression::MODE_ZSTD);
	compressed.resize(max_size);
	const int64_t size = Compression::compress(compressed.ptrw(), data.ptr(), data.size(), Compression::MODE_ZSTD);
	if (size <= 0) {
		return Vector<uint8_t>();
	}
	compressed.resize(size);

	Vector<uint8_t> out;
	out.resize(4 + 12 + 8 * 4 + 4);
	uint8_t *w = out.ptrw();
	memcpy(w, "BBSF", 4);
	w += 4;
	const uint32_t header[3] = { FORMAT_VERSION, SIZE, uint32_t(data.size()) };
	memcpy(w, header, 12);
	w += 12;
	const float floats[8] = { range, fill, float(box.position.x), float(box.position.y), float(box.position.z), float(box.size.x), float(box.size.y), float(box.size.z) };
	memcpy(w, floats, 8 * 4);
	w += 8 * 4;
	const uint32_t compressed_size = uint32_t(size);
	memcpy(w, &compressed_size, 4);
	out.append_array(compressed);
	return out;
}

bool MeshSDF::deserialize(const Vector<uint8_t> &p_bytes, MeshSDF &r_sdf) {
	const int header_size = 4 + 12 + 8 * 4 + 4;
	if (p_bytes.size() < header_size || memcmp(p_bytes.ptr(), "BBSF", 4) != 0) {
		return false;
	}
	const uint8_t *r = p_bytes.ptr() + 4;
	uint32_t header[3];
	memcpy(header, r, 12);
	r += 12;
	if (header[0] != FORMAT_VERSION || header[1] != SIZE || header[2] != SIZE * SIZE * SIZE) {
		return false;
	}
	float floats[8];
	memcpy(floats, r, 8 * 4);
	r += 8 * 4;
	uint32_t compressed_size;
	memcpy(&compressed_size, r, 4);
	r += 4;
	if (int64_t(compressed_size) > p_bytes.size() - header_size) {
		return false;
	}
	r_sdf.data.resize(header[2]);
	if (Compression::decompress(r_sdf.data.ptrw(), header[2], r, compressed_size, Compression::MODE_ZSTD) != int64_t(header[2])) {
		r_sdf.data.clear();
		return false;
	}
	r_sdf.range = floats[0];
	r_sdf.fill = floats[1];
	r_sdf.box = AABB(Vector3(floats[2], floats[3], floats[4]), Vector3(floats[5], floats[6], floats[7]));
	return true;
}

bool MeshSDF::load(const String &p_key, MeshSDF &r_sdf) {
	const String path = cache_path(p_key);
	if (!FileAccess::exists(path)) {
		return false;
	}
	const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(path);
	return deserialize(bytes, r_sdf);
}

bool MeshSDF::save(const String &p_key) const {
	const Vector<uint8_t> bytes = serialize();
	if (bytes.is_empty()) {
		return false;
	}
	Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (dir.is_null() || dir->make_dir_recursive("res://.godot/bblight_fields") != OK) {
		return false;
	}
	Ref<FileAccess> file = FileAccess::open(cache_path(p_key), FileAccess::WRITE);
	if (file.is_null()) {
		return false; // Not writable, for example in an exported game. The field is only kept in memory then.
	}
	file->store_buffer(bytes);
	return true;
}
