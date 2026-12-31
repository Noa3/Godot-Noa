/**************************************************************************/
/*  mesh_codec.cpp                                                        */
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

#include "mesh_codec.h"

#include "core/templates/vector.h"
#include "core/variant/variant.h"
#include "servers/rendering/rendering_server.h"

#include <thirdparty/meshoptimizer/meshoptimizer.h>

#include <zstd.h>

namespace MeshCodec {

enum Kind : uint8_t {
	KIND_STORED = 0,
	KIND_ZSTD = 1,
	KIND_VERTEX = 2, // meshoptimizer vertex codec, then Zstandard.
	KIND_INDEX_BUFFER = 3, // meshoptimizer index codec for triangle lists, then Zstandard.
	KIND_INDEX_SEQUENCE = 4, // meshoptimizer index sequence codec (any index order), then Zstandard.
	KIND_SHUFFLE = 5, // The bytes of each element split into planes (all first bytes, all second bytes, ...), then Zstandard.
};

static constexpr size_t MAX_ARRAY_SIZE = size_t(1) << 30;
static constexpr size_t SHORT_HEADER = 1 + 4;
static constexpr size_t LONG_HEADER = SHORT_HEADER + 12;
static const char *const STREAM_KEYS[4] = { "vertex_data", "attribute_data", "skin_data", "index_data" };

static void _put32(Vector<uint8_t> &r_out, size_t p_at, uint32_t p_value) {
	uint8_t *w = r_out.ptrw() + p_at;
	w[0] = p_value & 0xff;
	w[1] = (p_value >> 8) & 0xff;
	w[2] = (p_value >> 16) & 0xff;
	w[3] = (p_value >> 24) & 0xff;
}

static uint32_t _get32(const uint8_t *p_at) {
	return uint32_t(p_at[0]) | (uint32_t(p_at[1]) << 8) | (uint32_t(p_at[2]) << 16) | (uint32_t(p_at[3]) << 24);
}

// The Zstandard frame of p_data, or an empty vector.
static Vector<uint8_t> _zstd(const uint8_t *p_data, size_t p_size, int p_level) {
	Vector<uint8_t> out;
	out.resize(ZSTD_compressBound(p_size));
	const size_t n = ZSTD_compress(out.ptrw(), out.size(), p_data, p_size, p_level);
	if (ZSTD_isError(n)) {
		return Vector<uint8_t>();
	}
	out.resize(n);
	return out;
}

// Zstandard frame in p_src that must unpack to exactly p_expected bytes.
static bool _unzstd(const uint8_t *p_src, size_t p_size, uint8_t *r_dst, size_t p_expected) {
	if (ZSTD_getFrameContentSize(p_src, p_size) != p_expected) {
		return false;
	}
	const size_t n = ZSTD_decompress(r_dst, p_expected, p_src, p_size);
	return !ZSTD_isError(n) && n == p_expected;
}

// Unpacks one array. p_count is what the surface says it holds (0 when the array describes itself).
static bool _decode_array(const Vector<uint8_t> &p_enc, int64_t p_count, Vector<uint8_t> &r_out, String &r_error) {
	const uint8_t *src = p_enc.ptr();
	const size_t size = p_enc.size();
	if (size < SHORT_HEADER) {
		r_error = "an array is cut off";
		return false;
	}
	const uint8_t kind = src[0];
	const size_t raw_size = _get32(src + 1);
	if (raw_size > MAX_ARRAY_SIZE) {
		r_error = "an array is too large";
		return false;
	}
	if (kind == KIND_STORED) {
		if (size != SHORT_HEADER + raw_size) {
			r_error = "a stored array has the wrong length";
			return false;
		}
		r_out.resize(raw_size);
		if (raw_size) {
			memcpy(r_out.ptrw(), src + SHORT_HEADER, raw_size);
		}
		return true;
	}
	if (kind == KIND_ZSTD) {
		r_out.resize(raw_size);
		if (raw_size == 0 || !_unzstd(src + SHORT_HEADER, size - SHORT_HEADER, r_out.ptrw(), raw_size)) {
			r_error = "a compressed array is damaged";
			return false;
		}
		return true;
	}
	if (kind != KIND_VERTEX && kind != KIND_INDEX_BUFFER && kind != KIND_INDEX_SEQUENCE && kind != KIND_SHUFFLE) {
		r_error = vformat("unknown array kind %d", int(kind));
		return false;
	}
	if (size < LONG_HEADER) {
		r_error = "an array is cut off";
		return false;
	}
	const size_t count = _get32(src + 5);
	const size_t elem = _get32(src + 9);
	const size_t mid_size = _get32(src + 13);
	if (count == 0 || elem == 0 || elem > 256 || count > MAX_ARRAY_SIZE || count * elem != raw_size || mid_size == 0 || mid_size > 2 * raw_size + 1024) {
		r_error = "an array header is not valid";
		return false;
	}
	if (p_count > 0 && size_t(p_count) != count) {
		r_error = "an array does not match the number of vertices or indices";
		return false;
	}
	if (kind == KIND_VERTEX ? (elem % 4 != 0) : (kind == KIND_SHUFFLE ? false : (elem != 2 && elem != 4))) {
		r_error = "an array has an element size that does not fit its kind";
		return false;
	}
	Vector<uint8_t> mid;
	mid.resize(mid_size);
	if (!_unzstd(src + LONG_HEADER, size - LONG_HEADER, mid.ptrw(), mid_size)) {
		r_error = "a compressed array is damaged";
		return false;
	}
	r_out.resize(raw_size);
	int rc;
	if (kind == KIND_SHUFFLE) {
		if (mid_size != raw_size) {
			r_error = "an array header is not valid";
			return false;
		}
		uint8_t *dst = r_out.ptrw();
		for (size_t plane = 0; plane < elem; plane++) {
			const uint8_t *from = mid.ptr() + plane * count;
			for (size_t i = 0; i < count; i++) {
				dst[i * elem + plane] = from[i];
			}
		}
		return true;
	}
	if (kind == KIND_VERTEX) {
		rc = meshopt_decodeVertexBuffer(r_out.ptrw(), count, elem, mid.ptr(), mid_size);
	} else if (kind == KIND_INDEX_BUFFER) {
		rc = (count % 3 == 0) ? meshopt_decodeIndexBuffer(r_out.ptrw(), count, elem, mid.ptr(), mid_size) : -1;
	} else {
		rc = meshopt_decodeIndexSequence(r_out.ptrw(), count, elem, mid.ptr(), mid_size);
	}
	if (rc != 0) {
		r_error = "an array does not unpack";
		return false;
	}
	return true;
}

// A stream is one packed array, or an array of packed arrays that are laid one after the other (the vertex data of a
// surface is the positions followed by the normals and tangents, which are different element sizes).
static bool _decode_stream(const Variant &p_enc, int64_t p_count, Vector<uint8_t> &r_out, String &r_error) {
	if (p_enc.get_type() == Variant::PACKED_BYTE_ARRAY) {
		return _decode_array(p_enc, p_count, r_out, r_error);
	}
	if (p_enc.get_type() != Variant::ARRAY) {
		r_error = "an array is not stored as bytes";
		return false;
	}
	const Array parts = p_enc;
	if (parts.is_empty() || parts.size() > 4) {
		r_error = "an array has a wrong number of parts";
		return false;
	}
	r_out.clear();
	for (int i = 0; i < parts.size(); i++) {
		if (parts[i].get_type() != Variant::PACKED_BYTE_ARRAY) {
			r_error = "an array part is not stored as bytes";
			return false;
		}
		Vector<uint8_t> part;
		if (!_decode_array(parts[i], p_count, part, r_error)) {
			return false;
		}
		if (size_t(r_out.size()) + size_t(part.size()) > MAX_ARRAY_SIZE) {
			r_error = "an array is too large";
			return false;
		}
		const int64_t at = r_out.size();
		r_out.resize(at + part.size());
		memcpy(r_out.ptrw() + at, part.ptr(), part.size());
	}
	return true;
}

Error decode_surface(Dictionary &p_surface, String &r_error) {
	const int version = p_surface["noa_codec"];
	if (version != FORMAT_VERSION) {
		r_error = vformat("the mesh codec version %d is not known to this build (it knows %d)", version, FORMAT_VERSION);
		return ERR_UNAVAILABLE;
	}
	int64_t vertex_count = p_surface.has("vertex_count") ? int64_t(p_surface["vertex_count"]) : 0;
	int64_t index_count = p_surface.has("index_count") ? int64_t(p_surface["index_count"]) : 0;
	if (vertex_count <= 0 || vertex_count > (int64_t(1) << 28) || index_count < 0 || index_count > (int64_t(1) << 28)) {
		r_error = "the vertex or index count is not valid";
		return ERR_INVALID_DATA;
	}
	for (int i = 0; i < 4; i++) {
		const String key = STREAM_KEYS[i];
		const String enc_key = key + "_enc";
		if (!p_surface.has(enc_key)) {
			continue;
		}
		if (p_surface.has(key)) {
			r_error = "a surface has the same array twice";
			return ERR_INVALID_DATA;
		}
		Vector<uint8_t> out;
		if (!_decode_stream(p_surface[enc_key], i == 3 ? index_count : vertex_count, out, r_error)) {
			return ERR_INVALID_DATA;
		}
		p_surface.erase(enc_key);
		p_surface[key] = out;
	}
	if (p_surface.has("lods_enc")) {
		if (p_surface.has("lods") || p_surface["lods_enc"].get_type() != Variant::ARRAY) {
			r_error = "a surface has the LODs twice";
			return ERR_INVALID_DATA;
		}
		const Array enc = p_surface["lods_enc"];
		if (enc.size() & 1) {
			r_error = "the LOD list is not valid";
			return ERR_INVALID_DATA;
		}
		Array lods;
		for (int i = 0; i < enc.size(); i += 2) {
			if (enc[i + 1].get_type() != Variant::PACKED_BYTE_ARRAY) {
				r_error = "the LOD list is not valid";
				return ERR_INVALID_DATA;
			}
			Vector<uint8_t> out;
			if (!_decode_array(enc[i + 1], 0, out, r_error)) {
				return ERR_INVALID_DATA;
			}
			lods.push_back(enc[i]);
			lods.push_back(out);
		}
		p_surface.erase("lods_enc");
		p_surface["lods"] = lods;
	}
	p_surface.erase("noa_codec");
	return OK;
}

#ifdef TOOLS_ENABLED

static Vector<uint8_t> _make(uint8_t p_kind, size_t p_raw_size, const Vector<uint8_t> &p_payload, size_t p_count = 0, size_t p_elem = 0, size_t p_mid = 0) {
	const bool long_header = p_kind >= KIND_VERTEX;
	Vector<uint8_t> out;
	out.resize((long_header ? LONG_HEADER : SHORT_HEADER) + p_payload.size());
	out.write[0] = p_kind;
	_put32(out, 1, uint32_t(p_raw_size));
	if (long_header) {
		_put32(out, 5, uint32_t(p_count));
		_put32(out, 9, uint32_t(p_elem));
		_put32(out, 13, uint32_t(p_mid));
	}
	if (p_payload.size()) {
		memcpy(out.ptrw() + (long_header ? LONG_HEADER : SHORT_HEADER), p_payload.ptr(), p_payload.size());
	}
	return out;
}

// p_vertex_like: the array holds p_count elements of a fixed size that is a multiple of 4. p_index_size: 2 or 4 when the
// array is a list of indices (p_count of them), else 0. Every candidate is decoded again and must give the original.
static Vector<uint8_t> _encode_array(const Vector<uint8_t> &p_raw, size_t p_count, bool p_vertex_like, size_t p_index_size, size_t p_vertex_count, int p_level) {
	const size_t size = p_raw.size();
	Vector<uint8_t> best = _make(KIND_STORED, size, p_raw);
	if (size == 0) {
		return best;
	}
	auto consider = [&](const Vector<uint8_t> &p_candidate) {
		if (p_candidate.size() >= best.size()) {
			return;
		}
		Vector<uint8_t> check;
		String error;
		if (_decode_array(p_candidate, 0, check, error) && check.size() == p_raw.size() && memcmp(check.ptr(), p_raw.ptr(), size) == 0) {
			best = p_candidate;
		}
	};

	Vector<uint8_t> z = _zstd(p_raw.ptr(), size, p_level);
	if (!z.is_empty()) {
		consider(_make(KIND_ZSTD, size, z));
	}

	if (p_vertex_like && p_count > 0 && size / p_count <= 256) {
		const size_t stride = size / p_count;
		{
			Vector<uint8_t> planes;
			planes.resize(size);
			uint8_t *dst = planes.ptrw();
			for (size_t plane = 0; plane < stride; plane++) {
				for (size_t i = 0; i < p_count; i++) {
					dst[plane * p_count + i] = p_raw[i * stride + plane];
				}
			}
			Vector<uint8_t> zp = _zstd(planes.ptr(), size, p_level);
			if (!zp.is_empty()) {
				consider(_make(KIND_SHUFFLE, size, zp, p_count, stride, size));
			}
		}
	}
	if (p_vertex_like && p_count > 0 && (size / p_count) % 4 == 0 && size / p_count <= 256) {
		const size_t stride = size / p_count;
		Vector<uint8_t> mid;
		mid.resize(meshopt_encodeVertexBufferBound(p_count, stride));
		const size_t n = meshopt_encodeVertexBuffer(mid.ptrw(), mid.size(), p_raw.ptr(), p_count, stride);
		if (n > 0) {
			Vector<uint8_t> zm = _zstd(mid.ptr(), n, p_level);
			if (!zm.is_empty()) {
				consider(_make(KIND_VERTEX, size, zm, p_count, stride, n));
			}
		}
	}

	if (p_index_size && p_count > 0) {
		Vector<unsigned int> indices;
		indices.resize(p_count);
		unsigned int *w = indices.ptrw();
		for (size_t i = 0; i < p_count; i++) {
			if (p_index_size == 2) {
				w[i] = uint16_t(p_raw[i * 2] | (p_raw[i * 2 + 1] << 8));
			} else {
				w[i] = _get32(p_raw.ptr() + i * 4);
			}
		}
		for (int variant = 0; variant < 2; variant++) {
			if (variant == 0 && p_count % 3 != 0) {
				continue;
			}
			Vector<uint8_t> mid;
			mid.resize(variant == 0 ? meshopt_encodeIndexBufferBound(p_count, p_vertex_count) : meshopt_encodeIndexSequenceBound(p_count, p_vertex_count));
			const size_t n = variant == 0 ? meshopt_encodeIndexBuffer(mid.ptrw(), mid.size(), indices.ptr(), p_count) : meshopt_encodeIndexSequence(mid.ptrw(), mid.size(), indices.ptr(), p_count);
			if (n > 0) {
				Vector<uint8_t> zm = _zstd(mid.ptr(), n, p_level);
				if (!zm.is_empty()) {
					consider(_make(variant == 0 ? KIND_INDEX_BUFFER : KIND_INDEX_SEQUENCE, size, zm, p_count, p_index_size, n));
				}
			}
		}
	}
	return best;
}

int64_t encode_surface(Dictionary &p_surface, int p_zstd_level) {
	if (p_surface.has("noa_codec") || !p_surface.has("vertex_data") || !p_surface.has("vertex_count")) {
		return 0;
	}
	const int64_t vertex_count = p_surface["vertex_count"];
	const int64_t index_count = p_surface.has("index_count") ? int64_t(p_surface["index_count"]) : 0;
	if (vertex_count <= 0 || vertex_count > (int64_t(1) << 28) || index_count < 0 || index_count > (int64_t(1) << 28)) {
		return 0;
	}
	Dictionary out = p_surface.duplicate(false);
	int64_t before = 0;
	int64_t after = 0;
	for (int i = 0; i < 4; i++) {
		const String key = STREAM_KEYS[i];
		if (!p_surface.has(key) || p_surface[key].get_type() != Variant::PACKED_BYTE_ARRAY) {
			continue;
		}
		const Vector<uint8_t> raw = p_surface[key];
		if (raw.size() == 0 || size_t(raw.size()) > MAX_ARRAY_SIZE) {
			continue;
		}
		Variant enc;
		int64_t enc_size = 0;
		if (i < 3) {
			// The element sizes of the format: the vertex data holds the positions and then the normals and tangents,
			// the attribute and skin data one element size each. Anything else is packed as one array.
			Vector<size_t> strides;
			if (p_surface.has("format") && RS::get_singleton()) {
				const uint64_t format = p_surface["format"];
				const int vlen = int(vertex_count);
				if (i == 0) {
					strides.push_back(RS::get_singleton()->mesh_surface_get_format_vertex_stride(format, vlen));
					strides.push_back(RS::get_singleton()->mesh_surface_get_format_normal_tangent_stride(format, vlen));
				} else if (i == 1) {
					strides.push_back(RS::get_singleton()->mesh_surface_get_format_attribute_stride(format, vlen));
				} else {
					strides.push_back(RS::get_singleton()->mesh_surface_get_format_skin_stride(format, vlen));
				}
			}
			size_t total = 0;
			bool usable = !strides.is_empty();
			for (size_t st : strides) {
				total += st * size_t(vertex_count);
			}
			if (!usable || total != size_t(raw.size())) {
				strides.clear();
				strides.push_back(raw.size() % vertex_count == 0 ? size_t(raw.size() / vertex_count) : 0);
			}
			Array parts;
			size_t at = 0;
			for (size_t st : strides) {
				if (st == 0) {
					continue;
				}
				Vector<uint8_t> part;
				part.resize(st * vertex_count);
				memcpy(part.ptrw(), raw.ptr() + at, part.size());
				at += part.size();
				const bool fixed = st <= 256;
				Vector<uint8_t> e = _encode_array(part, fixed ? size_t(vertex_count) : 0, fixed, 0, vertex_count, p_zstd_level);
				enc_size += e.size();
				parts.push_back(e);
			}
			if (parts.is_empty()) {
				continue;
			}
			if (parts.size() == 1) {
				enc = parts[0];
			} else {
				enc = parts;
			}
		} else {
			const size_t elem = index_count > 0 && size_t(raw.size()) % size_t(index_count) == 0 ? size_t(raw.size()) / size_t(index_count) : 0;
			Vector<uint8_t> e = _encode_array(raw, elem == 2 || elem == 4 ? size_t(index_count) : 0, false, elem == 2 || elem == 4 ? elem : 0, vertex_count, p_zstd_level);
			enc_size = e.size();
			enc = e;
		}
		before += raw.size();
		after += enc_size;
		out.erase(key);
		out[key + "_enc"] = enc;
	}
	if (p_surface.has("lods") && p_surface["lods"].get_type() == Variant::ARRAY) {
		const Array lods = p_surface["lods"];
		if (lods.size() % 2 == 0) {
			Array enc_lods;
			bool ok = true;
			for (int i = 0; i < lods.size() && ok; i += 2) {
				if (lods[i + 1].get_type() != Variant::PACKED_BYTE_ARRAY) {
					ok = false;
					break;
				}
				const Vector<uint8_t> raw = lods[i + 1];
				if (size_t(raw.size()) > MAX_ARRAY_SIZE) {
					ok = false;
					break;
				}
				const size_t elem = vertex_count < 65536 ? 2 : 4;
				const bool fits = raw.size() > 0 && size_t(raw.size()) % elem == 0;
				Vector<uint8_t> enc = _encode_array(raw, fits ? raw.size() / elem : 0, false, fits ? elem : 0, vertex_count, p_zstd_level);
				before += raw.size();
				after += enc.size();
				enc_lods.push_back(lods[i]);
				enc_lods.push_back(enc);
			}
			if (ok) {
				out.erase("lods");
				out["lods_enc"] = enc_lods;
			}
		}
	}
	if (after >= before) {
		return 0;
	}
	out["noa_codec"] = FORMAT_VERSION;
	p_surface = out;
	return before - after;
}

#endif // TOOLS_ENABLED

} // namespace MeshCodec
