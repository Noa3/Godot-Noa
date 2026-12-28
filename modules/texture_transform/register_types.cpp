/**************************************************************************/
/*  register_types.cpp                                                    */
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

#include "register_types.h"

#include "core/io/file_access_pack.h"
#include "core/io/image.h"

#include "noac/xt.h"

#include <zstd.h>

#ifdef TOOLS_ENABLED
#include "editor/export/editor_export_platform.h"
#endif

// The texture transform of the pack format (method 4): block textures are re-ordered into streams that Zstandard
// compresses better (BC1/BC3/BC4/BC5/ETC2 always, BC7 only in a build with noa_texture_transform_bc7=yes).

static size_t _zstd_compress(void *p_ctx, uint8_t *p_dst, size_t p_cap, const uint8_t *p_src, size_t p_size) {
	const size_t r = ZSTD_compress(p_dst, p_cap, p_src, p_size, *(const int *)p_ctx);
	return ZSTD_isError(r) ? SIZE_MAX : r;
}

static size_t _zstd_decompress(void *, uint8_t *p_dst, size_t p_cap, const uint8_t *p_src, size_t p_size) {
	const size_t r = ZSTD_decompress(p_dst, p_cap, p_src, p_size);
	return ZSTD_isError(r) ? SIZE_MAX : r;
}

static uint32_t _block_bytes(int p_kind) {
	if (p_kind < int(noac::xt::Kind::BC1) || p_kind > int(noac::xt::Kind::ETC2_RGBA)) {
		return 0;
	}
	return uint32_t(noac::xt::block_bytes(noac::xt::Kind(p_kind)));
}

// Runs on the loading threads, several chunks at the same time: everything it needs is on its own stack or heap.
static bool _decode(int p_kind, const uint8_t *p_chunk, size_t p_size, size_t p_blocks, uint8_t *r_out) {
	if (_block_bytes(p_kind) == 0 || p_blocks == 0) {
		return false;
	}
	const noac::xt::Kind kind = noac::xt::Kind(p_kind);
	noac::xt::Codec codec;
	codec.decompress = _zstd_decompress;
	Vector<uint8_t> scratch;
	scratch.resize_uninitialized(noac::xt::max_transformed_size(kind, p_blocks));
	return noac::xt::decode_chunk(codec, kind, p_chunk, p_size, p_blocks, r_out, scratch.ptrw());
}

#ifdef TOOLS_ENABLED
static int _kind_for_format(int p_image_format) {
	noac::xt::Kind kind;
	switch (Image::Format(p_image_format)) {
		case Image::FORMAT_DXT1:
			kind = noac::xt::Kind::BC1;
			break;
		case Image::FORMAT_DXT5:
		case Image::FORMAT_DXT5_RA_AS_RG:
			kind = noac::xt::Kind::BC3;
			break;
		case Image::FORMAT_RGTC_R:
			kind = noac::xt::Kind::BC4;
			break;
		case Image::FORMAT_RGTC_RG:
			kind = noac::xt::Kind::BC5;
			break;
		case Image::FORMAT_BPTC_RGBA:
			kind = noac::xt::Kind::BC7;
			break;
		case Image::FORMAT_ETC:
		case Image::FORMAT_ETC2_RGB8:
		case Image::FORMAT_ETC2_RGB8A1:
			kind = noac::xt::Kind::ETC2_RGB;
			break;
		case Image::FORMAT_ETC2_RGBA8:
		case Image::FORMAT_ETC2_RA_AS_RG:
			kind = noac::xt::Kind::ETC2_RGBA;
			break;
		default:
			return 0;
	}
	return noac::xt::block_bytes(kind) != 0 ? int(kind) : 0; // 0 bytes: that kind is not in this build (BC7).
}

static bool _encode(int p_kind, const uint8_t *p_in, size_t p_blocks, int p_level, Vector<uint8_t> &r_chunk) {
	if (_block_bytes(p_kind) == 0 || p_blocks == 0) {
		return false;
	}
	const noac::xt::Kind kind = noac::xt::Kind(p_kind);
	int level = p_level;
	noac::xt::Codec codec;
	codec.compress = _zstd_compress;
	codec.ctx = &level;
	const size_t raw = p_blocks * noac::xt::block_bytes(kind);
	const size_t cap = 64 * 1024 + ZSTD_compressBound(MAX(raw, noac::xt::max_transformed_size(kind, p_blocks)));
	r_chunk.resize(cap);
	Vector<uint8_t> scratch;
	scratch.resize(noac::xt::encode_scratch_size(kind, p_blocks, cap));
	const size_t n = noac::xt::encode_chunk(codec, kind, p_in, p_blocks, r_chunk.ptrw(), cap, scratch.ptrw());
	if (n == SIZE_MAX) {
		return false;
	}
	r_chunk.resize(n);
	return true;
}
#endif

void initialize_texture_transform_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_CORE) {
		FileAccessPack::texture_transform.block_bytes = _block_bytes;
		FileAccessPack::texture_transform.decode = _decode;
	}
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		EditorExportPlatform::texture_transform_encoder.kind_for_format = _kind_for_format;
		EditorExportPlatform::texture_transform_encoder.block_bytes = _block_bytes;
		EditorExportPlatform::texture_transform_encoder.encode = _encode;
		EditorExportPlatform::texture_transform_encoder.version = 1;
	}
#endif
}

void uninitialize_texture_transform_module(ModuleInitializationLevel p_level) {
}
