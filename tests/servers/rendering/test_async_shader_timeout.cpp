/**************************************************************************/
/*  test_async_shader_timeout.cpp                                         */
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

TEST_FORCE_LINK(test_async_shader_timeout)

#include "servers/rendering/renderer_geometry_instance.h"

namespace TestAsyncShaderTimeout {

TEST_CASE("[RenderShaderCompile] The safety net timeout compares two points of the rendered clock") {
	// 0 turns the safety net off.
	CHECK_FALSE(RenderShaderCompile::timeout_expired(1000, 1000000, 0));

	CHECK_FALSE(RenderShaderCompile::timeout_expired(1000, 1000, 10000));
	CHECK_FALSE(RenderShaderCompile::timeout_expired(1000, 10999, 10000));
	CHECK(RenderShaderCompile::timeout_expired(1000, 11000, 10000));
	CHECK(RenderShaderCompile::timeout_expired(1000, 500000, 10000));
	// A clock that went backwards never expires.
	CHECK_FALSE(RenderShaderCompile::timeout_expired(5000, 1000, 10000));
}

TEST_CASE("[RenderShaderCompile] A pause in which nothing is drawn does not count towards the timeout") {
	const uint64_t max_step = RenderShaderCompile::WATCHDOG_MAX_STEP_MSEC;

	// The first update only remembers the tick.
	uint64_t clock = RenderShaderCompile::advance_render_clock(0, 0, 100000);
	CHECK(clock == 0);

	// Normal frames of 16 ms add up.
	uint64_t tick = 100000;
	for (int i = 0; i < 10; i++) {
		clock = RenderShaderCompile::advance_render_clock(clock, tick, tick + 16);
		tick += 16;
	}
	CHECK(clock == 160);

	// The window is covered for a minute: the first frame afterwards adds one capped step, not 60 s.
	const uint64_t waiting_since = clock;
	clock = RenderShaderCompile::advance_render_clock(clock, tick, tick + 60000);
	tick += 60000;
	CHECK(clock == waiting_since + max_step);
	CHECK_FALSE(RenderShaderCompile::timeout_expired(waiting_since, clock, 10000));

	// A single very long frame (a slow software renderer) counts the same capped step.
	clock = RenderShaderCompile::advance_render_clock(clock, tick, tick + 11700);
	CHECK(clock == waiting_since + 2 * max_step);

	// The limit is reached after enough drawn time only.
	while (!RenderShaderCompile::timeout_expired(waiting_since, clock, 10000)) {
		clock = RenderShaderCompile::advance_render_clock(clock, tick, tick + 16);
		tick += 16;
	}
	CHECK(clock - waiting_since >= 10000);
	CHECK(clock - waiting_since < 10000 + 16);

	// Ticks that do not move forward add nothing.
	CHECK(RenderShaderCompile::advance_render_clock(500, 2000, 2000) == 500);
	CHECK(RenderShaderCompile::advance_render_clock(500, 2000, 1000) == 500);
}

} // namespace TestAsyncShaderTimeout
