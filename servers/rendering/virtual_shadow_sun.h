/**************************************************************************/
/*  virtual_shadow_sun.h                                                  */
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

#include "core/math/basis.h"
#include "core/math/transform_3d.h"
#include "core/math/vector2.h"
#include "core/templates/local_vector.h"
#include "servers/rendering/virtual_shadow_pages.h"
#include "servers/rendering/virtual_shadow_static.h"

// Godot-Noa: what the renderer needs to know about the virtual shadow map of one sun for one frame (design:
// docs/godot-noa/VIRTUAL_SHADOW_MAPS.md). It is made by VirtualShadowSun on the cull side and read by the light storage of
// the renderer, which owns the graphics resources.
struct VirtualShadowFrame {
	static constexpr int32_t MAX_LEVELS = VirtualShadowPages::MAX_LEVELS;

	struct Level {
		float z_top = 0.0; // Light space z of the near plane of the pages (towards the light).
		float zfar = 1.0; // Length of the depth range from there.
		float page_size = 1.0; // World size of a page.
		float texel_size = 1.0; // World size of a texel.
	};

	bool active = false;
	Basis light_basis; // Columns: the light's x, y and z (z points towards the light). Light space = basis^T * world.
	uint32_t level_count = 0;
	uint32_t pool_pages = 0;
	uint32_t pool_grid_width = 0;
	bool depth_16_bits = true;
	float level_scale = 0.0; // level = floor(log2(view depth) + level_scale + 0.5)
	Level levels[MAX_LEVELS];
	// Page table: two words per page, LEVEL_PAGES * LEVEL_PAGES pages per level (VirtualShadowPages::pack_entry()).
	const uint32_t *table = nullptr;
	uint32_t table_words = 0;
	// What the depth buffer marking has to know to be read back later: marks are only good for the same placement of the levels.
	uint64_t marks_key = 0;
	bool mark_from_depth = false; // The renderer is asked to mark the pages the depth buffer shows (VirtualShadowSun::Marks).
	// The static layer (stage 6): slots of PAGE_TEXELS squares in rows of static_grid_width, 0 slots: none.
	uint32_t static_slots = 0;
	uint32_t static_grid_width = 1;
	uint64_t table_version = 0; // Changes with the table.
	uint64_t configuration = 0; // Changes when the pool has to be made again.
};

// The sun's side of the virtual shadow map: where the clip levels are for this camera and which pages the screen needs.
// No graphics API in here and no scene either (the cull code finds the casters), so that the math can be tested.
class VirtualShadowSun {
public:
	struct Settings {
		real_t max_distance = 100.0; // Farthest view depth that receives shadows.
		real_t resolution_bias = 0.0; // In levels: positive = coarser texels, less memory.
		uint32_t pool_pages = 1024;
		bool depth_16_bits = true;
		real_t depth_margin = 0.15; // Part of a level's depth range that is requested from its neighbors too.
		real_t pancake = 20.0; // Distance towards the light that casters are still drawn from.
		bool depth_marking = true; // Ask the renderer for marks from the depth buffer, and use them.
		bool static_layer = true; // Keep the still casters of pages that also hold moving ones (a part of the pool's size).
	};

	// The pages the screen showed some frames ago, from the depth buffer (stage 5): one bit per page of the level's window,
	// at the page's table index (VirtualShadowPages::get_table_index()), MARK_WORDS per level. Only good while the levels stand
	// where they did when the marks were made, which the key tells.
	struct Marks {
		static constexpr int32_t WORDS_PER_LEVEL = VirtualShadowPages::LEVEL_PAGES * VirtualShadowPages::LEVEL_PAGES / 32;
		const uint32_t *words = nullptr;
		uint32_t level_count = 0;
		uint64_t key = 0;
	};

	struct Camera {
		Transform3D transform;
		real_t tan_half_x = 1.0; // Half extents of the view at depth 1.
		real_t tan_half_y = 1.0;
		real_t pixel_angle = 0.001; // World size of a screen pixel at depth 1.
		real_t z_near = 0.05;
	};

private:
	VirtualShadowPages pages;
	VirtualShadowStaticLayer static_layer;
	Settings settings;
	Basis light_basis;
	bool has_basis = false;
	int32_t level_count = 0;
	real_t texel0 = 0.0;
	real_t level_scale = 0.0;
	uint32_t pool_pages = 0;
	uint64_t configuration = 0;
	real_t z_unit[VirtualShadowPages::MAX_LEVELS];
	int64_t z_index[VirtualShadowPages::MAX_LEVELS];
	real_t depth_lo[VirtualShadowPages::MAX_LEVELS];
	real_t depth_hi[VirtualShadowPages::MAX_LEVELS];
	LocalVector<uint32_t> table;
	uint64_t table_hash = 0;
	uint64_t table_version = 0;
	uint64_t marks_key = 0;
	uint64_t frame = 0;
	VirtualShadowFrame frame_data;

	bool use_marks = false;
	const uint32_t *mark_words = nullptr;
	uint32_t marks_filtered = 0; // Pages of the view that the marks took out this frame.

	void _request_level(int32_t p_level, const Camera &p_camera, const Vector3 &p_camera_light_space);
	bool _is_marked(int32_t p_level, int32_t p_x, int32_t p_y) const;

public:
	// Projects the points on a plane's x/y and gives the pages of the level that the convex hull of the points touches.
	// Public for the tests.
	static void get_pages_touched(const Vector<Vector2> &p_points, real_t p_page_size, LocalVector<Vector2i> &r_pages);
	// The key of marks: the same for the same sun direction and the same placement of the levels (what the shader that makes the
	// marks used), different otherwise.
	static uint64_t make_marks_key(const Basis &p_light_basis, float p_level_scale, uint32_t p_level_count, float p_first_page_size);

	// A new frame: where the levels are for this camera and sun, and the pages the screen needs (resolved: they have a
	// physical page, or none if the pool is full). Without marks (or with marks of other levels) the pages come from the view
	// frustum; with them, only the pages of the frustum that the marks or their neighbors show are asked for.
	void update(uint64_t p_frame, const Basis &p_light_basis, const Camera &p_camera, const Settings &p_settings, const Marks *p_marks = nullptr);
	bool is_using_marks() const { return use_marks; }
	uint32_t get_marks_filtered() const { return marks_filtered; }

	VirtualShadowStaticLayer &get_static_layer() { return static_layer; }
	VirtualShadowPages &get_pages() { return pages; }
	const VirtualShadowPages &get_pages() const { return pages; }
	int32_t get_level_count() const { return level_count; }
	// The depth range of view depth that a level is chosen for (without the margin).
	real_t get_level_depth_begin(int32_t p_level) const { return depth_lo[p_level]; }
	real_t get_level_depth_end(int32_t p_level) const { return depth_hi[p_level]; }
	real_t get_level_scale() const { return level_scale; }
	const Basis &get_light_basis() const { return light_basis; }
	// Light space z of the near plane of the pages of a level, and the length of their depth range.
	real_t get_level_z_top(int32_t p_level) const;
	real_t get_level_zfar(int32_t p_level) const;
	// Changes when the level's depth range moved, so its pages have to be drawn again.
	uint64_t get_level_key(int32_t p_level) const;

	// The pages the screen asked for this frame.
	const LocalVector<VirtualShadowPages::Page> &get_requested_pages() const { return pages.get_requested_pages(); }

	// Builds the frame data after the pages were drawn (mark_rendered()) so that the table has their state.
	const VirtualShadowFrame &finish_frame();
};
