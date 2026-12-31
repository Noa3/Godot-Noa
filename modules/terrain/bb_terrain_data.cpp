/**************************************************************************/
/*  bb_terrain_data.cpp                                                   */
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

#include "bb_terrain_data.h"

#include "core/math/math_funcs.h"
#include "core/object/class_db.h"

void BBTerrainData::_update_range() {
	if (!is_valid()) {
		min_height = 0.0f;
		max_height = 0.0f;
		range_dirty = false;
		return;
	}
	const float *r = heights.ptr();
	float lo = r[0];
	float hi = r[0];
	for (int i = 1; i < heights.size(); i++) {
		lo = MIN(lo, r[i]);
		hi = MAX(hi, r[i]);
	}
	min_height = lo;
	max_height = hi;
	range_dirty = false;
}

void BBTerrainData::_reset_splat() {
	// Layer 0 everywhere.
	splat.resize(resolution * resolution * 4);
	uint8_t *w = splat.ptrw();
	for (int i = 0; i < resolution * resolution; i++) {
		w[i * 4 + 0] = 255;
		w[i * 4 + 1] = 0;
		w[i * 4 + 2] = 0;
		w[i * 4 + 3] = 0;
	}
}

void BBTerrainData::_ensure_splat_size() {
	if (resolution > 0 && splat.size() != resolution * resolution * 4) {
		_reset_splat();
	}
}

void BBTerrainData::create(int p_resolution, float p_cell_size, float p_base_height) {
	ERR_FAIL_COND_MSG(p_resolution < MIN_RESOLUTION || p_resolution > MAX_RESOLUTION, vformat("BBTerrainData resolution must be between %d and %d.", MIN_RESOLUTION, MAX_RESOLUTION));
	ERR_FAIL_COND_MSG(p_cell_size <= 0.0f, "BBTerrainData cell size must be greater than zero.");
	resolution = p_resolution;
	cell_size = p_cell_size;
	heights.resize(resolution * resolution);
	heights.fill(p_base_height);
	min_height = p_base_height;
	max_height = p_base_height;
	range_dirty = false;
	_reset_splat();
	emit_changed();
	notify_property_list_changed();
}

void BBTerrainData::set_resolution(int p_resolution) {
	if (p_resolution == resolution) {
		return;
	}
	if (is_valid()) {
		resize(p_resolution);
	} else {
		create(p_resolution, cell_size, 0.0f);
	}
}

void BBTerrainData::resize(int p_resolution) {
	ERR_FAIL_COND_MSG(p_resolution < MIN_RESOLUTION || p_resolution > MAX_RESOLUTION, vformat("BBTerrainData resolution must be between %d and %d.", MIN_RESOLUTION, MAX_RESOLUTION));
	if (!is_valid()) {
		create(p_resolution, cell_size, 0.0f);
		return;
	}
	if (p_resolution == resolution) {
		return;
	}
	_ensure_splat_size();
	// Keep the size of the terrain in meters, so the cell size changes with the resolution.
	const float world_size = (resolution - 1) * cell_size;
	Vector<float> new_heights;
	new_heights.resize(p_resolution * p_resolution);
	Vector<uint8_t> new_splat;
	new_splat.resize(p_resolution * p_resolution * 4);
	const float ratio = (float)(resolution - 1) / (float)(p_resolution - 1);
	const int old_res = resolution;
	for (int z = 0; z < p_resolution; z++) {
		for (int x = 0; x < p_resolution; x++) {
			const Vector2 cell(x * ratio, z * ratio);
			new_heights.write[z * p_resolution + x] = get_height_bilinear(cell);
			const int sx = CLAMP((int)Math::round(cell.x), 0, old_res - 1);
			const int sz = CLAMP((int)Math::round(cell.y), 0, old_res - 1);
			for (int c = 0; c < 4; c++) {
				new_splat.write[(z * p_resolution + x) * 4 + c] = splat[(sz * old_res + sx) * 4 + c];
			}
		}
	}
	resolution = p_resolution;
	cell_size = world_size / (float)(p_resolution - 1);
	heights = new_heights;
	splat = new_splat;
	range_dirty = true;
	emit_changed();
}

void BBTerrainData::set_cell_size(float p_cell_size) {
	ERR_FAIL_COND(p_cell_size <= 0.0f);
	cell_size = p_cell_size;
	emit_changed();
}

Vector2 BBTerrainData::get_size() const {
	const float side = MAX(resolution - 1, 0) * cell_size;
	return Vector2(side, side);
}

void BBTerrainData::set_heights(const Vector<float> &p_heights) {
	const int n = p_heights.size();
	const int res = (int)Math::round(Math::sqrt((double)n));
	if (res < MIN_RESOLUTION || res > MAX_RESOLUTION || res * res != n) {
		if (n != 0) {
			WARN_PRINT("BBTerrainData: the height array is not a square grid, ignoring it.");
		}
		resolution = 0;
		heights.clear();
		splat.clear();
		return;
	}
	resolution = res;
	heights = p_heights;
	range_dirty = true;
	_ensure_splat_size();
	emit_changed();
}

void BBTerrainData::set_splat_bytes(const Vector<uint8_t> &p_splat) {
	splat = p_splat;
	emit_changed();
}

Vector<uint8_t> BBTerrainData::get_splat_bytes() {
	_ensure_splat_size();
	return splat;
}

float BBTerrainData::get_height(int p_x, int p_z) const {
	ERR_FAIL_COND_V(!is_valid(), 0.0f);
	p_x = CLAMP(p_x, 0, resolution - 1);
	p_z = CLAMP(p_z, 0, resolution - 1);
	return heights[p_z * resolution + p_x];
}

void BBTerrainData::set_height(int p_x, int p_z, float p_height) {
	ERR_FAIL_COND(!is_valid());
	ERR_FAIL_INDEX(p_x, resolution);
	ERR_FAIL_INDEX(p_z, resolution);
	float &h = heights.write[p_z * resolution + p_x];
	if (h <= min_height || h >= max_height) {
		range_dirty = true;
	}
	h = p_height;
	min_height = MIN(min_height, p_height);
	max_height = MAX(max_height, p_height);
}

float BBTerrainData::get_height_bilinear(const Vector2 &p_cell) const {
	ERR_FAIL_COND_V(!is_valid(), 0.0f);
	const float max_c = (float)(resolution - 1);
	const float cx = CLAMP(p_cell.x, 0.0f, max_c);
	const float cz = CLAMP(p_cell.y, 0.0f, max_c);
	const int x0 = MIN((int)Math::floor(cx), resolution - 2);
	const int z0 = MIN((int)Math::floor(cz), resolution - 2);
	const float tx = cx - x0;
	const float tz = cz - z0;
	const float *h = heights.ptr();
	const float h00 = h[z0 * resolution + x0];
	const float h10 = h[z0 * resolution + x0 + 1];
	const float h01 = h[(z0 + 1) * resolution + x0];
	const float h11 = h[(z0 + 1) * resolution + x0 + 1];
	return Math::lerp(Math::lerp(h00, h10, tx), Math::lerp(h01, h11, tx), tz);
}

float BBTerrainData::get_height_at_position(const Vector2 &p_local_xz) const {
	const float max_local = (resolution - 1) * cell_size;
	if (!is_valid() || p_local_xz.x < 0.0f || p_local_xz.y < 0.0f || p_local_xz.x > max_local || p_local_xz.y > max_local) {
		return NAN;
	}
	return get_height_bilinear(p_local_xz / cell_size);
}

Vector3 BBTerrainData::get_normal(int p_x, int p_z) const {
	ERR_FAIL_COND_V(!is_valid(), Vector3(0, 1, 0));
	const float dx = get_height(p_x - 1, p_z) - get_height(p_x + 1, p_z);
	const float dz = get_height(p_x, p_z - 1) - get_height(p_x, p_z + 1);
	return Vector3(dx, 2.0f * cell_size, dz).normalized();
}

float BBTerrainData::get_min_height() {
	if (range_dirty) {
		_update_range();
	}
	return min_height;
}

float BBTerrainData::get_max_height() {
	if (range_dirty) {
		_update_range();
	}
	return max_height;
}

Color BBTerrainData::get_splat(int p_x, int p_z) {
	ERR_FAIL_COND_V(!is_valid(), Color());
	ERR_FAIL_INDEX_V(p_x, resolution, Color());
	ERR_FAIL_INDEX_V(p_z, resolution, Color());
	_ensure_splat_size();
	const uint8_t *s = splat.ptr() + (p_z * resolution + p_x) * 4;
	return Color(s[0] / 255.0f, s[1] / 255.0f, s[2] / 255.0f, s[3] / 255.0f);
}

void BBTerrainData::set_splat(int p_x, int p_z, const Color &p_weights) {
	ERR_FAIL_COND(!is_valid());
	ERR_FAIL_INDEX(p_x, resolution);
	ERR_FAIL_INDEX(p_z, resolution);
	_ensure_splat_size();
	uint8_t *s = splat.ptrw() + (p_z * resolution + p_x) * 4;
	s[0] = (uint8_t)CLAMP(Math::round(p_weights.r * 255.0f), 0.0f, 255.0f);
	s[1] = (uint8_t)CLAMP(Math::round(p_weights.g * 255.0f), 0.0f, 255.0f);
	s[2] = (uint8_t)CLAMP(Math::round(p_weights.b * 255.0f), 0.0f, 255.0f);
	s[3] = (uint8_t)CLAMP(Math::round(p_weights.a * 255.0f), 0.0f, 255.0f);
}

void BBTerrainData::fill_splat(int p_layer) {
	ERR_FAIL_COND(!is_valid());
	ERR_FAIL_INDEX(p_layer, 4);
	splat.resize(resolution * resolution * 4);
	uint8_t *w = splat.ptrw();
	for (int i = 0; i < resolution * resolution; i++) {
		for (int c = 0; c < 4; c++) {
			w[i * 4 + c] = c == p_layer ? 255 : 0;
		}
	}
}

void BBTerrainData::import_heightmap(const Ref<Image> &p_image, float p_min_height, float p_max_height) {
	ERR_FAIL_COND(p_image.is_null() || p_image->is_empty());
	Ref<Image> img = p_image->duplicate();
	if (img->is_compressed()) {
		ERR_FAIL_COND_MSG(img->decompress() != OK, "BBTerrainData: could not decompress the height map image.");
	}
	const int res = CLAMP(MAX(img->get_width(), img->get_height()), (int)MIN_RESOLUTION, (int)MAX_RESOLUTION);
	if (img->get_width() != res || img->get_height() != res) {
		img->resize(res, res, Image::INTERPOLATE_BILINEAR);
	}
	create(res, cell_size > 0.0f ? cell_size : 1.0f, p_min_height);
	float *h = heights.ptrw();
	const float range = p_max_height - p_min_height;
	for (int z = 0; z < res; z++) {
		for (int x = 0; x < res; x++) {
			h[z * res + x] = p_min_height + img->get_pixel(x, z).r * range;
		}
	}
	range_dirty = true;
	emit_changed();
}

Ref<Image> BBTerrainData::get_height_image() const {
	ERR_FAIL_COND_V(!is_valid(), Ref<Image>());
	Vector<uint8_t> bytes;
	bytes.resize(heights.size() * (int)sizeof(float));
	memcpy(bytes.ptrw(), heights.ptr(), bytes.size());
	return Image::create_from_data(resolution, resolution, false, Image::FORMAT_RF, bytes);
}

Ref<Image> BBTerrainData::get_splat_image() {
	ERR_FAIL_COND_V(!is_valid(), Ref<Image>());
	_ensure_splat_size();
	return Image::create_from_data(resolution, resolution, false, Image::FORMAT_RGBA8, splat);
}

Ref<Image> BBTerrainData::get_normal_image() const {
	ERR_FAIL_COND_V(!is_valid(), Ref<Image>());
	Vector<uint8_t> bytes;
	bytes.resize(resolution * resolution * 2);
	uint8_t *w = bytes.ptrw();
	for (int z = 0; z < resolution; z++) {
		for (int x = 0; x < resolution; x++) {
			const Vector3 n = get_normal(x, z);
			w[(z * resolution + x) * 2 + 0] = (uint8_t)CLAMP(Math::round((n.x * 0.5f + 0.5f) * 255.0f), 0.0f, 255.0f);
			w[(z * resolution + x) * 2 + 1] = (uint8_t)CLAMP(Math::round((n.z * 0.5f + 0.5f) * 255.0f), 0.0f, 255.0f);
		}
	}
	return Image::create_from_data(resolution, resolution, false, Image::FORMAT_RG8, bytes);
}

Vector3 BBTerrainData::intersect_ray(const Vector3 &p_origin, const Vector3 &p_direction, float p_max_distance) {
	const Vector3 none(NAN, NAN, NAN);
	ERR_FAIL_COND_V(!is_valid(), none);
	const Vector3 dir = p_direction.normalized();
	if (dir.is_zero_approx()) {
		return none;
	}
	const float side = (resolution - 1) * cell_size;
	const Vector3 lo(0.0f, get_min_height(), 0.0f);
	const Vector3 hi(side, get_max_height(), side);

	// Slab test against the box around the terrain.
	float t0 = 0.0f;
	float t1 = p_max_distance;
	for (int a = 0; a < 3; a++) {
		if (Math::is_zero_approx(dir[a])) {
			if (p_origin[a] < lo[a] || p_origin[a] > hi[a]) {
				return none;
			}
			continue;
		}
		float ta = (lo[a] - p_origin[a]) / dir[a];
		float tb = (hi[a] - p_origin[a]) / dir[a];
		if (ta > tb) {
			SWAP(ta, tb);
		}
		t0 = MAX(t0, ta);
		t1 = MIN(t1, tb);
		if (t0 > t1) {
			return none;
		}
	}

	const float step = cell_size * 0.5f;
	const auto above = [&](float t) {
		const Vector3 p = p_origin + dir * t;
		return p.y - get_height_bilinear(Vector2(p.x, p.z) / cell_size);
	};
	if (above(t0) < 0.0f) {
		return none; // Starts below the surface.
	}
	float prev_t = t0;
	for (float t = t0 + step;; t += step) {
		const bool last = t >= t1;
		if (last) {
			t = t1;
		}
		if (above(t) <= 0.0f) {
			float a = prev_t;
			float b = t;
			for (int i = 0; i < 20; i++) {
				const float m = (a + b) * 0.5f;
				if (above(m) > 0.0f) {
					a = m;
				} else {
					b = m;
				}
			}
			return p_origin + dir * ((a + b) * 0.5f);
		}
		prev_t = t;
		if (last) {
			break;
		}
	}
	return none;
}

Rect2i BBTerrainData::clip_region(const Rect2i &p_region) const {
	if (!is_valid()) {
		return Rect2i();
	}
	return p_region.intersection(Rect2i(0, 0, resolution, resolution));
}

Vector<float> BBTerrainData::get_height_region(const Rect2i &p_region) const {
	Vector<float> out;
	const Rect2i r = clip_region(p_region);
	out.resize(r.size.x * r.size.y);
	float *w = out.ptrw();
	const float *h = heights.ptr();
	for (int z = 0; z < r.size.y; z++) {
		for (int x = 0; x < r.size.x; x++) {
			w[z * r.size.x + x] = h[(r.position.y + z) * resolution + r.position.x + x];
		}
	}
	return out;
}

void BBTerrainData::set_height_region(const Rect2i &p_region, const Vector<float> &p_heights) {
	const Rect2i r = clip_region(p_region);
	ERR_FAIL_COND_MSG(r != p_region, "BBTerrainData: the region lies outside of the height map.");
	ERR_FAIL_COND(p_heights.size() != r.size.x * r.size.y);
	float *h = heights.ptrw();
	const float *src = p_heights.ptr();
	for (int z = 0; z < r.size.y; z++) {
		for (int x = 0; x < r.size.x; x++) {
			h[(r.position.y + z) * resolution + r.position.x + x] = src[z * r.size.x + x];
		}
	}
	range_dirty = true;
	emit_changed();
}

Vector<uint8_t> BBTerrainData::get_splat_region(const Rect2i &p_region) {
	Vector<uint8_t> out;
	_ensure_splat_size();
	const Rect2i r = clip_region(p_region);
	out.resize(r.size.x * r.size.y * 4);
	uint8_t *w = out.ptrw();
	const uint8_t *sp = splat.ptr();
	for (int z = 0; z < r.size.y; z++) {
		for (int x = 0; x < r.size.x; x++) {
			for (int c = 0; c < 4; c++) {
				w[(z * r.size.x + x) * 4 + c] = sp[((r.position.y + z) * resolution + r.position.x + x) * 4 + c];
			}
		}
	}
	return out;
}

void BBTerrainData::set_splat_region(const Rect2i &p_region, const Vector<uint8_t> &p_splat) {
	_ensure_splat_size();
	const Rect2i r = clip_region(p_region);
	ERR_FAIL_COND_MSG(r != p_region, "BBTerrainData: the region lies outside of the splat map.");
	ERR_FAIL_COND(p_splat.size() != r.size.x * r.size.y * 4);
	uint8_t *sp = splat.ptrw();
	const uint8_t *src = p_splat.ptr();
	for (int z = 0; z < r.size.y; z++) {
		for (int x = 0; x < r.size.x; x++) {
			for (int c = 0; c < 4; c++) {
				sp[((r.position.y + z) * resolution + r.position.x + x) * 4 + c] = src[(z * r.size.x + x) * 4 + c];
			}
		}
	}
	emit_changed();
}

Rect2i BBTerrainData::apply_brush(BrushMode p_mode, const Vector2 &p_local_xz, float p_radius, float p_strength, float p_falloff, int p_layer, float p_target_height) {
	ERR_FAIL_COND_V(!is_valid(), Rect2i());
	ERR_FAIL_COND_V(p_radius <= 0.0f, Rect2i());
	p_layer = CLAMP(p_layer, 0, 3);
	p_falloff = CLAMP(p_falloff, 0.0f, 1.0f);
	const Vector2 center = p_local_xz / cell_size;
	const float radius_cells = p_radius / cell_size;
	const int x0 = (int)Math::floor(center.x - radius_cells);
	const int x1 = (int)Math::ceil(center.x + radius_cells);
	const int z0 = (int)Math::floor(center.y - radius_cells);
	const int z1 = (int)Math::ceil(center.y + radius_cells);
	const Rect2i region = clip_region(Rect2i(x0, z0, x1 - x0 + 1, z1 - z0 + 1));
	if (region.size.x <= 0 || region.size.y <= 0) {
		return Rect2i();
	}

	// Smoothing reads the heights from before the dab, so the result does not depend on the order of the cells.
	Vector<float> before;
	if (p_mode == BRUSH_SMOOTH) {
		before = heights;
	}
	_ensure_splat_size();
	float *h = heights.ptrw();
	uint8_t *sp = splat.ptrw();
	const float hard = 1.0f - p_falloff;
	for (int z = region.position.y; z < region.position.y + region.size.y; z++) {
		for (int x = region.position.x; x < region.position.x + region.size.x; x++) {
			const float d = Vector2((float)x, (float)z).distance_to(center) / radius_cells;
			if (d >= 1.0f) {
				continue;
			}
			float w = 1.0f;
			if (d > hard) {
				w = 1.0f - Math::smoothstep(hard, 1.0f, d);
			}
			if (w <= 0.0f) {
				continue;
			}
			const int i = z * resolution + x;
			switch (p_mode) {
				case BRUSH_RAISE: {
					h[i] += p_strength * w;
				} break;
				case BRUSH_LOWER: {
					h[i] -= p_strength * w;
				} break;
				case BRUSH_SMOOTH: {
					float sum = 0.0f;
					int count = 0;
					for (int dz = -1; dz <= 1; dz++) {
						for (int dx = -1; dx <= 1; dx++) {
							const int nx = x + dx;
							const int nz = z + dz;
							if (nx >= 0 && nz >= 0 && nx < resolution && nz < resolution) {
								sum += before[nz * resolution + nx];
								count++;
							}
						}
					}
					h[i] = Math::lerp(before[i], sum / (float)count, CLAMP(p_strength * w, 0.0f, 1.0f));
				} break;
				case BRUSH_FLATTEN: {
					h[i] = Math::lerp(h[i], p_target_height, CLAMP(p_strength * w, 0.0f, 1.0f));
				} break;
				case BRUSH_PAINT: {
					float weights[4];
					float total = 0.0f;
					for (int c = 0; c < 4; c++) {
						weights[c] = sp[i * 4 + c] / 255.0f;
						total += weights[c];
					}
					if (total <= 0.0f) {
						weights[0] = 1.0f;
						total = 1.0f;
					}
					for (int c = 0; c < 4; c++) {
						weights[c] /= total;
					}
					weights[p_layer] += CLAMP(p_strength * w, 0.0f, 1.0f);
					const float norm = 1.0f / (weights[0] + weights[1] + weights[2] + weights[3]);
					for (int c = 0; c < 4; c++) {
						sp[i * 4 + c] = (uint8_t)CLAMP((int)Math::round(weights[c] * norm * 255.0f), 0, 255);
					}
				} break;
			}
		}
	}
	if (p_mode != BRUSH_PAINT) {
		range_dirty = true;
	}
	emit_changed();
	return region;
}

void BBTerrainData::notify_changed() {
	emit_changed();
}

void BBTerrainData::_bind_methods() {
	ClassDB::bind_method(D_METHOD("create", "resolution", "cell_size", "base_height"), &BBTerrainData::create, DEFVAL(1.0f), DEFVAL(0.0f));
	ClassDB::bind_method(D_METHOD("is_valid"), &BBTerrainData::is_valid);
	ClassDB::bind_method(D_METHOD("set_resolution", "resolution"), &BBTerrainData::set_resolution);
	ClassDB::bind_method(D_METHOD("get_resolution"), &BBTerrainData::get_resolution);
	ClassDB::bind_method(D_METHOD("resize", "resolution"), &BBTerrainData::resize);
	ClassDB::bind_method(D_METHOD("set_cell_size", "cell_size"), &BBTerrainData::set_cell_size);
	ClassDB::bind_method(D_METHOD("get_cell_size"), &BBTerrainData::get_cell_size);
	ClassDB::bind_method(D_METHOD("get_size"), &BBTerrainData::get_size);

	ClassDB::bind_method(D_METHOD("set_heights", "heights"), &BBTerrainData::set_heights);
	ClassDB::bind_method(D_METHOD("get_heights"), &BBTerrainData::get_heights);
	ClassDB::bind_method(D_METHOD("set_splat_bytes", "splat"), &BBTerrainData::set_splat_bytes);
	ClassDB::bind_method(D_METHOD("get_splat_bytes"), &BBTerrainData::get_splat_bytes);

	ClassDB::bind_method(D_METHOD("get_height", "x", "z"), &BBTerrainData::get_height);
	ClassDB::bind_method(D_METHOD("set_height", "x", "z", "height"), &BBTerrainData::set_height);
	ClassDB::bind_method(D_METHOD("get_height_bilinear", "cell"), &BBTerrainData::get_height_bilinear);
	ClassDB::bind_method(D_METHOD("get_height_at_position", "local_xz"), &BBTerrainData::get_height_at_position);
	ClassDB::bind_method(D_METHOD("get_normal", "x", "z"), &BBTerrainData::get_normal);
	ClassDB::bind_method(D_METHOD("get_min_height"), &BBTerrainData::get_min_height);
	ClassDB::bind_method(D_METHOD("get_max_height"), &BBTerrainData::get_max_height);

	ClassDB::bind_method(D_METHOD("get_splat", "x", "z"), &BBTerrainData::get_splat);
	ClassDB::bind_method(D_METHOD("set_splat", "x", "z", "weights"), &BBTerrainData::set_splat);
	ClassDB::bind_method(D_METHOD("fill_splat", "layer"), &BBTerrainData::fill_splat);

	ClassDB::bind_method(D_METHOD("import_heightmap", "image", "min_height", "max_height"), &BBTerrainData::import_heightmap);
	ClassDB::bind_method(D_METHOD("get_height_image"), &BBTerrainData::get_height_image);
	ClassDB::bind_method(D_METHOD("get_splat_image"), &BBTerrainData::get_splat_image);
	ClassDB::bind_method(D_METHOD("get_normal_image"), &BBTerrainData::get_normal_image);

	ClassDB::bind_method(D_METHOD("intersect_ray", "origin", "direction", "max_distance"), &BBTerrainData::intersect_ray, DEFVAL(100000.0f));
	ClassDB::bind_method(D_METHOD("notify_changed"), &BBTerrainData::notify_changed);

	ClassDB::bind_method(D_METHOD("get_height_region", "region"), &BBTerrainData::get_height_region);
	ClassDB::bind_method(D_METHOD("set_height_region", "region", "heights"), &BBTerrainData::set_height_region);
	ClassDB::bind_method(D_METHOD("get_splat_region", "region"), &BBTerrainData::get_splat_region);
	ClassDB::bind_method(D_METHOD("set_splat_region", "region", "splat"), &BBTerrainData::set_splat_region);
	ClassDB::bind_method(D_METHOD("apply_brush", "mode", "local_position", "radius", "strength", "falloff", "layer", "target_height"), &BBTerrainData::apply_brush, DEFVAL(0), DEFVAL(0.0f));

	BIND_ENUM_CONSTANT(BRUSH_RAISE);
	BIND_ENUM_CONSTANT(BRUSH_LOWER);
	BIND_ENUM_CONSTANT(BRUSH_SMOOTH);
	BIND_ENUM_CONSTANT(BRUSH_FLATTEN);
	BIND_ENUM_CONSTANT(BRUSH_PAINT);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "resolution", PROPERTY_HINT_RANGE, "3,8193,1"), "set_resolution", "get_resolution");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cell_size", PROPERTY_HINT_RANGE, "0.01,100,0.01,or_greater,suffix:m"), "set_cell_size", "get_cell_size");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT32_ARRAY, "heights", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_heights", "get_heights");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "splat", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_splat_bytes", "get_splat_bytes");
}
