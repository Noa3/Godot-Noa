/**************************************************************************/
/*  test_virtual_shadow_sun.cpp                                           */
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

TEST_FORCE_LINK(test_virtual_shadow_sun)

#include "servers/rendering/virtual_shadow_sun.h"

namespace TestVirtualShadowSun {

static VirtualShadowSun::Camera make_camera(const Vector3 &p_position = Vector3(0, 1.7, 0)) {
	VirtualShadowSun::Camera camera;
	camera.transform = Transform3D(Basis(), p_position); // Looks along -z.
	camera.tan_half_y = Math::tan(Math::deg_to_rad(37.5));
	camera.tan_half_x = camera.tan_half_y * 16.0 / 9.0;
	camera.pixel_angle = 2.0 * camera.tan_half_y / 1080.0;
	camera.z_near = 0.05;
	return camera;
}

// A sun that shines straight down: light space x/y is the ground plane, z points up.
static Basis down_basis() {
	return Basis(Vector3(1, 0, 0), Vector3(0, 0, -1), Vector3(0, 1, 0));
}

TEST_CASE("[VirtualShadowSun] A hull touches the pages it crosses and not the corners of its bounding box") {
	Vector<Vector2> points;
	// A thin diagonal strip from (0.5, 0.5) to (9.5, 9.5), page size 1.
	points.push_back(Vector2(0.5, 0.4));
	points.push_back(Vector2(0.6, 0.5));
	points.push_back(Vector2(9.5, 9.6));
	points.push_back(Vector2(9.4, 9.5));
	LocalVector<Vector2i> pages;
	VirtualShadowSun::get_pages_touched(points, 1.0, pages);
	CHECK(pages.size() < 30); // The bounding box has 100 pages.
	bool has_start = false;
	bool has_end = false;
	bool has_corner = false;
	for (const Vector2i &page : pages) {
		has_start = has_start || page == Vector2i(0, 0);
		has_end = has_end || page == Vector2i(9, 9);
		has_corner = has_corner || page == Vector2i(9, 0) || page == Vector2i(0, 9);
	}
	CHECK(has_start);
	CHECK(has_end);
	CHECK_FALSE(has_corner);

	// A rectangle touches all its pages, also with negative coordinates.
	points.clear();
	points.push_back(Vector2(-1.5, -0.5));
	points.push_back(Vector2(1.5, -0.5));
	points.push_back(Vector2(1.5, 0.5));
	points.push_back(Vector2(-1.5, 0.5));
	VirtualShadowSun::get_pages_touched(points, 1.0, pages);
	CHECK(pages.size() == 8); // x from -2 to 1, y from -1 to 0.
}

TEST_CASE("[VirtualShadowSun] Levels cover the shadow distance and a level takes the depths it is chosen for") {
	VirtualShadowSun sun;
	VirtualShadowSun::Settings settings;
	settings.max_distance = 200.0;
	sun.update(1, down_basis(), make_camera(), settings);

	const int32_t levels = sun.get_level_count();
	CHECK(levels >= 8);
	CHECK(levels <= 14);
	CHECK(sun.get_level_depth_begin(0) == doctest::Approx(0.0));
	CHECK(sun.get_level_depth_end(levels - 1) == doctest::Approx(200.0));
	for (int32_t l = 1; l < levels; l++) {
		CHECK(sun.get_level_depth_begin(l) == doctest::Approx(sun.get_level_depth_end(l - 1)));
		CHECK(sun.get_level_depth_end(l) > sun.get_level_depth_begin(l));
	}
	// The level the shader picks for a depth is the one whose range holds it.
	for (real_t depth : { 0.3, 1.0, 5.0, 40.0, 150.0 }) {
		const int32_t level = CLAMP(int32_t(Math::floor(Math::log2(depth) + sun.get_level_scale() + 0.5)), 0, levels - 1);
		CHECK(depth >= sun.get_level_depth_begin(level) - 1e-6);
		CHECK(depth <= sun.get_level_depth_end(level) + 1e-6);
	}
}

TEST_CASE("[VirtualShadowSun] The screen asks for about a page set per level, near the camera") {
	VirtualShadowSun sun;
	VirtualShadowSun::Settings settings;
	settings.max_distance = 100.0;
	settings.pool_pages = 4096;
	sun.update(1, down_basis(), make_camera(), settings);

	const LocalVector<VirtualShadowPages::Page> &requested = sun.get_requested_pages();
	CHECK(requested.size() > 20);
	CHECK(requested.size() < 4000);
	CHECK(sun.get_pages().get_stats().failed == 0);

	// Every requested page has memory, and finer levels do not ask for the distant part of the view.
	const VirtualShadowPages &pages = sun.get_pages();
	for (const VirtualShadowPages::Page &page : requested) {
		CHECK(pages.get_physical(page.level, page.x, page.y) != VirtualShadowPages::INVALID_PAGE);
		const Vector2 origin = pages.get_page_origin(page.level, page.x, page.y);
		const real_t size = pages.get_page_size(page.level);
		// Ground view from 1.7 m high: the page rectangle is at most the level's far depth (+ margin + filter) from the camera.
		const real_t reach = sun.get_level_depth_end(page.level) * 1.5 * 1.2 + size * 2.0 + 1.0;
		const real_t distance = Math::sqrt((origin.x + size * 0.5) * (origin.x + size * 0.5) + (origin.y + size * 0.5) * (origin.y + size * 0.5));
		CHECK(distance <= reach + size);
	}
}

TEST_CASE("[VirtualShadowSun] The same view the next frame asks for the same pages and they keep their memory") {
	VirtualShadowSun sun;
	VirtualShadowSun::Settings settings;
	settings.pool_pages = 4096;
	sun.update(1, down_basis(), make_camera(), settings);
	const uint32_t first = sun.get_requested_pages().size();
	for (const VirtualShadowPages::Page &page : sun.get_requested_pages()) {
		sun.get_pages().mark_rendered(page, 7);
	}
	sun.update(2, down_basis(), make_camera(), settings);
	CHECK(sun.get_requested_pages().size() == first);
	CHECK(sun.get_pages().get_stats().allocated_now == 0);
	for (const VirtualShadowPages::Page &page : sun.get_requested_pages()) {
		CHECK(sun.get_pages().is_current(page.level, page.x, page.y, 7));
	}

	// A small step of the camera keeps most pages (the fine levels move by whole pages).
	sun.update(3, down_basis(), make_camera(Vector3(0.02, 1.7, 0)), settings);
	CHECK(sun.get_pages().get_stats().allocated_now < first / 4 + 4);
}

TEST_CASE("[VirtualShadowSun] A turned sun draws everything again, a table that did not change keeps its version") {
	VirtualShadowSun sun;
	VirtualShadowSun::Settings settings;
	settings.pool_pages = 4096;
	sun.update(1, down_basis(), make_camera(), settings);
	for (const VirtualShadowPages::Page &page : sun.get_requested_pages()) {
		sun.get_pages().mark_rendered(page, 1);
	}
	const uint64_t version = sun.finish_frame().table_version;
	sun.update(2, down_basis(), make_camera(), settings);
	CHECK(sun.finish_frame().table_version == version);

	const real_t c = Math::cos(0.2);
	const real_t sn = Math::sin(0.2);
	const Basis turned = Basis(Vector3(1, 0, 0), Vector3(0, c, sn), Vector3(0, -sn, c)) * down_basis();
	sun.update(3, turned, make_camera(), settings);
	const VirtualShadowPages::Page first = sun.get_requested_pages()[0];
	CHECK_FALSE(sun.get_pages().is_valid(first.level, first.x, first.y));
}

TEST_CASE("[VirtualShadowSun] The depth range of a level moves in steps and its key changes with them") {
	VirtualShadowSun sun;
	VirtualShadowSun::Settings settings;
	settings.pool_pages = 4096;
	sun.update(1, down_basis(), make_camera(Vector3(0, 1.7, 0)), settings);
	const real_t top = sun.get_level_z_top(3);
	const uint64_t key = sun.get_level_key(3);
	const real_t zfar = sun.get_level_zfar(3);
	CHECK(zfar > 0.0);
	// Straight down: moving the camera sideways does not change light space z.
	sun.update(2, down_basis(), make_camera(Vector3(5, 1.7, 5)), settings);
	CHECK(sun.get_level_z_top(3) == doctest::Approx(top));
	CHECK(sun.get_level_key(3) == key);
	// Moving up a lot does.
	sun.update(3, down_basis(), make_camera(Vector3(5, 400.0, 5)), settings);
	CHECK(sun.get_level_z_top(3) > top);
	CHECK(sun.get_level_key(3) != key);
	// The near plane is above the receivers of the level.
	CHECK(sun.get_level_z_top(3) > 400.0);
	CHECK(sun.get_level_z_top(3) - sun.get_level_zfar(3) < 400.0);
}

TEST_CASE("[VirtualShadowSun] Marks of the same levels keep only the pages they show, marks of other levels are ignored") {
	VirtualShadowSun sun;
	VirtualShadowSun::Settings settings;
	settings.max_distance = 100.0;
	const VirtualShadowSun::Camera camera = make_camera(Vector3(3.0, 1.7, 2.0));

	sun.update(1, down_basis(), camera, settings);
	const uint32_t all = sun.get_requested_pages().size();
	REQUIRE(all > 100);
	CHECK_FALSE(sun.is_using_marks());
	const int32_t levels = sun.get_level_count();
	const uint64_t key = sun.finish_frame().marks_key;

	// Mark only page (x, y) of level 2 for the pages it asked for there.
	LocalVector<VirtualShadowPages::Page> level2;
	for (const VirtualShadowPages::Page &page : sun.get_requested_pages()) {
		if (page.level == 2) {
			level2.push_back(page);
		}
	}
	REQUIRE(level2.size() > 20);
	LocalVector<uint32_t> words;
	words.resize(uint32_t(levels * VirtualShadowSun::Marks::WORDS_PER_LEVEL));
	for (uint32_t i = 0; i < words.size(); i++) {
		words[i] = 0;
	}
	const VirtualShadowPages::Page shown = level2[0];
	const int32_t index = VirtualShadowPages::get_table_index(shown.x, shown.y);
	words[2 * VirtualShadowSun::Marks::WORDS_PER_LEVEL + (index >> 5)] |= 1u << (index & 31);

	VirtualShadowSun::Marks marks;
	marks.words = words.ptr();
	marks.level_count = uint32_t(levels);
	marks.key = key;
	sun.update(2, down_basis(), camera, settings, &marks);
	CHECK(sun.is_using_marks());
	// Level 2 keeps the shown page and its neighbors that the view needed (at most 9), the other levels nothing.
	uint32_t kept = 0;
	bool has_shown = false;
	for (const VirtualShadowPages::Page &page : sun.get_requested_pages()) {
		CHECK(page.level == 2);
		kept++;
		has_shown = has_shown || (page.x == shown.x && page.y == shown.y);
	}
	CHECK(has_shown);
	CHECK(kept >= 1);
	CHECK(kept <= 9);
	CHECK(sun.get_marks_filtered() > 0);

	// Marks made for another sun direction do not count.
	marks.key = key ^ 1;
	sun.update(3, down_basis(), camera, settings, &marks);
	CHECK_FALSE(sun.is_using_marks());
	CHECK(sun.get_requested_pages().size() == all);
}

TEST_CASE("[VirtualShadowStaticLayer] A page keeps its slot and the content, another page takes the oldest slot") {
	VirtualShadowStaticLayer layer;
	layer.configure(100, 2);
	CHECK(layer.get_slot_count() == 2);
	CHECK(layer.get_grid_width() == 2);

	bool has_content = true;
	const int32_t a = layer.acquire(10, 0, 3, 4, 111, 1, has_content);
	CHECK(a != VirtualShadowStaticLayer::NO_SLOT);
	CHECK_FALSE(has_content);
	layer.set_content(a, 111);
	const int32_t b = layer.acquire(11, 0, 5, 4, 222, 1, has_content);
	CHECK(b != VirtualShadowStaticLayer::NO_SLOT);
	CHECK(b != a);
	layer.set_content(b, 222);

	// The same page next frame: same slot, content valid for the same key only.
	CHECK(layer.acquire(10, 0, 3, 4, 111, 2, has_content) == a);
	CHECK(has_content);
	CHECK(layer.acquire(10, 0, 3, 4, 999, 2, has_content) == a);
	CHECK_FALSE(has_content);
	layer.set_content(a, 999);

	// All slots taken and used this frame: nothing for a third page. Next frame it takes the one used longest ago (b).
	CHECK(layer.acquire(12, 1, 0, 0, 5, 2, has_content) == b);
	// b was last used in frame 1, so it was free to take in frame 2.
	CHECK_FALSE(has_content);
	layer.set_content(b, 5);
	CHECK(layer.acquire(13, 1, 1, 0, 6, 2, has_content) == VirtualShadowStaticLayer::NO_SLOT);

	// The old owner of b has to take a slot again and finds no stale content (it takes the one used longest ago, a).
	const int32_t again = layer.acquire(11, 0, 5, 4, 222, 3, has_content);
	CHECK(again == a);
	CHECK_FALSE(has_content);
	layer.set_content(again, 222);

	layer.invalidate_all();
	CHECK(layer.acquire(11, 0, 5, 4, 222, 4, has_content) == again);
	CHECK_FALSE(has_content);
	CHECK(layer.get_texel(1) == Vector2i(VirtualShadowPages::PAGE_TEXELS, 0));
}

} // namespace TestVirtualShadowSun
