// Noa-Compression "transform tier": a lossless, byte-aligned re-ordering of GPU block-compressed texture data that
// a general byte coder (Zstandard) compresses better than the raw blocks, at the speed of that coder. The tier has
// no entropy coder of its own: the caller runs Zstandard (or anything else) over the transformed bytes.
//
// Everything here is plain integer code, so the output is the same on every CPU. The
// block shuffles (BC1, BC3, BC4, BC5, ETC2) run at several GB/s as plain loops, so there is no SIMD path that could
// differ from the scalar code; the BC7 field code uses 128 bit integers where the compiler has them and 64 bit pairs
// elsewhere, with the same results (tests/xt_test.cpp).
//
// A chunk is a run of whole blocks (for example one mip level, or a piece of it). Chunks are independent.
#pragma once
#include <cstddef>
#include <cstdint>

namespace noac::xt {

enum class Kind : uint8_t {
	BC1 = 1, // 8 bytes per 4x4 block
	BC3 = 2, // 16 bytes: BC4-style alpha block, then BC1 colour block
	BC4 = 3, // 8 bytes
	BC5 = 4, // 16 bytes: two BC4 blocks
	BC7 = 5, // 16 bytes
	ETC2_RGB = 6, // 8 bytes (ETC1, ETC2 RGB8, ETC2 RGB8A1)
	ETC2_RGBA = 7, // 16 bytes: EAC alpha block, then ETC2 colour block
};

size_t block_bytes(Kind k);

// Self check used by the tests: the constants of the BC7 code agree with the tables of the model code.
bool tables_agree();

// Upper bound of the transformed size of n blocks (equal to n * block_bytes for every kind except BC7).
size_t max_transformed_size(Kind k, size_t n_blocks);

// Transform n blocks (n * block_bytes(k) bytes at `in`) into `out`, which must hold max_transformed_size bytes.
// Returns the number of bytes written.
size_t forward(Kind k, const uint8_t *in, size_t n_blocks, uint8_t *out);

// Undo forward(). `out` holds n * block_bytes(k) bytes. Returns false (and writes nothing outside `out`) when the
// input is not what forward() produces for n blocks: wrong size, impossible mode bytes.
bool inverse(Kind k, const uint8_t *in, size_t in_size, size_t n_blocks, uint8_t *out);


} // namespace noac::xt

namespace noac::xt {

// ---- chunk format ----------------------------------------------------------------------------------------------
// The caller supplies the byte coder. compress/decompress return the number of bytes written, or SIZE_MAX on error
// (decompress must fail unless it produces exactly `src_size`-described data of at most `cap` bytes).
struct Codec {
	size_t (*compress)(void *ctx, uint8_t *dst, size_t cap, const uint8_t *src, size_t n) = nullptr;
	size_t (*decompress)(void *ctx, uint8_t *dst, size_t cap, const uint8_t *src, size_t n) = nullptr;
	void *ctx = nullptr;
};

// One chunk is [method u8][...]: method 0 = codec frame of the raw blocks; method 1 = u32le size of the transformed
// bytes, then the codec frame of the transformed bytes. The encoder produces both and keeps the smaller one, so a
// chunk never costs more than one byte plus the plain codec size.
//
// `scratch` must hold encode_scratch_size(k, n, out_cap) bytes for encoding and max_transformed_size(k, n) for
// decoding. `out_cap` of encode_chunk should be at least 5 + the codec's worst case for n * block_bytes(k) bytes.
size_t encode_scratch_size(Kind k, size_t n_blocks, size_t out_cap);
// Returns the chunk size, or SIZE_MAX on error.
size_t encode_chunk(const Codec &c, Kind k, const uint8_t *in, size_t n_blocks, uint8_t *out, size_t out_cap, uint8_t *scratch);
// Returns false for a damaged chunk; `out` holds n_blocks * block_bytes(k) bytes.
bool decode_chunk(const Codec &c, Kind k, const uint8_t *chunk, size_t chunk_size, size_t n_blocks, uint8_t *out, uint8_t *scratch);

} // namespace noac::xt
