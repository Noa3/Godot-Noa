/**************************************************************************/
/*  virtual_shadow_pages.h                                                */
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

#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"

// Godot-Noa: the bookkeeping of a virtual shadow map (design: docs/godot-noa/VIRTUAL_SHADOW_MAPS.md), without any
// graphics API, so that it can be tested and so that the renderer only has to follow its decisions.
//
// A virtual shadow map is a stack of clip levels around a point (the camera), seen from the light: level L is a square
// of side `first_level_size * 2^L` in the light's own x/y axes, cut into LEVEL_PAGES x LEVEL_PAGES pages of PAGE_TEXELS x
// PAGE_TEXELS texels (so every level has the same number of texels, and a texel doubles in size from one level to the
// next). Only the pages that pixels on the screen ask for have memory: a fixed pool of physical pages. Pages are
// addressed by absolute page coordinates (floor(position / page size), the grid is aligned to the light's origin and the
// levels share the alignment, so a page of level L+1 is the same square as 2 x 2 pages of level L). A page table with
// wrap-around (toroidal) addressing holds LEVEL_PAGES x LEVEL_PAGES entries per level, so when the window of a level
// follows the camera by whole pages, the pages that stay inside keep their place and their content.
//
// One frame: begin_frame(), then request() for every page a pixel needs (the renderer does it from the depth buffer or
// from the view frustum), resolve() to give the requested pages memory (coarse levels first, the least recently needed
// pages make room), get_pages_to_render() for what has to be drawn (and mark_rendered() when it was), invalidate() for
// pages whose casters changed. The GPU sees the table through pack_entry().
class VirtualShadowPages {
public:
	static constexpr int32_t PAGE_TEXELS = 128;
	static constexpr int32_t LEVEL_PAGES = 64; // Per side, a power of two.
	static constexpr int32_t LEVEL_TEXELS = PAGE_TEXELS * LEVEL_PAGES;
	static constexpr int32_t MAX_LEVELS = 16;
	static constexpr int32_t MAX_POOL_PAGES = 16384;
	static constexpr int32_t MIN_POOL_PAGES = 64;
	static constexpr int32_t INVALID_PAGE = -1;

	enum Flags : uint8_t {
		FLAG_ALLOCATED = 1, // Has a physical page.
		FLAG_VALID = 2, // The physical page holds the depth of the casters as they are now.
	};

	struct Page {
		int32_t level = 0;
		int32_t x = 0; // Absolute page coordinates in the level.
		int32_t y = 0;
		int32_t physical = INVALID_PAGE;
	};

	struct Stats {
		uint32_t requested = 0; // Different pages asked for this frame.
		uint32_t allocated_now = 0; // Given a physical page by this frame's resolve().
		uint32_t evicted = 0; // Physical pages taken from pages that were not needed.
		uint32_t failed = 0; // Requested pages that got nothing (the pool is full of pages that are needed).
		uint32_t resident = 0; // Physical pages in use.
		uint32_t pool_pages = 0;
	};

private:
	struct Entry {
		int32_t x = 0;
		int32_t y = 0;
		int32_t physical = INVALID_PAGE;
		uint8_t flags = 0;
		uint64_t requested_frame = 0; // Last frame this page was asked for (frame numbers start at 1).
		uint64_t content_key = 0; // What the page was drawn from (see mark_rendered()).
	};

	// The table entry that holds a physical page, -1: the physical page is free.
	struct Owner {
		int32_t entry = -1;
	};

	int32_t level_count = 0;
	real_t first_level_size = 1.0;
	uint32_t pool_pages = 0;
	uint32_t pool_grid_width = 0;

	LocalVector<Entry> table; // MAX_LEVELS * LEVEL_PAGES * LEVEL_PAGES
	Vector2i window_center[MAX_LEVELS];
	LocalVector<Owner> owners; // One per physical page.
	LocalVector<int32_t> free_pages;
	uint64_t frame = 0;
	Stats stats;

	static _FORCE_INLINE_ int32_t _wrap(int32_t p_page) { return p_page & (LEVEL_PAGES - 1); }
	_FORCE_INLINE_ int32_t _index(int32_t p_level, int32_t p_x, int32_t p_y) const { return (p_level * LEVEL_PAGES + _wrap(p_y)) * LEVEL_PAGES + _wrap(p_x); }
	LocalVector<Page> requested_pages; // This frame, without duplicates.
	HashSet<uint64_t> pending; // Pages asked for this frame that have no memory yet.
	void _release(Entry &r_entry);
	int32_t _take_physical();
	static uint64_t _page_key(int32_t p_level, int32_t p_x, int32_t p_y);

public:
	// Starts again: p_level_count clip levels (1 to MAX_LEVELS) of which the first has the side p_first_level_size
	// (world units), and a pool of p_pool_pages physical pages (MIN_POOL_PAGES to MAX_POOL_PAGES). Forgets all pages.
	void configure(int32_t p_level_count, real_t p_first_level_size, uint32_t p_pool_pages);

	int32_t get_level_count() const { return level_count; }
	uint32_t get_pool_pages() const { return pool_pages; }
	// The pool is one texture with pages in rows: this many pages per row, and the texel of a page's corner.
	uint32_t get_pool_grid_width() const { return pool_grid_width; }
	Vector2i get_pool_texel(int32_t p_physical) const;

	real_t get_level_size(int32_t p_level) const; // Side of the level's square.
	real_t get_texel_size(int32_t p_level) const;
	real_t get_page_size(int32_t p_level) const; // World size of one page.

	// The level whose texels are closest (in log scale) to p_footprint, the world size of a screen pixel where the
	// shadow is received. p_bias in levels: positive = coarser (cheaper), negative = finer. Clamped to the levels.
	int32_t select_level(real_t p_footprint, real_t p_bias = 0.0) const;
	// The pool size that fits a byte budget for p_bytes_per_texel (2 for 16 bit depth, 4 for 32 bit), clamped.
	static uint32_t pages_for_budget(uint64_t p_budget_bytes, uint32_t p_bytes_per_texel);

	// Absolute page coordinates of a point (light's x/y) in a level.
	Vector2i get_page_coord(int32_t p_level, const Vector2 &p_position) const;
	// World rectangle of a page: its minimum corner (the size is get_page_size()).
	Vector2 get_page_origin(int32_t p_level, int32_t p_x, int32_t p_y) const;
	// A level's window is the LEVEL_PAGES x LEVEL_PAGES pages around the camera; pages outside it cannot be addressed.
	bool is_in_window(int32_t p_level, int32_t p_x, int32_t p_y) const;

	// A new frame (p_frame must grow). The windows move by whole pages to follow the camera (light's x/y).
	void begin_frame(uint64_t p_frame, const Vector2 &p_camera);
	// Asks for a page for this frame. False if it is outside the level's window.
	bool request(int32_t p_level, int32_t p_x, int32_t p_y);
	// Gives the requested pages their memory. Coarse levels first, because they cover the most pixels per page and
	// every finer page that gets nothing can fall back to them.
	void resolve();

	// The physical page of a page that has one, whether or not its content is valid; INVALID_PAGE otherwise.
	int32_t get_physical(int32_t p_level, int32_t p_x, int32_t p_y) const;
	bool is_valid(int32_t p_level, int32_t p_x, int32_t p_y) const;

	// The pages that were requested this frame, have memory and no valid content, at most p_max, coarse levels first.
	void get_pages_to_render(uint32_t p_max, LocalVector<Page> &r_pages) const;
	// p_content_key identifies what the page was drawn from (the casters in it); the renderer compares it with the
	// key of the casters now to find pages whose casters changed (is_current()).
	void mark_rendered(const Page &p_page, uint64_t p_content_key = 0);
	// True if the page has valid content that was drawn from p_content_key.
	bool is_current(int32_t p_level, int32_t p_x, int32_t p_y, uint64_t p_content_key) const;
	// Throws away the content of one page, it is drawn again by the next get_pages_to_render().
	void invalidate_page(int32_t p_level, int32_t p_x, int32_t p_y);

	// The casters in a rectangle of the light's x/y (world units) changed: the pages it touches have to be drawn again.
	// p_first_level / p_last_level limit the levels (a caster that is smaller than a texel of a coarse level still
	// changes that level, so normally all levels are given).
	void invalidate(const Vector2 &p_min, const Vector2 &p_max, int32_t p_first_level = 0, int32_t p_last_level = MAX_LEVELS - 1);
	void invalidate_all();

	// The table entry the shader reads: x = physical page | VALID (bit 31) | ALLOCATED (bit 30), y = page x and y,
	// 16 bits each (low bits of the absolute coordinates, to tell the page from another one that shares its place).
	void pack_entry(int32_t p_level, int32_t p_index_in_level, uint32_t r_entry[2]) const;
	static uint32_t pack_page_coords(int32_t p_x, int32_t p_y) { return uint32_t(p_x & 0xFFFF) | (uint32_t(p_y & 0xFFFF) << 16); }
	// Index of a page's entry in the level (what the shader computes with `& (LEVEL_PAGES - 1)`).
	static int32_t get_table_index(int32_t p_x, int32_t p_y) { return _wrap(p_y) * LEVEL_PAGES + _wrap(p_x); }

	const Stats &get_stats() const { return stats; }
	// The pages asked for since begin_frame(), each once.
	const LocalVector<Page> &get_requested_pages() const { return requested_pages; }
};
