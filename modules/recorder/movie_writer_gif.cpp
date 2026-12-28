/**************************************************************************/
/*  movie_writer_gif.cpp                                                  */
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

#include "movie_writer_gif.h"

#include "core/config/project_settings.h"

#include <algorithm>

void MovieWriterGIF::get_supported_extensions(List<String> *r_extensions) const {
	r_extensions->push_back("gif");
}

bool MovieWriterGIF::handles_file(const String &p_path) const {
	return p_path.has_extension("gif");
}

namespace {
struct ColorBox {
	// Histogram bins (5 bits per channel) of this box.
	LocalVector<uint32_t> bins;
	uint64_t total = 0;
	int min_c[3] = { 31, 31, 31 };
	int max_c[3] = { 0, 0, 0 };
};
} // namespace

// Median cut on a 5 bit per channel histogram, weighted by pixel count.
void MovieWriterGIF::build_palette(const uint8_t *p_rgba, Palette &r_palette) const {
	const int64_t pixels = int64_t(size.width) * size.height;
	LocalVector<uint32_t> hist;
	hist.resize(32768);
	for (uint32_t &h : hist) {
		h = 0;
	}
	// Sample at most about 1 million pixels: the palette does not need more.
	const int64_t stride = MAX(int64_t(1), pixels / 1000000);
	for (int64_t i = 0; i < pixels; i += stride) {
		const uint8_t *p = p_rgba + i * 4;
		hist[((p[0] >> 3) << 10) | ((p[1] >> 3) << 5) | (p[2] >> 3)]++;
	}

	LocalVector<ColorBox> boxes;
	{
		ColorBox all;
		for (uint32_t i = 0; i < 32768; i++) {
			if (hist[i]) {
				all.bins.push_back(i);
				all.total += hist[i];
				const int c[3] = { int(i >> 10), int((i >> 5) & 31), int(i & 31) };
				for (int k = 0; k < 3; k++) {
					all.min_c[k] = MIN(all.min_c[k], c[k]);
					all.max_c[k] = MAX(all.max_c[k], c[k]);
				}
			}
		}
		boxes.push_back(all);
	}

	while (int(boxes.size()) < max_colors) {
		// Split the box with the largest range times population (and more than one color).
		int best = -1;
		double best_score = 0;
		for (uint32_t b = 0; b < boxes.size(); b++) {
			if (boxes[b].bins.size() < 2) {
				continue;
			}
			int range = 0;
			for (int k = 0; k < 3; k++) {
				range = MAX(range, boxes[b].max_c[k] - boxes[b].min_c[k]);
			}
			const double score = double(range + 1) * Math::sqrt(double(boxes[b].total));
			if (score > best_score) {
				best_score = score;
				best = b;
			}
		}
		if (best < 0) {
			break;
		}
		ColorBox box = boxes[best];
		int axis = 0;
		for (int k = 1; k < 3; k++) {
			if (box.max_c[k] - box.min_c[k] > box.max_c[axis] - box.min_c[axis]) {
				axis = k;
			}
		}
		const int shift = axis == 0 ? 10 : (axis == 1 ? 5 : 0);
		std::sort(box.bins.ptr(), box.bins.ptr() + box.bins.size(), [shift](uint32_t a, uint32_t b) {
			return ((a >> shift) & 31) < ((b >> shift) & 31);
		});
		uint64_t half = box.total / 2, acc = 0;
		uint32_t cut = 1;
		for (uint32_t i = 0; i < box.bins.size(); i++) {
			acc += hist[box.bins[i]];
			if (acc >= half) {
				cut = CLAMP(i + 1, uint32_t(1), uint32_t(box.bins.size() - 1));
				break;
			}
		}
		ColorBox a, b2;
		for (uint32_t i = 0; i < box.bins.size(); i++) {
			ColorBox &dst = i < cut ? a : b2;
			const uint32_t bin = box.bins[i];
			dst.bins.push_back(bin);
			dst.total += hist[bin];
			const int c[3] = { int(bin >> 10), int((bin >> 5) & 31), int(bin & 31) };
			for (int k = 0; k < 3; k++) {
				dst.min_c[k] = MIN(dst.min_c[k], c[k]);
				dst.max_c[k] = MAX(dst.max_c[k], c[k]);
			}
		}
		boxes[best] = a;
		boxes.push_back(b2);
	}

	r_palette.count = boxes.size();
	for (uint32_t b = 0; b < boxes.size(); b++) {
		double sum[3] = { 0, 0, 0 };
		for (uint32_t bin : boxes[b].bins) {
			const double n = hist[bin];
			sum[0] += n * double(bin >> 10);
			sum[1] += n * double((bin >> 5) & 31);
			sum[2] += n * double(bin & 31);
		}
		const double t = MAX(1.0, double(boxes[b].total));
		for (int k = 0; k < 3; k++) {
			// Bin center back to 8 bit.
			r_palette.rgb[b][k] = uint8_t(CLAMP(int(sum[k] / t * 8.0 + 4.0), 0, 255));
		}
	}
}

void MovieWriterGIF::write_lzw(const uint8_t *p_indices, size_t p_count, int p_min_code_size) {
	const int clear_code = 1 << p_min_code_size;
	const int end_code = clear_code + 1;
	LocalVector<uint8_t> out;
	out.reserve(p_count / 2 + 64);

	uint32_t bit_buffer = 0;
	int bit_count = 0;
	auto emit = [&](int p_code, int p_bits) {
		bit_buffer |= uint32_t(p_code) << bit_count;
		bit_count += p_bits;
		while (bit_count >= 8) {
			out.push_back(bit_buffer & 0xff);
			bit_buffer >>= 8;
			bit_count -= 8;
		}
	};

	// Dictionary: open addressing hash from (prefix code, next byte) to code.
	const int hash_size = 1 << 14;
	LocalVector<int32_t> hash_key;
	LocalVector<int16_t> hash_val;
	hash_key.resize(hash_size);
	hash_val.resize(hash_size);
	auto reset = [&]() {
		for (int i = 0; i < hash_size; i++) {
			hash_key[i] = -1;
		}
	};
	reset();

	int code_size = p_min_code_size + 1;
	int next_code = end_code + 1;
	emit(clear_code, code_size);

	int prefix = p_indices[0];
	for (size_t i = 1; i < p_count; i++) {
		const int c = p_indices[i];
		const int32_t key = (prefix << 8) | c;
		uint32_t h = (uint32_t(key) * 2654435761u) >> 18;
		bool found = false;
		while (hash_key[h] != -1) {
			if (hash_key[h] == key) {
				prefix = hash_val[h];
				found = true;
				break;
			}
			h = (h + 1) & (hash_size - 1);
		}
		if (found) {
			continue;
		}
		emit(prefix, code_size);
		if (next_code < 4096) {
			hash_key[h] = key;
			hash_val[h] = next_code;
			if (next_code == (1 << code_size) && code_size < 12) {
				code_size++;
			}
			next_code++;
		} else {
			emit(clear_code, code_size);
			reset();
			code_size = p_min_code_size + 1;
			next_code = end_code + 1;
		}
		prefix = c;
	}
	emit(prefix, code_size);
	emit(end_code, code_size);
	if (bit_count > 0) {
		out.push_back(bit_buffer & 0xff);
	}

	for (size_t off = 0; off < out.size(); off += 255) {
		const uint8_t n = MIN(size_t(255), out.size() - off);
		f->store_8(n);
		f->store_buffer(out.ptr() + off, n);
	}
	f->store_8(0);
}

Error MovieWriterGIF::write_begin(const Size2i &p_movie_size, uint32_t p_fps, const String &p_base_path) {
	path = p_base_path.get_basename() + ".gif";
	if (path.is_relative_path()) {
		path = "res://" + path;
	}
	ERR_FAIL_COND_V_MSG(p_movie_size.width > 65535 || p_movie_size.height > 65535, ERR_INVALID_PARAMETER, "GIF images can be 65535 pixels wide and high at most.");
	f = FileAccess::open(path, FileAccess::WRITE);
	ERR_FAIL_COND_V_MSG(f.is_null(), ERR_CANT_OPEN, vformat("Can't write %s.", path));
	size = p_movie_size;
	fps = p_fps;
	// A delay is stored in hundredths of a second, and viewers treat anything below 2 as 10. 50 frames per second is the limit.
	step = MAX(1u, (fps + 49) / 50);
	input_frames = 0;
	written_frames = 0;
	delay_cs_done = 0;
	previous.clear();

	f->store_buffer((const uint8_t *)"GIF89a", 6);
	f->store_16(size.width);
	f->store_16(size.height);
	f->store_8(0x70); // No global color table, 8 bit color resolution.
	f->store_8(0); // Background color.
	f->store_8(0); // Pixel aspect ratio.
	// Looping: 0 loops forever.
	f->store_8(0x21);
	f->store_8(0xff);
	f->store_8(11);
	f->store_buffer((const uint8_t *)"NETSCAPE2.0", 11);
	f->store_8(3);
	f->store_8(1);
	f->store_16(loops);
	f->store_8(0);
	return OK;
}

Error MovieWriterGIF::write_frame(const Ref<Image> &p_image, const int32_t *p_audio_data) {
	ERR_FAIL_COND_V(f.is_null(), ERR_UNCONFIGURED);
	if ((input_frames++ % step) != 0) {
		return OK;
	}

	Ref<Image> img = p_image;
	if (img->get_format() != Image::FORMAT_RGBA8) {
		img = img->duplicate();
		img->convert(Image::FORMAT_RGBA8);
	}
	const uint8_t *rgba = img->ptr();
	const int w = size.width;
	const int h = size.height;
	const int64_t pixels = int64_t(w) * h;

	Palette pal;
	build_palette(rgba, pal);
	const bool use_transparency = !previous.is_empty();
	const int transparent_index = use_transparency ? 255 : -1;
	if (use_transparency && pal.count > 255) {
		pal.count = 255;
	}
	// Palette entries to 15 bit nearest-index lookup.
	LocalVector<uint8_t> lookup;
	lookup.resize(32768);
	for (int i = 0; i < 32768; i++) {
		const int r = ((i >> 10) << 3) + 4, g = (((i >> 5) & 31) << 3) + 4, b = ((i & 31) << 3) + 4;
		int best = 0;
		int best_d = INT32_MAX;
		for (int c = 0; c < pal.count; c++) {
			const int dr = r - pal.rgb[c][0], dg = g - pal.rgb[c][1], db = b - pal.rgb[c][2];
			const int d = dr * dr * 3 + dg * dg * 4 + db * db * 2; // Eyes are most sensitive to green.
			if (d < best_d) {
				best_d = d;
				best = c;
			}
		}
		lookup[i] = best;
	}

	indices.resize(pixels);
	if (dither) {
		work.resize(pixels * 3 * 2);
		int16_t *wk = reinterpret_cast<int16_t *>(work.ptr());
		for (int64_t i = 0; i < pixels; i++) {
			for (int k = 0; k < 3; k++) {
				wk[i * 3 + k] = int16_t(rgba[i * 4 + k] * 16);
			}
		}
		for (int y = 0; y < h; y++) {
			const bool left_to_right = (y & 1) == 0;
			for (int xi = 0; xi < w; xi++) {
				const int x = left_to_right ? xi : w - 1 - xi;
				const int64_t i = int64_t(y) * w + x;
				int v[3];
				for (int k = 0; k < 3; k++) {
					v[k] = CLAMP(int(wk[i * 3 + k]), 0, 255 * 16);
				}
				const uint8_t idx = lookup[((v[0] >> 7) << 10) | ((v[1] >> 7) << 5) | (v[2] >> 7)];
				indices[i] = idx;
				for (int k = 0; k < 3; k++) {
					const int err = v[k] - pal.rgb[idx][k] * 16;
					const int dir = left_to_right ? 1 : -1;
					if (x + dir >= 0 && x + dir < w) {
						wk[(i + dir) * 3 + k] = int16_t(CLAMP(wk[(i + dir) * 3 + k] + err * 7 / 16, -32000, 32000));
					}
					if (y + 1 < h) {
						const int64_t below = i + w;
						if (x - dir >= 0 && x - dir < w) {
							wk[(below - dir) * 3 + k] = int16_t(CLAMP(wk[(below - dir) * 3 + k] + err * 3 / 16, -32000, 32000));
						}
						wk[below * 3 + k] = int16_t(CLAMP(wk[below * 3 + k] + err * 5 / 16, -32000, 32000));
						if (x + dir >= 0 && x + dir < w) {
							wk[(below + dir) * 3 + k] = int16_t(CLAMP(wk[(below + dir) * 3 + k] + err * 1 / 16, -32000, 32000));
						}
					}
				}
			}
		}
	} else {
		for (int64_t i = 0; i < pixels; i++) {
			const uint8_t *p = rgba + i * 4;
			indices[i] = lookup[((p[0] >> 3) << 10) | ((p[1] >> 3) << 5) | (p[2] >> 3)];
		}
	}

	// Changed rectangle against the previous stored frame. Unchanged pixels become transparent.
	int x0 = 0, y0 = 0, x1 = w - 1, y1 = h - 1;
	LocalVector<uint8_t> decoded;
	decoded.resize(pixels * 3);
	for (int64_t i = 0; i < pixels; i++) {
		for (int k = 0; k < 3; k++) {
			decoded[i * 3 + k] = pal.rgb[indices[i]][k];
		}
	}
	if (use_transparency) {
		x0 = w;
		y0 = h;
		x1 = -1;
		y1 = -1;
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				const int64_t i = int64_t(y) * w + x;
				const int dr = int(decoded[i * 3]) - previous[i * 3];
				const int dg = int(decoded[i * 3 + 1]) - previous[i * 3 + 1];
				const int db = int(decoded[i * 3 + 2]) - previous[i * 3 + 2];
				if (dr * dr + dg * dg + db * db <= diff_threshold) {
					indices[i] = transparent_index;
					// The viewer keeps showing the previous pixel.
					for (int k = 0; k < 3; k++) {
						decoded[i * 3 + k] = previous[i * 3 + k];
					}
				} else {
					x0 = MIN(x0, x);
					x1 = MAX(x1, x);
					y0 = MIN(y0, y);
					y1 = MAX(y1, y);
				}
			}
		}
		if (x1 < 0) {
			// Nothing changed: store one transparent pixel so the frame time still passes.
			x0 = x1 = y0 = y1 = 0;
		}
	}
	previous = decoded;

	const int rw = x1 - x0 + 1;
	const int rh = y1 - y0 + 1;
	LocalVector<uint8_t> region;
	region.resize(int64_t(rw) * rh);
	for (int y = 0; y < rh; y++) {
		memcpy(region.ptr() + int64_t(y) * rw, indices.ptr() + int64_t(y + y0) * w + x0, rw);
	}

	// Delay in hundredths of a second, rounded so that the total stays exact over time.
	written_frames++;
	// This frame is shown until the next stored one, that is for `step` input frames.
	const uint64_t target = (uint64_t(input_frames - 1 + step) * 100 + fps / 2) / fps;
	const uint64_t delay = MAX(uint64_t(2), target - delay_cs_done);
	delay_cs_done += delay;

	f->store_8(0x21); // Graphic control extension.
	f->store_8(0xf9);
	f->store_8(4);
	f->store_8((1 << 2) | (use_transparency ? 1 : 0)); // Disposal: do not dispose; transparent color flag.
	f->store_16(delay);
	f->store_8(use_transparency ? transparent_index : 0);
	f->store_8(0);

	f->store_8(0x2c); // Image descriptor with a local color table of 256 entries.
	f->store_16(x0);
	f->store_16(y0);
	f->store_16(rw);
	f->store_16(rh);
	f->store_8(0x80 | 7);
	for (int c = 0; c < 256; c++) {
		if (c < pal.count) {
			f->store_buffer(pal.rgb[c], 3);
		} else {
			f->store_8(0);
			f->store_8(0);
			f->store_8(0);
		}
	}
	f->store_8(8);
	write_lzw(region.ptr(), region.size(), 8);
	return OK;
}

void MovieWriterGIF::write_end() {
	if (f.is_valid()) {
		f->store_8(0x3b);
		f.unref();
	}
}

MovieWriterGIF::MovieWriterGIF() {
	dither = GLOBAL_DEF("editor/movie_writer/gif/dither", true);
	loops = MAX(0, int(GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/animation_loops", PROPERTY_HINT_RANGE, "0,65535,1"), 0)));
	diff_threshold = int(GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/gif/change_threshold", PROPERTY_HINT_RANGE, "0,200,1"), 6));
}
