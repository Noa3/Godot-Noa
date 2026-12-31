/**************************************************************************/
/*  test_virtual_shadow_pages.cpp                                         */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_virtual_shadow_pages)

#include "servers/rendering/virtual_shadow_pages.h"

namespace TestVirtualShadowPages {

static VirtualShadowPages make_pages(uint32_t p_pool_pages = 256) {
	VirtualShadowPages pages;
	pages.configure(6, 8.0, p_pool_pages); // Level 0 is 8 m wide (a texel of 8 / 8192 m).
	return pages;
}

TEST_CASE("[VirtualShadowPages] Levels double in size and keep their texel count") {
	VirtualShadowPages pages = make_pages();
	CHECK(pages.get_level_size(0) == doctest::Approx(8.0));
	CHECK(pages.get_level_size(3) == doctest::Approx(64.0));
	CHECK(pages.get_texel_size(0) == doctest::Approx(8.0 / 8192.0));
	CHECK(pages.get_texel_size(2) == doctest::Approx(32.0 / 8192.0));
	CHECK(pages.get_page_size(1) == doctest::Approx(16.0 / 64.0));
	// A page is PAGE_TEXELS texels wide.
	CHECK(pages.get_page_size(4) == doctest::Approx(pages.get_texel_size(4) * 128.0));
}

TEST_CASE("[VirtualShadowPages] The level follows the size of a pixel") {
	VirtualShadowPages pages = make_pages();
	const real_t texel0 = pages.get_texel_size(0);
	CHECK(pages.select_level(texel0) == 0);
	CHECK(pages.select_level(texel0 * 2.0) == 1);
	CHECK(pages.select_level(texel0 * 8.0) == 3);
	// In between: the closer one in log scale (1.3 is closer to 1 than to 2, 1.6 closer to 2).
	CHECK(pages.select_level(texel0 * 1.3) == 0);
	CHECK(pages.select_level(texel0 * 1.6) == 1);
	// Out of range is clamped, never negative or past the last level.
	CHECK(pages.select_level(texel0 * 0.01) == 0);
	CHECK(pages.select_level(texel0 * 1e9) == 5);
	CHECK(pages.select_level(0.0) == 0);
	// The bias makes it coarser or finer.
	CHECK(pages.select_level(texel0 * 4.0, 1.0) == 3);
	CHECK(pages.select_level(texel0 * 4.0, -1.0) == 1);
	// Never goes finer when the pixel gets bigger.
	int32_t last = 0;
	for (int i = 0; i < 400; i++) {
		const int32_t level = pages.select_level(texel0 * Math::pow(real_t(1.02), real_t(i)));
		CHECK(level >= last);
		last = level;
	}
}

TEST_CASE("[VirtualShadowPages] Page coordinates floor, also below zero") {
	VirtualShadowPages pages = make_pages();
	const real_t page = pages.get_page_size(0);
	CHECK(pages.get_page_coord(0, Vector2(0.5 * page, 0.5 * page)) == Vector2i(0, 0));
	CHECK(pages.get_page_coord(0, Vector2(1.5 * page, 2.5 * page)) == Vector2i(1, 2));
	CHECK(pages.get_page_coord(0, Vector2(-0.5 * page, -1.5 * page)) == Vector2i(-1, -2));
	CHECK(pages.get_page_coord(0, Vector2(-1.0 * page, 0.0)) == Vector2i(-1, 0));
	// A page of the next level is the same square as 2 x 2 pages of this one.
	const Vector2 p(3.3, -7.9);
	const Vector2i c0 = pages.get_page_coord(0, p);
	const Vector2i c1 = pages.get_page_coord(1, p);
	CHECK(c1.x == Math::floor(real_t(c0.x) / 2.0));
	CHECK(c1.y == Math::floor(real_t(c0.y) / 2.0));
	const Vector2 origin = pages.get_page_origin(0, c0.x, c0.y);
	CHECK(origin.x <= p.x);
	CHECK(origin.x + page > p.x);
}

TEST_CASE("[VirtualShadowPages] The window is the 64 x 64 pages around the camera") {
	VirtualShadowPages pages = make_pages();
	pages.begin_frame(1, Vector2(0.0, 0.0));
	const Vector2i c = pages.get_page_coord(0, Vector2());
	CHECK(pages.is_in_window(0, c.x, c.y));
	CHECK(pages.is_in_window(0, c.x - 32, c.y - 32));
	CHECK(pages.is_in_window(0, c.x + 31, c.y + 31));
	CHECK_FALSE(pages.is_in_window(0, c.x + 32, c.y));
	CHECK_FALSE(pages.is_in_window(0, c.x, c.y - 33));
	CHECK_FALSE(pages.is_in_window(6, 0, 0)); // No such level.
	CHECK_FALSE(pages.request(0, c.x + 40, c.y));
	CHECK(pages.request(0, c.x + 5, c.y));
}

TEST_CASE("[VirtualShadowPages] Requested pages get memory, asking twice costs nothing") {
	VirtualShadowPages pages = make_pages();
	pages.begin_frame(1, Vector2());
	for (int i = 0; i < 10; i++) {
		CHECK(pages.request(0, i, 0));
		CHECK(pages.request(0, i, 0)); // Every pixel of a page asks.
	}
	CHECK(pages.get_stats().requested == 10);
	pages.resolve();
	CHECK(pages.get_stats().allocated_now == 10);
	CHECK(pages.get_stats().resident == 10);
	CHECK(pages.get_stats().failed == 0);
	// Different physical pages, all inside the pool.
	HashSet<int32_t> used;
	for (int i = 0; i < 10; i++) {
		const int32_t physical = pages.get_physical(0, i, 0);
		CHECK(physical >= 0);
		CHECK(physical < 256);
		CHECK_FALSE(used.has(physical));
		used.insert(physical);
	}
	CHECK(pages.get_physical(0, 11, 0) == VirtualShadowPages::INVALID_PAGE);
	// The content is not valid until it was drawn.
	CHECK_FALSE(pages.is_valid(0, 3, 0));
}

TEST_CASE("[VirtualShadowPages] Pages are drawn coarse first, kept until changed, and drawn again after invalidate") {
	VirtualShadowPages pages = make_pages();
	pages.begin_frame(1, Vector2());
	pages.request(0, 0, 0);
	pages.request(0, 1, 0);
	pages.request(3, 0, 0);
	pages.request(2, 0, 0);
	pages.resolve();

	LocalVector<VirtualShadowPages::Page> todo;
	pages.get_pages_to_render(100, todo);
	REQUIRE(todo.size() == 4);
	CHECK(todo[0].level == 3);
	CHECK(todo[1].level == 2);
	CHECK(todo[2].level == 0);
	CHECK(todo[3].level == 0);
	for (const VirtualShadowPages::Page &page : todo) {
		CHECK(page.physical == pages.get_physical(page.level, page.x, page.y));
	}

	// A budget per frame: the rest waits.
	pages.get_pages_to_render(2, todo);
	CHECK(todo.size() == 2);
	CHECK(todo[0].level == 3);
	pages.mark_rendered(todo[0]);
	pages.mark_rendered(todo[1]);

	pages.get_pages_to_render(100, todo);
	CHECK(todo.size() == 2);
	for (const VirtualShadowPages::Page &page : todo) {
		pages.mark_rendered(page);
	}
	CHECK(pages.is_valid(0, 0, 0));

	// Next frame: the same pages are asked for, nothing is drawn.
	pages.begin_frame(2, Vector2());
	pages.request(0, 0, 0);
	pages.request(0, 1, 0);
	pages.request(3, 0, 0);
	pages.request(2, 0, 0);
	pages.resolve();
	CHECK(pages.get_stats().allocated_now == 0);
	pages.get_pages_to_render(100, todo);
	CHECK(todo.size() == 0);

	// Something moved inside page (0, 1, 0) of level 0 only. Its level 0 neighbor keeps its content.
	const Vector2 inside = pages.get_page_origin(0, 1, 0) + Vector2(0.01, 0.01);
	pages.invalidate(inside, inside + Vector2(0.02, 0.02), 0, 0);
	CHECK(pages.is_valid(0, 0, 0));
	CHECK_FALSE(pages.is_valid(0, 1, 0));
	pages.get_pages_to_render(100, todo);
	REQUIRE(todo.size() == 1);
	CHECK(todo[0].x == 1);
	CHECK(todo[0].level == 0);
	// All levels: the pages of the other levels that contain the point change too.
	pages.mark_rendered(todo[0]);
	pages.invalidate(Vector2(0.0, 0.0), Vector2(0.001, 0.001));
	CHECK_FALSE(pages.is_valid(0, 0, 0));
	CHECK_FALSE(pages.is_valid(2, 0, 0));
	CHECK_FALSE(pages.is_valid(3, 0, 0));
	CHECK(pages.is_valid(0, 1, 0)); // Not near the point.

	pages.invalidate_all();
	CHECK_FALSE(pages.is_valid(0, 1, 0));
}

TEST_CASE("[VirtualShadowPages] Moving the window by whole pages keeps the pages that stay") {
	VirtualShadowPages pages = make_pages();
	const real_t page = pages.get_page_size(0);
	pages.begin_frame(1, Vector2());
	pages.request(0, 0, 0);
	pages.request(0, 20, 5);
	pages.resolve();
	LocalVector<VirtualShadowPages::Page> todo;
	pages.get_pages_to_render(100, todo);
	for (const VirtualShadowPages::Page &p : todo) {
		pages.mark_rendered(p);
	}
	const int32_t physical = pages.get_physical(0, 20, 5);

	// The camera walks 10 pages to the right: page (20, 5) is still in the window with the same memory and content.
	pages.begin_frame(2, Vector2(10.5 * page, 0.0));
	CHECK(pages.request(0, 20, 5));
	pages.resolve();
	CHECK(pages.get_stats().allocated_now == 0);
	CHECK(pages.get_physical(0, 20, 5) == physical);
	CHECK(pages.is_valid(0, 20, 5));

	// Far to the right: the window now covers the places the old pages used (same table index, new page).
	const int32_t new_x = 20 + 64;
	pages.begin_frame(3, Vector2((new_x + 0.5) * page, 0.0));
	CHECK_FALSE(pages.request(0, 20, 5)); // Left the window.
	CHECK(pages.request(0, new_x, 5));
	pages.resolve();
	CHECK(pages.get_physical(0, new_x, 5) >= 0);
	CHECK(pages.get_physical(0, 20, 5) == VirtualShadowPages::INVALID_PAGE); // The place belongs to the new page now.
	CHECK_FALSE(pages.is_valid(0, new_x, 5));
	// The old page's memory was freed for the new one: nothing leaked.
	CHECK(pages.get_stats().resident == 2); // The new page and the page at (0, 0), which is still in the pool.
}

TEST_CASE("[VirtualShadowPages] A full pool gives up the oldest unneeded pages and never a needed one") {
	VirtualShadowPages pages;
	pages.configure(2, 8.0, VirtualShadowPages::MIN_POOL_PAGES); // 64 pages.
	const int32_t pool = VirtualShadowPages::MIN_POOL_PAGES;

	// Frame 1: fill the pool with pages (0..pool-1, 0).
	pages.begin_frame(1, Vector2());
	for (int32_t i = 0; i < pool / 2; i++) {
		pages.request(0, i, 0);
	}
	pages.resolve();
	// Frame 2: the other half.
	pages.begin_frame(2, Vector2());
	for (int32_t i = pool / 2; i < pool; i++) {
		pages.request(0, i - pool / 2, 1);
	}
	pages.resolve();
	CHECK(pages.get_stats().resident == uint32_t(pool));
	CHECK(pages.get_stats().evicted == 0);

	// Frame 3: 10 new pages, and 5 of frame 1's pages are asked for again (so they are the newest).
	pages.begin_frame(3, Vector2());
	for (int32_t i = 0; i < 5; i++) {
		pages.request(0, i, 0);
	}
	for (int32_t i = 0; i < 10; i++) {
		pages.request(1, i, 0);
	}
	pages.resolve();
	CHECK(pages.get_stats().failed == 0);
	CHECK(pages.get_stats().evicted == 10);
	CHECK(pages.get_stats().resident == uint32_t(pool));
	// The asked for pages survived; the victims are the oldest: frame 1's other pages (5..14), not frame 2's.
	for (int32_t i = 0; i < 5; i++) {
		CHECK(pages.get_physical(0, i, 0) >= 0);
	}
	for (int32_t i = 5; i < 15; i++) {
		CHECK(pages.get_physical(0, i, 0) == VirtualShadowPages::INVALID_PAGE);
	}
	for (int32_t i = 15; i < pool / 2; i++) {
		CHECK(pages.get_physical(0, i, 0) >= 0);
	}
	for (int32_t i = 0; i < pool / 2; i++) {
		CHECK(pages.get_physical(0, i, 1) >= 0);
	}

	// Frame 4: more is needed than the pool holds. Everything needed this frame keeps its page, the rest fails.
	pages.begin_frame(4, Vector2());
	for (int32_t i = 0; i < pool; i++) {
		pages.request(0, i % 32, 2 + i / 32); // 64 pages on rows 2 and 3 (not asked for before).
	}
	for (int32_t i = 0; i < 4; i++) {
		pages.request(1, i, 0);
	}
	pages.resolve();
	// Coarse levels first: the four level 1 pages (already there) are safe, level 0 gets the rest.
	for (int32_t i = 0; i < 4; i++) {
		CHECK(pages.get_physical(1, i, 0) >= 0);
	}
	CHECK(pages.get_stats().resident == uint32_t(pool));
	CHECK(pages.get_stats().failed == 4);

	// Requests that exceed the pool do not corrupt the bookkeeping: all the physical pages are different.
	HashSet<int32_t> used;
	for (int32_t row = 2; row < 4; row++) {
		for (int32_t x = 0; x < 32; x++) {
			const int32_t physical = pages.get_physical(0, x, row);
			if (physical != VirtualShadowPages::INVALID_PAGE) {
				CHECK_FALSE(used.has(physical));
				used.insert(physical);
			}
		}
	}
	for (int32_t i = 0; i < 4; i++) {
		const int32_t physical = pages.get_physical(1, i, 0);
		CHECK_FALSE(used.has(physical));
		used.insert(physical);
	}
	CHECK(used.size() == uint32_t(pool));
}

TEST_CASE("[VirtualShadowPages] The pool follows the memory budget and is laid out in rows") {
	// 128 x 128 texels at 2 bytes = 32 KB, at 4 bytes = 64 KB.
	CHECK(VirtualShadowPages::pages_for_budget(32ull * 1024 * 1024, 2) == 1024);
	CHECK(VirtualShadowPages::pages_for_budget(32ull * 1024 * 1024, 4) == 512);
	CHECK(VirtualShadowPages::pages_for_budget(256ull * 1024 * 1024, 4) == 4096);
	// Never below the smallest or above the largest pool.
	CHECK(VirtualShadowPages::pages_for_budget(0, 2) == uint32_t(VirtualShadowPages::MIN_POOL_PAGES));
	CHECK(VirtualShadowPages::pages_for_budget(1ull << 40, 2) == uint32_t(VirtualShadowPages::MAX_POOL_PAGES));

	VirtualShadowPages pages;
	pages.configure(4, 8.0, 100);
	CHECK(pages.get_pool_grid_width() == 10);
	CHECK(pages.get_pool_texel(0) == Vector2i(0, 0));
	CHECK(pages.get_pool_texel(1) == Vector2i(128, 0));
	CHECK(pages.get_pool_texel(10) == Vector2i(0, 128));
	CHECK(pages.get_pool_texel(99) == Vector2i(9 * 128, 9 * 128));
	// The biggest pool fits a texture of at most 16384 x 16384.
	pages.configure(4, 8.0, VirtualShadowPages::MAX_POOL_PAGES);
	CHECK(pages.get_pool_grid_width() * VirtualShadowPages::PAGE_TEXELS == 16384);
}

TEST_CASE("[VirtualShadowPages] The table entry for the shader") {
	VirtualShadowPages pages = make_pages();
	pages.begin_frame(1, Vector2());
	pages.request(2, -3, 5);
	pages.resolve();
	const int32_t index = VirtualShadowPages::get_table_index(-3, 5);
	CHECK(index == 5 * 64 + 61); // -3 wraps to 61.

	uint32_t entry[2];
	pages.pack_entry(2, index, entry);
	const int32_t physical = pages.get_physical(2, -3, 5);
	CHECK((entry[0] & 0x3FFFFFFF) == uint32_t(physical));
	CHECK((entry[0] & (1u << 30)) != 0); // Has memory.
	CHECK((entry[0] & (1u << 31)) == 0); // But no content yet.
	CHECK(entry[1] == VirtualShadowPages::pack_page_coords(-3, 5));

	LocalVector<VirtualShadowPages::Page> todo;
	pages.get_pages_to_render(10, todo);
	REQUIRE(todo.size() == 1);
	pages.mark_rendered(todo[0]);
	pages.pack_entry(2, index, entry);
	CHECK((entry[0] & (1u << 31)) != 0);

	// A place without a page, and places outside the table, are all zero.
	pages.pack_entry(2, index + 1, entry);
	CHECK(entry[0] == 0);
	CHECK(entry[1] == 0);
	pages.pack_entry(99, 0, entry);
	CHECK(entry[0] == 0);
	// Two pages that share a place differ in the packed coordinates.
	CHECK(VirtualShadowPages::pack_page_coords(-3, 5) != VirtualShadowPages::pack_page_coords(61, 5));
	CHECK(VirtualShadowPages::get_table_index(61, 5) == index);
}

} // namespace TestVirtualShadowPages
