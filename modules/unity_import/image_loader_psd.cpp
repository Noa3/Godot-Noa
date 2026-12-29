/**************************************************************************/
/*  image_loader_psd.cpp                                                  */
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

#include "image_loader_psd.h"

#include "unity_import_report.h"

#include "core/io/file_access.h"

namespace {

struct Reader {
	const uint8_t *data;
	size_t size;
	size_t pos = 0;
	bool ok = true;

	uint32_t u(int p_bytes) {
		if (pos + p_bytes > size) {
			ok = false;
			return 0;
		}
		uint32_t v = 0;
		for (int i = 0; i < p_bytes; i++) {
			v = (v << 8) | data[pos++];
		}
		return v;
	}
	void skip(size_t p_bytes) {
		if (pos + p_bytes > size) {
			ok = false;
			pos = size;
			return;
		}
		pos += p_bytes;
	}
};

} // namespace

Error ImageLoaderPSD::decode(const Vector<uint8_t> &p_file, Ref<Image> r_image) {
	ERR_FAIL_COND_V(p_file.size() < 26, ERR_FILE_CORRUPT);
	Reader r;
	r.data = p_file.ptr();
	r.size = p_file.size();
	ERR_FAIL_COND_V_MSG(r.u(4) != 0x38425053, ERR_FILE_UNRECOGNIZED, "Not a Photoshop file."); // "8BPS"
	const uint32_t version = r.u(2);
	ERR_FAIL_COND_V_MSG(version != 1, ERR_UNAVAILABLE, "Large Photoshop files (.psb) are not supported.");
	r.skip(6);
	const int channels = r.u(2);
	const int height = r.u(4);
	const int width = r.u(4);
	const int depth = r.u(2);
	const int mode = r.u(2);
	ERR_FAIL_COND_V(!r.ok, ERR_FILE_CORRUPT);
	ERR_FAIL_COND_V_MSG(width <= 0 || height <= 0 || width > 16384 || height > 16384, ERR_FILE_CORRUPT, "Invalid Photoshop image size.");
	ERR_FAIL_COND_V_MSG(depth != 8 && depth != 16, ERR_UNAVAILABLE, "Only 8 and 16 bits per channel are supported in Photoshop files.");
	ERR_FAIL_COND_V_MSG(mode != 3 && mode != 1, ERR_UNAVAILABLE, "Only RGB and grayscale Photoshop files are supported.");
	const int color_channels = mode == 3 ? 3 : 1;
	ERR_FAIL_COND_V(channels < color_channels, ERR_FILE_CORRUPT);
	// Color mode data, image resources and the layer section are skipped; the merged image follows them.
	for (int i = 0; i < 3; i++) {
		r.skip(r.u(4));
	}
	ERR_FAIL_COND_V(!r.ok, ERR_FILE_CORRUPT);
	const int compression = r.u(2);
	ERR_FAIL_COND_V(!r.ok, ERR_FILE_CORRUPT);
	ERR_FAIL_COND_V_MSG(compression != 0 && compression != 1, ERR_UNAVAILABLE, "Unsupported compression in Photoshop file.");

	const int used = MIN(channels, color_channels + 1); // Colors and, if there is one, the alpha channel.
	const int bytes = depth / 8;
	const size_t plane = size_t(width) * height;
	Vector<uint8_t> planes; // One 8 bit plane per used channel (the high byte of 16 bit values).
	planes.resize(plane * used);
	uint8_t *pw = planes.ptrw();

	if (compression == 0) {
		for (int ch = 0; ch < channels; ch++) {
			const size_t channel_bytes = plane * bytes;
			if (ch >= used) {
				r.skip(channel_bytes);
				continue;
			}
			ERR_FAIL_COND_V(r.pos + channel_bytes > r.size, ERR_FILE_CORRUPT);
			for (size_t i = 0; i < plane; i++) {
				pw[ch * plane + i] = r.data[r.pos + i * bytes];
			}
			r.pos += channel_bytes;
		}
	} else {
		// PackBits: first the byte count of every scanline of every channel, then the scanlines.
		Vector<uint32_t> counts;
		counts.resize(size_t(channels) * height);
		for (int i = 0; i < counts.size(); i++) {
			counts.write[i] = r.u(2);
		}
		ERR_FAIL_COND_V(!r.ok, ERR_FILE_CORRUPT);
		Vector<uint8_t> line;
		line.resize(size_t(width) * bytes);
		for (int ch = 0; ch < channels; ch++) {
			for (int y = 0; y < height; y++) {
				const uint32_t count = counts[ch * height + y];
				ERR_FAIL_COND_V(r.pos + count > r.size, ERR_FILE_CORRUPT);
				if (ch < used) {
					const uint8_t *src = r.data + r.pos;
					const uint8_t *end = src + count;
					uint8_t *dst = line.ptrw();
					size_t out = 0;
					while (src < end && out < size_t(line.size())) {
						const int8_t n = int8_t(*src++);
						if (n >= 0) {
							for (int k = 0; k <= n && src < end && out < size_t(line.size()); k++) {
								dst[out++] = *src++;
							}
						} else if (n != -128 && src < end) {
							const uint8_t v = *src++;
							for (int k = 0; k < 1 - n && out < size_t(line.size()); k++) {
								dst[out++] = v;
							}
						}
					}
					ERR_FAIL_COND_V_MSG(out != size_t(line.size()), ERR_FILE_CORRUPT, "Corrupt PackBits data in Photoshop file.");
					for (int x = 0; x < width; x++) {
						pw[ch * plane + size_t(y) * width + x] = dst[x * bytes];
					}
				}
				r.pos += count;
			}
		}
	}

	const bool has_alpha = used > color_channels;
	Vector<uint8_t> pixels;
	pixels.resize(plane * (has_alpha ? 4 : 3));
	uint8_t *out = pixels.ptrw();
	for (size_t i = 0; i < plane; i++) {
		const uint8_t a = pw[0 * plane + i];
		const uint8_t g = color_channels == 3 ? pw[1 * plane + i] : a;
		const uint8_t b = color_channels == 3 ? pw[2 * plane + i] : a;
		const size_t o = i * (has_alpha ? 4 : 3);
		out[o] = a;
		out[o + 1] = g;
		out[o + 2] = b;
		if (has_alpha) {
			out[o + 3] = pw[color_channels * plane + i];
		}
	}
	r_image->set_data(width, height, false, has_alpha ? Image::FORMAT_RGBA8 : Image::FORMAT_RGB8, pixels);
	return OK;
}

Error ImageLoaderPSD::load_image(Ref<Image> p_image, Ref<FileAccess> f, BitField<ImageFormatLoader::LoaderFlags> p_flags, float p_scale) {
	const uint64_t len = f->get_length();
	ERR_FAIL_COND_V(len == 0, ERR_FILE_CORRUPT);
	Vector<uint8_t> file;
	file.resize(len);
	f->get_buffer(file.ptrw(), len);
	return decode(file, p_image);
}

void ImageLoaderPSD::get_recognized_extensions(List<String> *p_extensions) const {
	// Like the other importers of this module: only in a project that was converted from Unity (a plain project gets no .import files).
	if (UnityImportReport::is_active()) {
		p_extensions->push_back("psd");
	}
}
