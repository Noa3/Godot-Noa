/**************************************************************************/
/*  test_frame_target.h                                                   */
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

#include "../frame_target.h"

#include "tests/test_macros.h"

namespace TestFrameTarget {

TEST_CASE("[FrameTarget] The target divides the refresh rate") {
	// 60 Hz: 40 fps would show frames for 2 and 1 refreshes in turn, so it becomes 30 (the nearest, lower on a tie).
	CHECK(FrameTarget::resolve(30.0f, 60.0f) == doctest::Approx(30.0f));
	CHECK(FrameTarget::resolve(40.0f, 60.0f) == doctest::Approx(30.0f));
	CHECK(FrameTarget::resolve(60.0f, 60.0f) == doctest::Approx(60.0f));
	// 120 Hz: 40 divides it.
	CHECK(FrameTarget::resolve(30.0f, 120.0f) == doctest::Approx(30.0f));
	CHECK(FrameTarget::resolve(40.0f, 120.0f) == doctest::Approx(40.0f));
	CHECK(FrameTarget::resolve(60.0f, 120.0f) == doctest::Approx(60.0f));
	// 90 Hz: 45 and 30 divide it.
	CHECK(FrameTarget::resolve(60.0f, 90.0f) == doctest::Approx(45.0f));
	CHECK(FrameTarget::resolve(40.0f, 90.0f) == doctest::Approx(45.0f));
	CHECK(FrameTarget::resolve(30.0f, 90.0f) == doctest::Approx(30.0f));
	// 144 Hz: 36, 48 and 72.
	CHECK(FrameTarget::resolve(40.0f, 144.0f) == doctest::Approx(36.0f)); // 36 and 48 are both 4 away: the lower one.
	CHECK(FrameTarget::resolve(60.0f, 144.0f) == doctest::Approx(48.0f));
}

TEST_CASE("[FrameTarget] An unknown refresh rate gives 30 or 60") {
	CHECK(FrameTarget::resolve(30.0f, -1.0f) == doctest::Approx(30.0f));
	CHECK(FrameTarget::resolve(40.0f, -1.0f) == doctest::Approx(30.0f));
	CHECK(FrameTarget::resolve(60.0f, 0.0f) == doctest::Approx(60.0f));
	CHECK(FrameTarget::resolve(50.0f, -1.0f) == doctest::Approx(60.0f));
	// A very slow display still gets a value.
	CHECK(FrameTarget::resolve(30.0f, 24.0f) == doctest::Approx(30.0f));
}

} // namespace TestFrameTarget
