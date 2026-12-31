#include "noac/xt.h"

#include <cstring>

// NOAC_XT_NO_BC7: leave the BC7 streams out of the build (the code of that part is not compiled at all).
#ifndef NOAC_XT_NO_BC7
#include "bc7_tables.h" // tables of the BC7 specification
#endif

namespace noac::xt {

size_t block_bytes(Kind k) {
	switch (k) {
		case Kind::BC1:
		case Kind::BC4:
		case Kind::ETC2_RGB:
			return 8;
		case Kind::BC3:
		case Kind::BC5:
		case Kind::ETC2_RGBA:
			return 16;
		case Kind::BC7:
#ifndef NOAC_XT_NO_BC7
			return 16;
#else
			return 0;
#endif
	}
	return 0;
}

namespace {

// ---- byte shuffles: `Stride` bytes per block ---------------------------------------------------------------------

// planes: out[p * n + i] = in[i * Stride + Ofs + p]
template <size_t Stride, size_t Ofs, size_t Cnt>
void planes_fwd(const uint8_t *in, size_t n, uint8_t *out) {
	uint8_t *o[Cnt];
	for (size_t p = 0; p < Cnt; p++) o[p] = out + p * n;
	const uint8_t *s = in + Ofs;
	for (size_t i = 0; i < n; i++, s += Stride)
		for (size_t p = 0; p < Cnt; p++) o[p][i] = s[p];
}
template <size_t Stride, size_t Ofs, size_t Cnt>
void planes_inv(const uint8_t *in, size_t n, uint8_t *out) {
	const uint8_t *s[Cnt];
	for (size_t p = 0; p < Cnt; p++) s[p] = in + p * n;
	uint8_t *o = out + Ofs;
	for (size_t i = 0; i < n; i++, o += Stride)
		for (size_t p = 0; p < Cnt; p++) o[p] = s[p][i];
}
// runs: out[i * Len + j] = in[i * Stride + Ofs + j]
template <size_t Stride, size_t Ofs, size_t Len>
void runs_fwd(const uint8_t *in, size_t n, uint8_t *out) {
	const uint8_t *s = in + Ofs;
	for (size_t i = 0; i < n; i++, s += Stride, out += Len) memcpy(out, s, Len);
}
template <size_t Stride, size_t Ofs, size_t Len>
void runs_inv(const uint8_t *in, size_t n, uint8_t *out) {
	uint8_t *o = out + Ofs;
	for (size_t i = 0; i < n; i++, o += Stride, in += Len) memcpy(o, in, Len);
}

// BC1 colour block at byte Ofs of a Stride-byte block: c0, c1 and the indices as three arrays.
template <size_t Stride, size_t Ofs>
void bc1_fwd(const uint8_t *in, size_t n, uint8_t *out) {
	runs_fwd<Stride, Ofs, 2>(in, n, out);
	runs_fwd<Stride, Ofs + 2, 2>(in, n, out + 2 * n);
	runs_fwd<Stride, Ofs + 4, 4>(in, n, out + 4 * n);
}
template <size_t Stride, size_t Ofs>
void bc1_inv(const uint8_t *in, size_t n, uint8_t *out) {
	runs_inv<Stride, Ofs, 2>(in, n, out);
	runs_inv<Stride, Ofs + 2, 2>(in + 2 * n, n, out);
	runs_inv<Stride, Ofs + 4, 4>(in + 4 * n, n, out);
}
// ETC colour block at byte Ofs: the four header bytes as one array, then the four index bytes as planes.
template <size_t Stride, size_t Ofs>
void etc_fwd(const uint8_t *in, size_t n, uint8_t *out) {
	runs_fwd<Stride, Ofs, 4>(in, n, out);
	planes_fwd<Stride, Ofs + 4, 4>(in, n, out + 4 * n);
}
template <size_t Stride, size_t Ofs>
void etc_inv(const uint8_t *in, size_t n, uint8_t *out) {
	runs_inv<Stride, Ofs, 4>(in, n, out);
	planes_inv<Stride, Ofs + 4, 4>(in + 4 * n, n, out);
}

#ifndef NOAC_XT_NO_BC7
// ---- BC7 ---------------------------------------------------------------------------------------------------------

#if defined(__SIZEOF_INT128__) && !defined(NOAC_NO_INT128)
// 128 bit accumulators: no branch on where a field crosses the 64 bit border.
struct Rd {
	unsigned __int128 v;
	int pos = 0;
	void load(const uint8_t *blk) {
		uint64_t a = 0, b = 0;
		for (int j = 7; j >= 0; j--) {
			a = (a << 8) | blk[j];
			b = (b << 8) | blk[8 + j];
		}
		v = (unsigned __int128)b << 64 | a;
	}
	uint64_t get(int n) { // n <= 64
		const uint64_t r = uint64_t(v >> (pos & 127)) & (n >= 64 ? ~uint64_t(0) : (uint64_t(1) << n) - 1);
		pos += n;
		return r;
	}
};
struct Wr {
	unsigned __int128 v = 0;
	int pos = 0;
	void put(uint64_t x, int n) { // n <= 64
		v |= (unsigned __int128)(x & (n >= 64 ? ~uint64_t(0) : (uint64_t(1) << n) - 1)) << (pos & 127);
		pos += n;
	}
	void store(uint8_t *blk) const {
		const uint64_t a = uint64_t(v), b = uint64_t(v >> 64);
		for (int j = 0; j < 8; j++) {
			blk[j] = uint8_t(a >> (8 * j));
			blk[8 + j] = uint8_t(b >> (8 * j));
		}
	}
};
#else
struct Rd {
	uint64_t a = 0, b = 0;
	int pos = 0;
	void load(const uint8_t *blk) {
		for (int j = 7; j >= 0; j--) {
			a = (a << 8) | blk[j];
			b = (b << 8) | blk[8 + j];
		}
	}
	uint64_t get(int n) { // n <= 64
		if (n == 0 || pos >= 128) return 0;
		const uint64_t mask = n >= 64 ? ~uint64_t(0) : (uint64_t(1) << n) - 1;
		uint64_t v;
		if (pos >= 64) v = b >> (pos - 64);
		else if (pos + n <= 64) v = a >> pos;
		else v = (a >> pos) | (b << (64 - pos));
		pos += n;
		return v & mask;
	}
};
struct Wr {
	uint64_t a = 0, b = 0;
	int pos = 0;
	void put(uint64_t v, int n) { // n <= 64
		if (n == 0) return;
		const uint64_t x = n >= 64 ? v : v & ((uint64_t(1) << n) - 1);
		if (pos < 64) {
			a |= x << pos;
			if (pos + n > 64) b |= x >> (64 - pos);
		} else if (pos < 128) {
			b |= x << (pos - 64);
		}
		pos += n;
	}
	void store(uint8_t *blk) const {
		for (int j = 0; j < 8; j++) {
			blk[j] = uint8_t(a >> (8 * j));
			blk[8 + j] = uint8_t(b >> (8 * j));
		}
	}
};
#endif

inline int popcount16(uint16_t m) {
	m = uint16_t(m - ((m >> 1) & 0x5555));
	m = uint16_t((m & 0x3333) + ((m >> 2) & 0x3333));
	m = uint16_t((m + (m >> 4)) & 0x0f0f);
	return (m + (m >> 8)) & 0x1f;
}

// Pixels that are the anchor of their subset, as a 16 bit mask, for 1, 2 and 3 subsets.
struct AnchorTables {
	uint16_t m1 = 1, m2[64], m3[64];
	uint8_t px2[64][2], px3[64][3]; // anchor pixels in ascending order
	AnchorTables() {
		for (int part = 0; part < 64; part++) {
			px2[part][0] = 0;
			px2[part][1] = uint8_t(bc7_detail::anchor_of(2, part, 1));
			uint8_t a = uint8_t(bc7_detail::anchor_of(3, part, 1)), b = uint8_t(bc7_detail::anchor_of(3, part, 2));
			px3[part][0] = 0;
			px3[part][1] = a < b ? a : b;
			px3[part][2] = a < b ? b : a;
			uint16_t a2 = 0, a3 = 0;
			for (int px = 0; px < 16; px++) {
				if (px == bc7_detail::anchor_of(2, part, bc7_detail::subset_of(2, part, px))) a2 |= uint16_t(1) << px;
				if (px == bc7_detail::anchor_of(3, part, bc7_detail::subset_of(3, part, px))) a3 |= uint16_t(1) << px;
			}
			m2[part] = a2;
			m3[part] = a3;
		}
	}
};
const AnchorTables &anchors() {
	static const AnchorTables t;
	return t;
}
inline uint16_t anchor_mask(int ns, int part) {
	const AnchorTables &t = anchors();
	return ns == 1 ? t.m1 : ns == 2 ? t.m2[part & 63] : t.m3[part & 63];
}

// The streams of one mode, and what one block puts into each.
struct ModeStreams {
	size_t count = 0;
	size_t ep_per_block = 0;
	bool has_pbits = false;
	int nsets = 1;
	uint8_t *part = nullptr, *rot = nullptr, *isel = nullptr, *ep = nullptr, *pbits = nullptr, *idx[2] = { nullptr, nullptr };
};

// Sets the stream pointers; returns the end, or SIZE_MAX if the sizes do not fit in `limit` bytes.
size_t bc7_layout(const size_t counts[9], size_t n, uint8_t *base, size_t limit, ModeStreams ms[8], uint8_t **raw) {
	size_t pos = n; // the mode bytes come first
	auto take = [&](size_t bytes, uint8_t *&ptr) {
		if (bytes > limit - pos) return false;
		ptr = base + pos;
		pos += bytes;
		return true;
	};
	for (int m = 0; m < 8; m++) {
		const bc7_detail::ModeInfo &mi = bc7_detail::kModes[m];
		ModeStreams &s = ms[m];
		s.count = counts[m];
		s.ep_per_block = size_t(mi.ab ? 4 : 3) * mi.ns * 2;
		s.has_pbits = mi.epb || mi.spb;
		s.nsets = mi.ib2 ? 2 : 1;
		if (!s.count) continue;
		const size_t c = s.count;
		if ((mi.pb && !take(c, s.part)) || (mi.rb && !take(c, s.rot)) || (mi.isb && !take(c, s.isel)) || !take(c * s.ep_per_block, s.ep) ||
				(s.has_pbits && !take(c, s.pbits)) || !take(c * 16, s.idx[0]) || (s.nsets == 2 && !take(c * 16, s.idx[1]))) {
			return SIZE_MAX;
		}
	}
	if (counts[8] > (limit - pos) / 16) return SIZE_MAX;
	*raw = base + pos;
	pos += counts[8] * 16;
	return pos;
}

// Copy of bc7_detail::kModes that the compiler can use as constants (tests/xt_test.cpp checks that they agree).
constexpr bc7_detail::ModeInfo kMI[8] = {
	{ 3, 4, 0, 0, 4, 0, 1, 0, 3, 0 },
	{ 2, 6, 0, 0, 6, 0, 0, 1, 3, 0 },
	{ 3, 6, 0, 0, 5, 0, 0, 0, 2, 0 },
	{ 2, 6, 0, 0, 7, 0, 1, 0, 2, 0 },
	{ 1, 0, 2, 1, 5, 6, 0, 0, 2, 3 },
	{ 1, 0, 2, 0, 7, 8, 0, 0, 2, 2 },
	{ 1, 0, 0, 0, 7, 7, 1, 0, 4, 0 },
	{ 2, 6, 0, 0, 5, 5, 1, 0, 2, 0 },
};


// The indices of one set as bytes <-> as the bit run of the block. Pixels that are the anchor of their subset have
// one bit less (the top one is implied). Packing as if every index had W bits and then removing / inserting the
// anchor bits keeps all shifts constant, and the only data dependent steps are at most three bit deletions.
template <int W, int NS>
inline uint64_t idx_pack(const uint8_t *src, int part) {
	uint64_t u = 0;
	for (int px = 0; px < 16; px++) u |= uint64_t(src[px] & ((1u << W) - 1)) << (W * px);
	const AnchorTables &t = anchors();
	const uint8_t *a = NS == 1 ? nullptr : NS == 2 ? t.px2[part & 63] : t.px3[part & 63];
	for (int i = NS - 1; i >= 0; i--) {
		const int q = W * (NS == 1 ? 0 : a[i]) + W - 1; // the top bit of the anchor pixel
		u = (u & ((uint64_t(1) << q) - 1)) | ((u >> 1) & ~((uint64_t(1) << q) - 1));
	}
	return u;
}
template <int W, int NS>
inline void idx_unpack(uint64_t bits, uint8_t *dst, int part) {
	const AnchorTables &t = anchors();
	const uint8_t *a = NS == 1 ? nullptr : NS == 2 ? t.px2[part & 63] : t.px3[part & 63];
	for (int i = 0; i < NS; i++) {
		const int q = W * (NS == 1 ? 0 : a[i]) + W - 1;
		bits = (bits & ((uint64_t(1) << q) - 1)) | ((bits & ~((uint64_t(1) << q) - 1)) << 1);
	}
	for (int px = 0; px < 16; px++) dst[px] = uint8_t((bits >> (W * px)) & ((1u << W) - 1));
}
template <int Mode, int Set>
constexpr int idx_width() { return Set == 0 ? kMI[Mode].ib : kMI[Mode].ib2; }
template <int Mode, int Set>
inline void idx_fwd_set(Rd &r, uint8_t *dst, int part) {
	constexpr int W = idx_width<Mode, Set>();
	constexpr int NS = Set == 0 ? kMI[Mode].ns : 1;
	constexpr int total = 16 * W - NS;
	idx_unpack<W, NS>(r.get(total), dst, part);
}
template <int Mode, int Set>
inline void idx_inv_set(Wr &w, const uint8_t *src, int part) {
	constexpr int W = idx_width<Mode, Set>();
	constexpr int NS = Set == 0 ? kMI[Mode].ns : 1;
	w.put(idx_pack<W, NS>(src, part), 16 * W - NS);
}

template <int Mode>
inline void bc7_fwd_block(const uint8_t *blk, ModeStreams &s, size_t k, void *) {
	constexpr bc7_detail::ModeInfo mi = kMI[Mode];
	constexpr int ne = mi.ns * 2;
	Rd r;
	r.load(blk);
	r.pos = Mode + 1;
	const int part = int(r.get(mi.pb));
	if (mi.pb) s.part[k] = uint8_t(part);
	if (mi.rb) s.rot[k] = uint8_t(r.get(mi.rb));
	if (mi.isb) s.isel[k] = uint8_t(r.get(mi.isb));
	uint8_t *ep = s.ep + k * (size_t(mi.ab ? 4 : 3) * ne);
	for (int c = 0; c < 3; c++)
		for (int e = 0; e < ne; e++) *ep++ = uint8_t(r.get(mi.cb));
	if (mi.ab)
		for (int e = 0; e < ne; e++) *ep++ = uint8_t(r.get(mi.ab));
	if (mi.epb || mi.spb) {
		uint8_t pb = 0;
		if (mi.epb)
			for (int e = 0; e < ne; e++) pb = uint8_t(pb << 1 | r.get(1));
		if (mi.spb)
			for (int e = 0; e < mi.ns; e++) pb = uint8_t(pb << 1 | r.get(1));
		s.pbits[k] = pb;
	}
	idx_fwd_set<Mode, 0>(r, s.idx[0] + k * 16, part);
	if constexpr (mi.ib2) idx_fwd_set<Mode, 1>(r, s.idx[1] + k * 16, part);
}

template <int Mode>
inline void bc7_inv_block(uint8_t *blk, const ModeStreams &s, size_t k) {
	constexpr bc7_detail::ModeInfo mi = kMI[Mode];
	constexpr int ne = mi.ns * 2;
	Wr w;
	w.put(1u << Mode, Mode + 1);
	const int part = mi.pb ? s.part[k] & ((1 << mi.pb) - 1) : 0;
	w.put(uint32_t(part), mi.pb);
	if (mi.rb) w.put(s.rot[k], mi.rb);
	if (mi.isb) w.put(s.isel[k], mi.isb);
	const uint8_t *ep = s.ep + k * (size_t(mi.ab ? 4 : 3) * ne);
	for (int c = 0; c < 3; c++)
		for (int e = 0; e < ne; e++) w.put(*ep++, mi.cb);
	if (mi.ab)
		for (int e = 0; e < ne; e++) w.put(*ep++, mi.ab);
	if (mi.epb || mi.spb) {
		const uint8_t pb = s.pbits[k];
		constexpr int nb = (mi.epb ? ne : 0) + (mi.spb ? mi.ns : 0);
		for (int j = 0; j < nb; j++) w.put((pb >> (nb - 1 - j)) & 1, 1);
	}
	idx_inv_set<Mode, 0>(w, s.idx[0] + k * 16, part);
	if constexpr (mi.ib2) idx_inv_set<Mode, 1>(w, s.idx[1] + k * 16, part);
	w.store(blk);
}

size_t bc7_fwd(const uint8_t *in, size_t n, uint8_t *out) {
	size_t counts[9] = {};
	for (size_t i = 0; i < n; i++) {
		const uint8_t b0 = in[i * 16];
		int mode = 8;
		if (b0) {
			mode = 0;
			while (!((b0 >> mode) & 1)) mode++;
		}
		out[i] = uint8_t(mode);
		counts[mode]++;
	}
	ModeStreams ms[8];
	uint8_t *raw = nullptr;
	const size_t total = bc7_layout(counts, n, out, SIZE_MAX / 2, ms, &raw);
	size_t at[8] = {};
	size_t raw_at = 0;
	for (size_t i = 0; i < n; i++) {
		const uint8_t *blk = in + i * 16;
		const int mode = out[i];
		const size_t k = mode < 8 ? at[mode]++ : 0;
		switch (mode) {
			case 0: bc7_fwd_block<0>(blk, ms[0], k, nullptr); break;
			case 1: bc7_fwd_block<1>(blk, ms[1], k, nullptr); break;
			case 2: bc7_fwd_block<2>(blk, ms[2], k, nullptr); break;
			case 3: bc7_fwd_block<3>(blk, ms[3], k, nullptr); break;
			case 4: bc7_fwd_block<4>(blk, ms[4], k, nullptr); break;
			case 5: bc7_fwd_block<5>(blk, ms[5], k, nullptr); break;
			case 6: bc7_fwd_block<6>(blk, ms[6], k, nullptr); break;
			case 7: bc7_fwd_block<7>(blk, ms[7], k, nullptr); break;
			default: memcpy(raw + raw_at++ * 16, blk, 16); break;
		}
	}
	return total;
}

bool bc7_inv(const uint8_t *in, size_t in_size, size_t n, uint8_t *out) {
	if (n > in_size) return false;
	size_t counts[9] = {};
	for (size_t i = 0; i < n; i++) {
		if (in[i] > 8) return false;
		counts[in[i]]++;
	}
	ModeStreams ms[8];
	uint8_t *raw = nullptr;
	// The layout code takes a mutable base pointer; the input is only read through the stream pointers.
	const size_t total = bc7_layout(counts, n, const_cast<uint8_t *>(in), in_size, ms, &raw);
	if (total != in_size) return false;
	size_t at[8] = {};
	size_t raw_at = 0;
	for (size_t i = 0; i < n; i++) {
		const int mode = in[i];
		uint8_t *blk = out + i * 16;
		const size_t k = mode < 8 ? at[mode]++ : 0;
		switch (mode) {
			case 0: bc7_inv_block<0>(blk, ms[0], k); break;
			case 1: bc7_inv_block<1>(blk, ms[1], k); break;
			case 2: bc7_inv_block<2>(blk, ms[2], k); break;
			case 3: bc7_inv_block<3>(blk, ms[3], k); break;
			case 4: bc7_inv_block<4>(blk, ms[4], k); break;
			case 5: bc7_inv_block<5>(blk, ms[5], k); break;
			case 6: bc7_inv_block<6>(blk, ms[6], k); break;
			case 7: bc7_inv_block<7>(blk, ms[7], k); break;
			default: memcpy(blk, raw + raw_at++ * 16, 16); break;
		}
	}
	return true;
}

#endif // NOAC_XT_NO_BC7

} // namespace

size_t max_transformed_size(Kind k, size_t n) {
	if (k != Kind::BC7) return n * block_bytes(k);
#ifdef NOAC_XT_NO_BC7
	return 0;
#else
	// mode byte + part + rot + isel + 12 endpoint bytes at most (mode 0: 3 subsets x 2 x 3 channels = 18) + p-bits + 32 indices
	return n * (1 + 1 + 1 + 1 + 18 + 1 + 32) + 16;
#endif
}

size_t forward(Kind k, const uint8_t *in, size_t n, uint8_t *out) {
	switch (k) {
		case Kind::BC1: bc1_fwd<8, 0>(in, n, out); return n * 8;
		case Kind::BC4: planes_fwd<8, 0, 8>(in, n, out); return n * 8;
		case Kind::BC5: planes_fwd<16, 0, 16>(in, n, out); return n * 16;
		case Kind::BC3:
			planes_fwd<16, 0, 8>(in, n, out);
			bc1_fwd<16, 8>(in, n, out + 8 * n);
			return n * 16;
		case Kind::ETC2_RGB: etc_fwd<8, 0>(in, n, out); return n * 8;
		case Kind::ETC2_RGBA:
			planes_fwd<16, 0, 8>(in, n, out);
			etc_fwd<16, 8>(in, n, out + 8 * n);
			return n * 16;
#ifndef NOAC_XT_NO_BC7
		case Kind::BC7: return bc7_fwd(in, n, out);
#else
		case Kind::BC7: return 0;
#endif
	}
	return 0;
}

bool inverse(Kind k, const uint8_t *in, size_t in_size, size_t n, uint8_t *out) {
	const size_t bb = block_bytes(k);
	if (!bb) return false;
#ifndef NOAC_XT_NO_BC7
	if (k == Kind::BC7) return bc7_inv(in, in_size, n, out);
#endif
	if (n > SIZE_MAX / bb || in_size != n * bb) return false;
	switch (k) {
		case Kind::BC1: bc1_inv<8, 0>(in, n, out); break;
		case Kind::BC4: planes_inv<8, 0, 8>(in, n, out); break;
		case Kind::BC5: planes_inv<16, 0, 16>(in, n, out); break;
		case Kind::BC3:
			planes_inv<16, 0, 8>(in, n, out);
			bc1_inv<16, 8>(in + 8 * n, n, out);
			break;
		case Kind::ETC2_RGB: etc_inv<8, 0>(in, n, out); break;
		case Kind::ETC2_RGBA:
			planes_inv<16, 0, 8>(in, n, out);
			etc_inv<16, 8>(in + 8 * n, n, out);
			break;
		default: return false;
	}
	return true;
}

// ---- chunks: one codec frame per stream ("slot") of the transformed data ---------------------------------------

namespace {

constexpr int kMaxSlots = 64;
struct Slots {
	int count = 0;
	size_t size[kMaxSlots] = {};
	size_t off[kMaxSlots] = {};
};

void finish_offsets(Slots &s) {
	size_t pos = 0;
	for (int i = 0; i < s.count; i++) {
		s.off[i] = pos;
		pos += s.size[i];
	}
}

// Streams of the fixed layouts (sizes depend on the block count only).
bool fixed_slots(Kind k, size_t n, Slots &s) {
	auto add = [&](size_t size) { s.size[s.count++] = size; };
	auto bc1 = [&]() { add(2 * n); add(2 * n); add(4 * n); };
	switch (k) {
		case Kind::BC1: bc1(); break;
		case Kind::BC4: for (int i = 0; i < 8; i++) add(n); break;
		case Kind::BC5: for (int i = 0; i < 16; i++) add(n); break;
		case Kind::BC3: for (int i = 0; i < 8; i++) add(n); bc1(); break;
		case Kind::ETC2_RGB: add(4 * n); for (int i = 0; i < 4; i++) add(n); break;
		case Kind::ETC2_RGBA: for (int i = 0; i < 8; i++) add(n); add(4 * n); for (int i = 0; i < 4; i++) add(n); break;
		default: return false;
	}
	finish_offsets(s);
	return true;
}

#ifndef NOAC_XT_NO_BC7
constexpr int kBc7Slots = 1 + 8 * 7 + 1;

// BC7: slot 0 holds the n mode bytes; then seven slots per mode (part, rot, isel, endpoints, p-bits, indices 0 and 1),
// then the raw blocks. The order is the order of bc7_layout().
bool bc7_slots(size_t n, const uint8_t *modes, Slots &s) {
	size_t counts[9] = {};
	for (size_t i = 0; i < n; i++) {
		if (modes[i] > 8) return false;
		counts[modes[i]]++;
	}
	s.count = kBc7Slots;
	s.size[0] = n;
	for (int m = 0; m < 8; m++) {
		const bc7_detail::ModeInfo &mi = kMI[m];
		const size_t c = counts[m];
		size_t *z = &s.size[1 + m * 7];
		z[0] = mi.pb ? c : 0;
		z[1] = mi.rb ? c : 0;
		z[2] = mi.isb ? c : 0;
		z[3] = c * size_t(mi.ab ? 4 : 3) * mi.ns * 2;
		z[4] = (mi.epb || mi.spb) ? c : 0;
		z[5] = c * 16;
		z[6] = mi.ib2 ? c * 16 : 0;
	}
	s.size[kBc7Slots - 1] = counts[8] * 16;
	finish_offsets(s);
	return true;
}

#endif // NOAC_XT_NO_BC7

void put_varint(uint8_t *&p, size_t v) {
	while (v >= 128) {
		*p++ = uint8_t(v | 128);
		v >>= 7;
	}
	*p++ = uint8_t(v);
}
bool get_varint(const uint8_t *&p, const uint8_t *end, size_t &v) {
	v = 0;
	for (int shift = 0; shift < 35; shift += 7) {
		if (p >= end) return false;
		const uint8_t b = *p++;
		v |= size_t(b & 127) << shift;
		if (!(b & 128)) return true;
	}
	return false;
}

} // namespace

bool tables_agree() {
#ifndef NOAC_XT_NO_BC7
	for (int m = 0; m < 8; m++) {
		const bc7_detail::ModeInfo &a = bc7_detail::kModes[m], &b = kMI[m];
		if (a.ns != b.ns || a.pb != b.pb || a.rb != b.rb || a.isb != b.isb || a.cb != b.cb || a.ab != b.ab || a.epb != b.epb || a.spb != b.spb || a.ib != b.ib || a.ib2 != b.ib2) return false;
	}
#endif
	return true;
}

size_t encode_scratch_size(Kind k, size_t n, size_t out_cap) { return max_transformed_size(k, n) + out_cap; }

size_t encode_chunk(const Codec &c, Kind k, const uint8_t *in, size_t n, uint8_t *out, size_t out_cap, uint8_t *scratch) {
	const size_t bb = block_bytes(k);
	if (!bb || !c.compress || out_cap < 6 || n == 0 || n > (SIZE_MAX / 64)) return SIZE_MAX;
	const size_t plain = c.compress(c.ctx, out + 1, out_cap - 1, in, n * bb);

	// The transformed chunk is built in the scratch space behind the transformed bytes.
	const size_t tsize = forward(k, in, n, scratch);
	Slots s;
#ifndef NOAC_XT_NO_BC7
	if (k == Kind::BC7 ? !bc7_slots(n, scratch, s) : !fixed_slots(k, n, s)) return SIZE_MAX;
#else
	if (!fixed_slots(k, n, s)) return SIZE_MAX;
#endif
	uint8_t *tmp = scratch + max_transformed_size(k, n); // out_cap bytes
	uint8_t *table = tmp;
	uint8_t *body = tmp + 6 * kMaxSlots; // frames; the table is at most 5 bytes per slot
	size_t body_size = 0;
	bool failed = out_cap < 6 * kMaxSlots + 16;
	uint8_t *tp = table;
	for (int i = 0; i < s.count && !failed; i++) {
		if (s.size[i] == 0) {
			put_varint(tp, 0);
			continue;
		}
		const uint8_t *src = scratch + s.off[i];
		size_t cap = out_cap - 6 * kMaxSlots - body_size;
		size_t z = cap > 0 ? c.compress(c.ctx, body + body_size, cap, src, s.size[i]) : SIZE_MAX;
		if (z == SIZE_MAX) {
			failed = true;
		} else if (z >= s.size[i]) { // not worth a frame: stored as is
			if (s.size[i] > cap) failed = true;
			else {
				memcpy(body + body_size, src, s.size[i]);
				put_varint(tp, s.size[i] * 2 + 1);
				body_size += s.size[i];
			}
		} else {
			put_varint(tp, z * 2);
			body_size += z;
		}
	}
	(void)tsize;
	const size_t table_size = size_t(tp - table);
	if (!failed && (plain == SIZE_MAX || 1 + table_size + body_size < plain + 1)) {
		if (1 + table_size + body_size > out_cap) return SIZE_MAX;
		out[0] = 1;
		memmove(out + 1, table, table_size);
		memmove(out + 1 + table_size, body, body_size);
		return 1 + table_size + body_size;
	}
	if (plain == SIZE_MAX) return SIZE_MAX;
	out[0] = 0;
	return plain + 1;
}

bool decode_chunk(const Codec &c, Kind k, const uint8_t *chunk, size_t size, size_t n, uint8_t *out, uint8_t *scratch) {
	const size_t bb = block_bytes(k);
	if (!bb || !c.decompress || size < 1 || n == 0 || n > (SIZE_MAX / 64)) return false;
	const size_t raw = n * bb;
	if (chunk[0] == 0) return c.decompress(c.ctx, out, raw, chunk + 1, size - 1) == raw;
	if (chunk[0] != 1) return false;
	const uint8_t *p = chunk + 1, *end = chunk + size;
	Slots s;
	size_t packed[kMaxSlots] = {};
	int nslots;
#ifndef NOAC_XT_NO_BC7
	if (k == Kind::BC7) {
		nslots = kBc7Slots;
	} else
#endif
	{
		if (!fixed_slots(k, n, s)) return false;
		nslots = s.count;
	}
	size_t packed_total = 0;
	for (int i = 0; i < nslots; i++) {
		if (!get_varint(p, end, packed[i])) return false;
		packed_total += packed[i] >> 1;
		if (packed_total > size) return false;
	}
	if (packed_total != size_t(end - p)) return false;
	const size_t limit = max_transformed_size(k, n);
	(void)limit;
	size_t transformed = 0;
	for (int i = 0; i < nslots; i++) {
#ifndef NOAC_XT_NO_BC7
		if (k == Kind::BC7 && i == 1) {
			if (!bc7_slots(n, scratch, s)) return false;
			if (s.off[s.count - 1] + s.size[s.count - 1] > limit) return false;
		}
		if (k == Kind::BC7 && i == 0) {
			s.size[0] = n; // the mode bytes: offset 0
			s.off[0] = 0;
		}
#endif
		const size_t z = packed[i] >> 1;
		if (s.size[i] == 0) {
			if (z != 0) return false;
			continue;
		}
		uint8_t *dst = scratch + s.off[i];
		if (packed[i] & 1) {
			if (z != s.size[i]) return false;
			memcpy(dst, p, z);
		} else if (c.decompress(c.ctx, dst, s.size[i], p, z) != s.size[i]) {
			return false;
		}
		p += z;
		transformed = s.off[i] + s.size[i];
	}
	(void)transformed;
	return inverse(k, scratch, k == Kind::BC7 ? s.off[s.count - 1] + s.size[s.count - 1] : n * bb, n, out);
}

} // namespace noac::xt
