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

TEST_CASE("[RenderShaderCompile] The safety net timeout is measured on a wrapping 32 bit clock") {
	// 0 turns the safety net off.
	CHECK_FALSE(RenderShaderCompile::timeout_expired(1000, 1000000, 0));

	CHECK_FALSE(RenderShaderCompile::timeout_expired(1000, 1000, 10000));
	CHECK_FALSE(RenderShaderCompile::timeout_expired(1000, 10999, 10000));
	CHECK(RenderShaderCompile::timeout_expired(1000, 11000, 10000));
	CHECK(RenderShaderCompile::timeout_expired(1000, 500000, 10000));

	// The tick counter wrapped around between the start and now: 5 s before the wrap plus 6 s after it is 11 s.
	const uint32_t before_wrap = UINT32_MAX - 5000 + 1;
	CHECK_FALSE(RenderShaderCompile::timeout_expired(before_wrap, 4000, 10000));
	CHECK(RenderShaderCompile::timeout_expired(before_wrap, 5000, 10000));
	CHECK(RenderShaderCompile::timeout_expired(before_wrap, 6000, 10000));
}

} // namespace TestAsyncShaderTimeout
