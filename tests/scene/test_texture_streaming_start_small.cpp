/**************************************************************************/
/*  test_texture_streaming_start_small.cpp                                */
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

TEST_FORCE_LINK(test_texture_streaming_start_small)

#include "modules/modules_enabled.gen.h" // For texture_streaming.

#ifdef MODULE_TEXTURE_STREAMING_ENABLED

#include "modules/texture_streaming/texture_streaming.h"

namespace TestTextureStreamingStartSmall {

TEST_CASE("[TextureStreaming] Start small picks the first mip that fits the size limit") {
	CHECK(TextureStreaming::get_start_small_mip(2048, 2048, 128) == 4);
	CHECK(TextureStreaming::get_start_small_mip(4096, 1024, 128) == 5); // The longer side counts.
	CHECK(TextureStreaming::get_start_small_mip(8192, 8192, 128) == 6);
	CHECK(TextureStreaming::get_start_small_mip(1000, 1000, 128) == 3); // 1000 >> 3 = 125.
}

TEST_CASE("[TextureStreaming] Start small keeps small textures at full size") {
	CHECK(TextureStreaming::get_start_small_mip(128, 128, 128) == 0);
	CHECK(TextureStreaming::get_start_small_mip(64, 32, 128) == 0);
	CHECK(TextureStreaming::get_start_small_mip(1, 1, 128) == 0);
}

TEST_CASE("[TextureStreaming] Start small never goes past the mip chain") {
	CHECK(TextureStreaming::get_start_small_mip(2048, 2048, 1) == 11); // 2048 >> 11 = 1.
	CHECK(TextureStreaming::get_start_small_mip(16384, 16384, 1) <= TextureStreaming::MAX_LOD_LEVEL);
	CHECK(TextureStreaming::get_start_small_mip(2048, 2048, 0) == 11); // A limit of 0 is treated as 1.
}

} // namespace TestTextureStreamingStartSmall

#endif // MODULE_TEXTURE_STREAMING_ENABLED
