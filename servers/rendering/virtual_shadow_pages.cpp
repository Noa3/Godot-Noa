/**************************************************************************/
/*  virtual_shadow_pages.cpp                                              */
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

#include "virtual_shadow_pages.h"

#include "core/math/math_funcs.h"

static _FORCE_INLINE_ int32_t _floor_to_page(real_t p_value) {
	return int32_t(Math::floor(p_value));
}

void VirtualShadowPages::configure(int32_t p_level_count, real_t p_first_level_size, uint32_t p_pool_pages) {
	level_count = CLAMP(p_level_count, 1, MAX_LEVELS);
	first_level_size = MAX(p_first_level_size, real_t(CMP_EPSILON));
	pool_pages = CLAMP(p_pool_pages, uint32_t(MIN_POOL_PAGES), uint32_t(MAX_POOL_PAGES));
	pool_grid_width = uint32_t(Math::ceil(Math::sqrt(real_t(pool_pages))));

	table.clear();
	table.resize(size_t(MAX_LEVELS) * LEVEL_PAGES * LEVEL_PAGES);
	owners.clear();
	owners.resize(pool_pages);
	free_pages.clear();
	for (int32_t i = int32_t(pool_pages) - 1; i >= 0; i--) {
		free_pages.push_back(i); // The lowest page is taken first.
	}
	for (int32_t i = 0; i < MAX_LEVELS; i++) {
		window_center[i] = Vector2i();
	}
	requested_pages.clear();
	frame = 0;
	stats = Stats();
	stats.pool_pages = pool_pages;
}

Vector2i VirtualShadowPages::get_pool_texel(int32_t p_physical) const {
	ERR_FAIL_COND_V(pool_grid_width == 0, Vector2i());
	const uint32_t page = uint32_t(MAX(p_physical, 0));
	return Vector2i(int32_t(page % pool_grid_width), int32_t(page / pool_grid_width)) * PAGE_TEXELS;
}

real_t VirtualShadowPages::get_level_size(int32_t p_level) const {
	return first_level_size * real_t(uint64_t(1) << CLAMP(p_level, 0, MAX_LEVELS - 1));
}

real_t VirtualShadowPages::get_texel_size(int32_t p_level) const {
	return get_level_size(p_level) / real_t(LEVEL_TEXELS);
}

real_t VirtualShadowPages::get_page_size(int32_t p_level) const {
	return get_level_size(p_level) / real_t(LEVEL_PAGES);
}

int32_t VirtualShadowPages::select_level(real_t p_footprint, real_t p_bias) const {
	if (level_count <= 0) {
		return 0;
	}
	const real_t finest_texel = get_texel_size(0);
	if (!(p_footprint > 0.0)) {
		return CLAMP(int32_t(Math::round(p_bias)), 0, level_count - 1);
	}
	const real_t level = Math::log(p_footprint / finest_texel) / Math::log(real_t(2.0)) + p_bias;
	return CLAMP(int32_t(Math::round(level)), 0, level_count - 1);
}

uint32_t VirtualShadowPages::pages_for_budget(uint64_t p_budget_bytes, uint32_t p_bytes_per_texel) {
	const uint64_t page_bytes = uint64_t(PAGE_TEXELS) * PAGE_TEXELS * MAX(p_bytes_per_texel, uint32_t(1));
	return uint32_t(CLAMP(p_budget_bytes / page_bytes, uint64_t(MIN_POOL_PAGES), uint64_t(MAX_POOL_PAGES)));
}

Vector2i VirtualShadowPages::get_page_coord(int32_t p_level, const Vector2 &p_position) const {
	const real_t page_size = get_page_size(p_level);
	return Vector2i(_floor_to_page(p_position.x / page_size), _floor_to_page(p_position.y / page_size));
}

Vector2 VirtualShadowPages::get_page_origin(int32_t p_level, int32_t p_x, int32_t p_y) const {
	const real_t page_size = get_page_size(p_level);
	return Vector2(real_t(p_x), real_t(p_y)) * page_size;
}

bool VirtualShadowPages::is_in_window(int32_t p_level, int32_t p_x, int32_t p_y) const {
	if (p_level < 0 || p_level >= level_count) {
		return false;
	}
	// LEVEL_PAGES pages: from center - LEVEL_PAGES / 2 up to (not including) center + LEVEL_PAGES / 2.
	const int32_t dx = p_x - window_center[p_level].x + LEVEL_PAGES / 2;
	const int32_t dy = p_y - window_center[p_level].y + LEVEL_PAGES / 2;
	return dx >= 0 && dx < LEVEL_PAGES && dy >= 0 && dy < LEVEL_PAGES;
}

void VirtualShadowPages::begin_frame(uint64_t p_frame, const Vector2 &p_camera) {
	ERR_FAIL_COND_MSG(p_frame <= frame, "VirtualShadowPages: the frame number has to grow.");
	frame = p_frame;
	requested_pages.clear();
	stats.requested = 0;
	stats.allocated_now = 0;
	stats.evicted = 0;
	stats.failed = 0;
	for (int32_t level = 0; level < level_count; level++) {
		window_center[level] = get_page_coord(level, p_camera);
	}
}

uint64_t VirtualShadowPages::_page_key(int32_t p_level, int32_t p_x, int32_t p_y) {
	return (uint64_t(p_level) << 56) | (uint64_t(uint32_t(p_x) & 0x0FFFFFFF) << 28) | uint64_t(uint32_t(p_y) & 0x0FFFFFFF);
}

bool VirtualShadowPages::request(int32_t p_level, int32_t p_x, int32_t p_y) {
	if (!is_in_window(p_level, p_x, p_y)) {
		return false;
	}
	Entry &entry = table[_index(p_level, p_x, p_y)];
	Page page;
	page.level = p_level;
	page.x = p_x;
	page.y = p_y;
	if ((entry.flags & FLAG_ALLOCATED) && entry.x == p_x && entry.y == p_y) {
		if (entry.requested_frame != frame) {
			entry.requested_frame = frame;
			page.physical = entry.physical;
			requested_pages.push_back(page);
			stats.requested++;
		}
		return true;
	}
	// A place that holds another page (or none) is only changed in resolve(), where the pages compete for memory.
	const uint64_t key = _page_key(p_level, p_x, p_y);
	if (!pending.has(key)) {
		pending.insert(key);
		requested_pages.push_back(page);
		stats.requested++;
	}
	return true;
}

void VirtualShadowPages::_release(Entry &r_entry) {
	if (r_entry.flags & FLAG_ALLOCATED) {
		owners[r_entry.physical].entry = -1;
		free_pages.push_back(r_entry.physical);
		stats.resident--;
	}
	r_entry.physical = INVALID_PAGE;
	r_entry.flags = 0;
}

int32_t VirtualShadowPages::_take_physical() {
	if (free_pages.is_empty()) {
		return INVALID_PAGE;
	}
	const int32_t physical = free_pages[free_pages.size() - 1];
	free_pages.remove_at(free_pages.size() - 1);
	stats.resident++;
	return physical;
}

void VirtualShadowPages::resolve() {
	LocalVector<Page> missing;
	for (const Page &page : requested_pages) {
		if (page.physical == INVALID_PAGE) {
			missing.push_back(page);
		}
	}
	pending.clear();
	if (missing.is_empty()) {
		return;
	}
	// Coarse levels first: they cover the most pixels per page, and a finer page that gets nothing falls back to them.
	// Inside a level by position, so the result does not depend on the order the pixels asked in.
	struct CoarseFirst {
		bool operator()(const Page &p_a, const Page &p_b) const {
			if (p_a.level != p_b.level) {
				return p_a.level > p_b.level;
			}
			return p_a.y != p_b.y ? p_a.y < p_b.y : p_a.x < p_b.x;
		}
	};
	missing.sort_custom<CoarseFirst>();

	// Pages that are not needed this frame give up their memory when the free pages are not enough, the oldest first.
	LocalVector<int32_t> evictable;
	if (missing.size() > free_pages.size()) {
		struct Candidate {
			uint64_t frame;
			int32_t physical;
		};
		LocalVector<Candidate> candidates;
		for (uint32_t physical = 0; physical < pool_pages; physical++) {
			const int32_t entry_index = owners[physical].entry;
			if (entry_index >= 0 && table[entry_index].requested_frame != frame) {
				candidates.push_back({ table[entry_index].requested_frame, int32_t(physical) });
			}
		}
		struct OldestFirst {
			bool operator()(const Candidate &p_a, const Candidate &p_b) const { return p_a.frame != p_b.frame ? p_a.frame < p_b.frame : p_a.physical < p_b.physical; }
		};
		candidates.sort_custom<OldestFirst>();
		const uint32_t shortage = missing.size() - free_pages.size();
		for (uint32_t i = 0; i < candidates.size() && i < shortage; i++) {
			evictable.push_back(candidates[i].physical);
		}
	}

	uint32_t next_evictable = 0;
	for (const Page &page : missing) {
		const int32_t entry_index = _index(page.level, page.x, page.y);
		Entry &entry = table[entry_index];
		// The place may hold an older page (from before the window moved). Only a page that is not needed can be there,
		// because two pages of one window never share a place.
		_release(entry);

		int32_t physical = _take_physical();
		while (physical == INVALID_PAGE && next_evictable < evictable.size()) {
			const int32_t victim = evictable[next_evictable++];
			if (owners[victim].entry >= 0) {
				_release(table[owners[victim].entry]);
				stats.evicted++;
				physical = _take_physical();
			}
		}
		if (physical == INVALID_PAGE) {
			stats.failed++;
			continue;
		}
		entry.x = page.x;
		entry.y = page.y;
		entry.physical = physical;
		entry.flags = FLAG_ALLOCATED; // The content is not valid yet.
		entry.requested_frame = frame;
		owners[physical].entry = entry_index;
		stats.allocated_now++;
	}
}

int32_t VirtualShadowPages::get_physical(int32_t p_level, int32_t p_x, int32_t p_y) const {
	if (p_level < 0 || p_level >= level_count) {
		return INVALID_PAGE;
	}
	const Entry &entry = table[_index(p_level, p_x, p_y)];
	return (entry.flags & FLAG_ALLOCATED) && entry.x == p_x && entry.y == p_y ? entry.physical : INVALID_PAGE;
}

bool VirtualShadowPages::is_valid(int32_t p_level, int32_t p_x, int32_t p_y) const {
	return get_physical(p_level, p_x, p_y) != INVALID_PAGE && (table[_index(p_level, p_x, p_y)].flags & FLAG_VALID);
}

void VirtualShadowPages::get_pages_to_render(uint32_t p_max, LocalVector<Page> &r_pages) const {
	r_pages.clear();
	for (const Page &page : requested_pages) {
		const int32_t physical = get_physical(page.level, page.x, page.y);
		if (physical == INVALID_PAGE || (table[_index(page.level, page.x, page.y)].flags & FLAG_VALID)) {
			continue;
		}
		Page to_render = page;
		to_render.physical = physical;
		r_pages.push_back(to_render);
	}
	struct CoarseFirst {
		bool operator()(const Page &p_a, const Page &p_b) const {
			if (p_a.level != p_b.level) {
				return p_a.level > p_b.level;
			}
			return p_a.y != p_b.y ? p_a.y < p_b.y : p_a.x < p_b.x;
		}
	};
	r_pages.sort_custom<CoarseFirst>();
	if (r_pages.size() > p_max) {
		r_pages.resize(p_max);
	}
}

void VirtualShadowPages::mark_rendered(const Page &p_page, uint64_t p_content_key) {
	if (get_physical(p_page.level, p_page.x, p_page.y) != INVALID_PAGE) {
		Entry &entry = table[_index(p_page.level, p_page.x, p_page.y)];
		entry.flags |= FLAG_VALID;
		entry.content_key = p_content_key;
	}
}

bool VirtualShadowPages::is_current(int32_t p_level, int32_t p_x, int32_t p_y, uint64_t p_content_key) const {
	return is_valid(p_level, p_x, p_y) && table[_index(p_level, p_x, p_y)].content_key == p_content_key;
}

void VirtualShadowPages::invalidate_page(int32_t p_level, int32_t p_x, int32_t p_y) {
	if (get_physical(p_level, p_x, p_y) != INVALID_PAGE) {
		table[_index(p_level, p_x, p_y)].flags &= ~FLAG_VALID;
	}
}

void VirtualShadowPages::invalidate(const Vector2 &p_min, const Vector2 &p_max, int32_t p_first_level, int32_t p_last_level) {
	for (int32_t level = MAX(p_first_level, 0); level <= MIN(p_last_level, level_count - 1); level++) {
		const Vector2i from = get_page_coord(level, p_min);
		const Vector2i to = get_page_coord(level, p_max);
		// Only pages inside the window can exist, so a huge rectangle costs no more than the whole level.
		const int32_t x0 = MAX(from.x, window_center[level].x - LEVEL_PAGES / 2);
		const int32_t y0 = MAX(from.y, window_center[level].y - LEVEL_PAGES / 2);
		const int32_t x1 = MIN(to.x, window_center[level].x + LEVEL_PAGES / 2 - 1);
		const int32_t y1 = MIN(to.y, window_center[level].y + LEVEL_PAGES / 2 - 1);
		for (int32_t y = y0; y <= y1; y++) {
			for (int32_t x = x0; x <= x1; x++) {
				Entry &entry = table[_index(level, x, y)];
				if ((entry.flags & FLAG_ALLOCATED) && entry.x == x && entry.y == y) {
					entry.flags &= ~FLAG_VALID;
				}
			}
		}
	}
}

void VirtualShadowPages::invalidate_all() {
	for (Entry &entry : table) {
		entry.flags &= ~FLAG_VALID;
	}
}

void VirtualShadowPages::pack_entry(int32_t p_level, int32_t p_index_in_level, uint32_t r_entry[2]) const {
	r_entry[0] = 0;
	r_entry[1] = 0;
	if (p_level < 0 || p_level >= MAX_LEVELS || p_index_in_level < 0 || p_index_in_level >= LEVEL_PAGES * LEVEL_PAGES) {
		return;
	}
	const Entry &entry = table[p_level * LEVEL_PAGES * LEVEL_PAGES + p_index_in_level];
	if (!(entry.flags & FLAG_ALLOCATED)) {
		return;
	}
	r_entry[0] = uint32_t(entry.physical) | (1u << 30) | ((entry.flags & FLAG_VALID) ? (1u << 31) : 0u);
	r_entry[1] = pack_page_coords(entry.x, entry.y);
}
