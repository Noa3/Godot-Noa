/**************************************************************************/
/*  virtual_shadow_sun.cpp                                                */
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

#include "virtual_shadow_sun.h"

#include "core/math/math_funcs.h"

// The pages of a level that a convex polygon (the points' convex hull) touches. The hull is tested against every page
// rectangle in its bounding box with the separating axis test, so a slanted slice does not ask for the pages in the
// corners of its bounding box.
void VirtualShadowSun::get_pages_touched(const Vector<Vector2> &p_points, real_t p_page_size, LocalVector<Vector2i> &r_pages) {
	r_pages.clear();
	const int32_t count = p_points.size();
	if (count == 0 || p_page_size <= 0.0) {
		return;
	}

	// Convex hull (monotone chain).
	LocalVector<Vector2> sorted;
	for (int32_t i = 0; i < count; i++) {
		sorted.push_back(p_points[i]);
	}
	sorted.sort_custom<Comparator<Vector2>>();
	LocalVector<Vector2> hull;
	hull.resize(sorted.size() * 2 + 2);
	int32_t k = 0;
	auto cross = [](const Vector2 &p_o, const Vector2 &p_a, const Vector2 &p_b) {
		return (p_a.x - p_o.x) * (p_b.y - p_o.y) - (p_a.y - p_o.y) * (p_b.x - p_o.x);
	};
	for (uint32_t i = 0; i < sorted.size(); i++) {
		while (k >= 2 && cross(hull[k - 2], hull[k - 1], sorted[i]) <= 0) {
			k--;
		}
		hull[k++] = sorted[i];
	}
	for (int32_t i = int32_t(sorted.size()) - 2, t = k + 1; i >= 0; i--) {
		while (k >= t && cross(hull[k - 2], hull[k - 1], sorted[i]) <= 0) {
			k--;
		}
		hull[k++] = sorted[i];
	}
	k = MAX(k - 1, 1);
	hull.resize(k);

	Vector2 bmin = hull[0];
	Vector2 bmax = hull[0];
	for (int32_t i = 1; i < k; i++) {
		bmin = bmin.min(hull[i]);
		bmax = bmax.max(hull[i]);
	}
	const int32_t x0 = int32_t(Math::floor(bmin.x / p_page_size));
	const int32_t x1 = int32_t(Math::floor(bmax.x / p_page_size));
	const int32_t y0 = int32_t(Math::floor(bmin.y / p_page_size));
	const int32_t y1 = int32_t(Math::floor(bmax.y / p_page_size));

	for (int32_t y = y0; y <= y1; y++) {
		for (int32_t x = x0; x <= x1; x++) {
			const Vector2 rmin(x * p_page_size, y * p_page_size);
			const Vector2 rmax = rmin + Vector2(p_page_size, p_page_size);
			bool separated = false;
			for (int32_t i = 0; i < k && !separated && k > 2; i++) {
				const Vector2 &a = hull[i];
				const Vector2 &b = hull[(i + 1) % k];
				// The hull is counter-clockwise, so its inside is on the left of every edge: if the whole rectangle is on
				// the right of an edge, the two do not touch.
				const Vector2 edge = b - a;
				bool all_outside = true;
				for (int32_t c = 0; c < 4; c++) {
					const Vector2 corner((c & 1) ? rmax.x : rmin.x, (c & 2) ? rmax.y : rmin.y);
					if (edge.x * (corner.y - a.y) - edge.y * (corner.x - a.x) >= 0) {
						all_outside = false;
						break;
					}
				}
				separated = all_outside;
			}
			if (!separated) {
				r_pages.push_back(Vector2i(x, y));
			}
		}
	}
}

real_t VirtualShadowSun::get_level_z_top(int32_t p_level) const {
	return real_t(z_index[p_level] + 3) * z_unit[p_level] + settings.pancake;
}

real_t VirtualShadowSun::get_level_zfar(int32_t p_level) const {
	return z_unit[p_level] * 5.0 + settings.pancake;
}

uint64_t VirtualShadowSun::get_level_key(int32_t p_level) const {
	return uint64_t(z_index[p_level]) * 0x9E3779B97F4A7C15ULL + uint64_t(configuration);
}

void VirtualShadowSun::_request_level(int32_t p_level, const Camera &p_camera, const Vector3 &p_camera_light_space) {
	// The part of the view that this level is chosen for, a little wider on both sides so that the neighbor pages exist
	// where the level changes and where a filter reaches over the end of a page.
	const real_t near_depth = MAX(p_camera.z_near, depth_lo[p_level] * (1.0 - settings.depth_margin));
	const real_t far_depth = MIN(settings.max_distance, depth_hi[p_level] * (1.0 + settings.depth_margin));
	if (near_depth >= far_depth) {
		return;
	}
	const real_t page_size = pages.get_page_size(p_level);
	// Filter reach: about 16 texels around the slice.
	const real_t pad = pages.get_texel_size(p_level) * 16.0;

	Vector<Vector2> points;
	for (int32_t corner = 0; corner < 8; corner++) {
		const real_t depth = (corner & 4) ? far_depth : near_depth;
		const Vector3 view((corner & 1) ? p_camera.tan_half_x * depth : -p_camera.tan_half_x * depth, (corner & 2) ? p_camera.tan_half_y * depth : -p_camera.tan_half_y * depth, -depth);
		const Vector3 light_space = light_basis.xform_inv(p_camera.transform.xform(view));
		for (int32_t s = 0; s < 4; s++) {
			points.push_back(Vector2(light_space.x + ((s & 1) ? pad : -pad), light_space.y + ((s & 2) ? pad : -pad)));
		}
	}

	LocalVector<Vector2i> touched;
	get_pages_touched(points, page_size, touched);
	for (const Vector2i &page : touched) {
		if (use_marks && !_is_marked(p_level, page.x, page.y)) {
			marks_filtered++;
			continue;
		}
		pages.request(p_level, page.x, page.y);
	}
}

bool VirtualShadowSun::_is_marked(int32_t p_level, int32_t p_x, int32_t p_y) const {
	// The page or one next to it: the marks are some frames old, and the view moved since.
	const uint32_t *level_words = mark_words + p_level * Marks::WORDS_PER_LEVEL;
	for (int32_t dy = -1; dy <= 1; dy++) {
		for (int32_t dx = -1; dx <= 1; dx++) {
			const int32_t index = VirtualShadowPages::get_table_index(p_x + dx, p_y + dy);
			if (level_words[index >> 5] & (1u << (index & 31))) {
				return true;
			}
		}
	}
	return false;
}

uint64_t VirtualShadowSun::make_marks_key(const Basis &p_light_basis, float p_level_scale, uint32_t p_level_count, float p_first_page_size) {
	uint64_t hash = 14695981039346656037ULL;
	const auto mix = [&hash](float p_value) {
		uint32_t bits;
		memcpy(&bits, &p_value, sizeof(bits));
		hash = (hash ^ bits) * 1099511628211ULL;
	};
	for (int32_t c = 0; c < 3; c++) {
		const Vector3 column = p_light_basis.get_column(c);
		mix(float(column.x));
		mix(float(column.y));
		mix(float(column.z));
	}
	mix(p_level_scale);
	mix(float(p_level_count));
	mix(p_first_page_size);
	return hash;
}

void VirtualShadowSun::update(uint64_t p_frame, const Basis &p_light_basis, const Camera &p_camera, const Settings &p_settings, const Marks *p_marks) {
	settings = p_settings;
	frame = p_frame;

	// Where the levels are: one texel of the first level is a pixel at a reference depth, and each level doubles it.
	const real_t pixel = p_camera.pixel_angle * Math::pow(real_t(2.0), settings.resolution_bias);
	const real_t reference_depth = MAX(p_camera.z_near * 2.0, real_t(0.25));
	// A quarter of an octave steps, so a small change of the field of view or the window does not move everything.
	const real_t new_texel0 = Math::pow(real_t(2.0), real_t(Math::round(Math::log2(pixel * reference_depth) * 4.0) / 4.0));
	const real_t new_scale = Math::log2(pixel / new_texel0);
	const real_t max_depth = MAX(settings.max_distance, p_camera.z_near * 2.0);
	const int32_t new_levels = CLAMP(int32_t(Math::floor(Math::log2(max_depth) + new_scale + 0.5)) + 1, 1, VirtualShadowPages::MAX_LEVELS);
	const uint32_t new_pool = CLAMP(settings.pool_pages, uint32_t(VirtualShadowPages::MIN_POOL_PAGES), uint32_t(VirtualShadowPages::MAX_POOL_PAGES));

	const bool reconfigure = new_levels != level_count || new_texel0 != texel0 || new_pool != pool_pages;
	if (reconfigure) {
		level_count = new_levels;
		texel0 = new_texel0;
		pool_pages = new_pool;
		pages.configure(level_count, texel0 * real_t(VirtualShadowPages::LEVEL_TEXELS), pool_pages);
		// An eighth of the pool for the still parts of pages that move.
		static_layer.configure(pool_pages, settings.static_layer ? MAX(pool_pages / 8, 16u) : 0u);
		configuration++;
		has_basis = false;
	}
	level_scale = new_scale;

	// A turned sun changes every page.
	if (has_basis && (light_basis.get_column(0).dot(p_light_basis.get_column(0)) < 0.999999 || light_basis.get_column(1).dot(p_light_basis.get_column(1)) < 0.999999 || light_basis.get_column(2).dot(p_light_basis.get_column(2)) < 0.999999)) {
		pages.invalidate_all();
		static_layer.invalidate_all();
	}
	light_basis = p_light_basis;
	has_basis = true;

	const Vector3 camera_light = light_basis.xform_inv(p_camera.transform.origin);
	const real_t k3 = Math::sqrt(1.0 + p_camera.tan_half_x * p_camera.tan_half_x + p_camera.tan_half_y * p_camera.tan_half_y);

	for (int32_t l = 0; l < level_count; l++) {
		depth_lo[l] = l == 0 ? 0.0 : Math::pow(real_t(2.0), real_t(real_t(l) - 0.5 - level_scale));
		depth_hi[l] = l == level_count - 1 ? max_depth : Math::pow(real_t(2.0), real_t(real_t(l) + 0.5 - level_scale));
		// What the pages of the level have to hold: receivers within the far end of the level's range from the camera.
		const real_t reach = MIN(depth_hi[l], max_depth) * (1.0 + settings.depth_margin) * k3;
		z_unit[l] = MAX(reach * 0.5, real_t(0.01));
		z_index[l] = int64_t(Math::floor(camera_light.z / z_unit[l]));
	}

	marks_key = make_marks_key(light_basis, float(level_scale), uint32_t(level_count), float(pages.get_page_size(0)));
	use_marks = p_marks && p_marks->words && p_marks->key == marks_key && p_marks->level_count == uint32_t(level_count);
	mark_words = use_marks ? p_marks->words : nullptr;
	marks_filtered = 0;

	pages.begin_frame(frame, Vector2(camera_light.x, camera_light.y));
	for (int32_t l = 0; l < level_count; l++) {
		_request_level(l, p_camera, camera_light);
	}
	pages.resolve();
}

const VirtualShadowFrame &VirtualShadowSun::finish_frame() {
	frame_data.active = level_count > 0;
	frame_data.light_basis = light_basis;
	frame_data.level_count = uint32_t(level_count);
	frame_data.pool_pages = pool_pages;
	frame_data.pool_grid_width = pages.get_pool_grid_width();
	frame_data.depth_16_bits = settings.depth_16_bits;
	frame_data.level_scale = float(level_scale);
	for (int32_t l = 0; l < level_count; l++) {
		VirtualShadowFrame::Level &level = frame_data.levels[l];
		level.z_top = float(get_level_z_top(l));
		level.zfar = float(get_level_zfar(l));
		level.page_size = float(pages.get_page_size(l));
		level.texel_size = float(pages.get_texel_size(l));
	}

	const uint32_t words_per_level = uint32_t(VirtualShadowPages::LEVEL_PAGES * VirtualShadowPages::LEVEL_PAGES * 2);
	table.resize(words_per_level * uint32_t(level_count));
	uint64_t hash = 14695981039346656037ULL;
	for (int32_t l = 0; l < level_count; l++) {
		for (int32_t i = 0; i < VirtualShadowPages::LEVEL_PAGES * VirtualShadowPages::LEVEL_PAGES; i++) {
			uint32_t entry[2];
			pages.pack_entry(l, i, entry);
			const uint32_t at = uint32_t(l) * words_per_level + uint32_t(i) * 2;
			table[at] = entry[0];
			table[at + 1] = entry[1];
			hash = (hash ^ entry[0]) * 1099511628211ULL;
			hash = (hash ^ entry[1]) * 1099511628211ULL;
		}
	}
	if (hash != table_hash) {
		table_hash = hash;
		table_version++;
	}
	frame_data.table = table.ptr();
	frame_data.table_words = uint32_t(table.size());
	frame_data.table_version = table_version;
	frame_data.configuration = configuration;
	frame_data.marks_key = marks_key;
	frame_data.mark_from_depth = settings.depth_marking;
	frame_data.static_slots = static_layer.get_slot_count();
	frame_data.static_grid_width = static_layer.get_grid_width();
	return frame_data;
}
