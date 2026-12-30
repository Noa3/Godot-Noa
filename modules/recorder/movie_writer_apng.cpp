/**************************************************************************/
/*  movie_writer_apng.cpp                                                 */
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

#include "movie_writer_apng.h"

#include "core/config/project_settings.h"

static inline void put_be32(uint8_t *p_dst, uint32_t p_value) {
	p_dst[0] = p_value >> 24;
	p_dst[1] = p_value >> 16;
	p_dst[2] = p_value >> 8;
	p_dst[3] = p_value;
}

static inline uint32_t get_be32(const uint8_t *p_src) {
	return (uint32_t(p_src[0]) << 24) | (uint32_t(p_src[1]) << 16) | (uint32_t(p_src[2]) << 8) | uint32_t(p_src[3]);
}

uint32_t MovieWriterAPNG::crc32_update(uint32_t p_crc, const uint8_t *p_data, size_t p_size) {
	static uint32_t table[256];
	static bool ready = false;
	if (!ready) {
		for (uint32_t n = 0; n < 256; n++) {
			uint32_t c = n;
			for (int k = 0; k < 8; k++) {
				c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
			}
			table[n] = c;
		}
		ready = true;
	}
	uint32_t c = p_crc ^ 0xffffffffu;
	for (size_t i = 0; i < p_size; i++) {
		c = table[(c ^ p_data[i]) & 0xff] ^ (c >> 8);
	}
	return c ^ 0xffffffffu;
}

void MovieWriterAPNG::write_chunk(const char *p_type, const uint8_t *p_data, uint32_t p_size) {
	uint8_t len[4];
	put_be32(len, p_size);
	f->store_buffer(len, 4);
	f->store_buffer((const uint8_t *)p_type, 4);
	if (p_size) {
		f->store_buffer(p_data, p_size);
	}
	uint32_t crc = crc32_update(0, (const uint8_t *)p_type, 4);
	if (p_size) {
		crc = crc32_update(crc, p_data, p_size);
	}
	uint8_t crc_bytes[4];
	put_be32(crc_bytes, crc);
	f->store_buffer(crc_bytes, 4);
}

void MovieWriterAPNG::get_supported_extensions(List<String> *r_extensions) const {
	r_extensions->push_back("apng");
}

bool MovieWriterAPNG::handles_file(const String &p_path) const {
	return p_path.has_extension("apng");
}

Error MovieWriterAPNG::write_begin(const Size2i &p_movie_size, uint32_t p_fps, const String &p_base_path) {
	path = p_base_path.get_basename() + ".apng";
	if (path.is_relative_path()) {
		path = "res://" + path;
	}
	f = FileAccess::open(path, FileAccess::WRITE_READ);
	ERR_FAIL_COND_V_MSG(f.is_null(), ERR_CANT_OPEN, vformat("Can't write %s.", path));
	fps = p_fps;
	size = p_movie_size;
	frame_count = 0;
	sequence = 0;
	return OK;
}

Error MovieWriterAPNG::write_frame(const Ref<Image> &p_image, const int32_t *p_audio_data) {
	ERR_FAIL_COND_V(f.is_null(), ERR_UNCONFIGURED);

	Ref<Image> img = p_image;
	if (img->get_format() != Image::FORMAT_RGBA8) {
		img = img->duplicate();
		img->convert(Image::FORMAT_RGBA8);
	}
	// Reuse the PNG encoder: its IDAT data is exactly the image data of an APNG frame.
	Vector<uint8_t> png = img->save_png_to_buffer();
	ERR_FAIL_COND_V(png.size() < 33, ERR_CANT_CREATE);
	const uint8_t *p = png.ptr();

	Vector<uint8_t> idat;
	uint8_t ihdr[13];
	bool have_ihdr = false;
	size_t pos = 8; // After the signature.
	while (pos + 12 <= size_t(png.size())) {
		const uint32_t len = get_be32(p + pos);
		const char *type = (const char *)(p + pos + 4);
		const uint8_t *data = p + pos + 8;
		if (pos + 12 + len > size_t(png.size())) {
			break;
		}
		if (memcmp(type, "IHDR", 4) == 0 && len == 13) {
			memcpy(ihdr, data, 13);
			have_ihdr = true;
		} else if (memcmp(type, "IDAT", 4) == 0) {
			const int64_t old = idat.size();
			idat.resize(old + len);
			memcpy(idat.ptrw() + old, data, len);
		}
		pos += 12 + len;
	}
	ERR_FAIL_COND_V(!have_ihdr || idat.is_empty(), ERR_CANT_CREATE);

	if (frame_count == 0) {
		static const uint8_t signature[8] = { 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a };
		f->store_buffer(signature, 8);
		write_chunk("IHDR", ihdr, 13);
		uint8_t actl[8] = {}; // Frame count is patched in write_end().
		actl_pos = f->get_position();
		write_chunk("acTL", actl, 8);
	}

	uint8_t fctl[26];
	put_be32(fctl, sequence++);
	put_be32(fctl + 4, size.width);
	put_be32(fctl + 8, size.height);
	put_be32(fctl + 12, 0); // x offset
	put_be32(fctl + 16, 0); // y offset
	fctl[20] = 0; // delay numerator (16 bit): 1
	fctl[21] = 1;
	fctl[22] = (fps >> 8) & 0xff; // delay denominator (16 bit)
	fctl[23] = fps & 0xff;
	fctl[24] = 0; // dispose: none
	fctl[25] = 0; // blend: source
	write_chunk("fcTL", fctl, 26);

	if (frame_count == 0) {
		write_chunk("IDAT", idat.ptr(), idat.size());
	} else {
		// fdAT is IDAT data with a sequence number in front. Split in chunks of at most 1 MiB.
		const uint32_t max_chunk = 1 << 20;
		for (int64_t off = 0; off < idat.size(); off += max_chunk) {
			const uint32_t n = MIN(int64_t(max_chunk), idat.size() - off);
			Vector<uint8_t> chunk;
			chunk.resize(4 + n);
			put_be32(chunk.ptrw(), sequence++);
			memcpy(chunk.ptrw() + 4, idat.ptr() + off, n);
			write_chunk("fdAT", chunk.ptr(), chunk.size());
		}
	}
	frame_count++;
	return OK;
}

void MovieWriterAPNG::write_end() {
	if (f.is_null()) {
		return;
	}
	write_chunk("IEND", nullptr, 0);
	// Patch the animation control chunk: frame count and loop count (0 = forever).
	uint8_t actl[8];
	put_be32(actl, frame_count);
	put_be32(actl + 4, loops);
	f->seek(actl_pos);
	write_chunk("acTL", actl, 8);
	f.unref();
}

MovieWriterAPNG::MovieWriterAPNG() {
	loops = MAX(0, int(GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/animation_loops", PROPERTY_HINT_RANGE, "0,65535,1"), 0)));
}
