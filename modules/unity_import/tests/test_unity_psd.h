/**************************************************************************/
/*  test_unity_psd.h                                                      */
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

#include "../image_loader_psd.h"

#include "tests/test_macros.h"

namespace TestUnityPSD {

inline void put(Vector<uint8_t> &r_out, uint32_t p_value, int p_bytes) {
	for (int i = p_bytes - 1; i >= 0; i--) {
		r_out.push_back((p_value >> (8 * i)) & 0xff);
	}
}

inline uint32_t px(const Ref<Image> &p_image, int p_x) {
	return p_image->get_pixel(p_x, 0).to_rgba32();
}

inline uint32_t color(int r, int g, int b, int a = 255) {
	return Color::from_rgba8(r, g, b, a).to_rgba32();
}

// A 2x1 image: pixel 0 = (10, 20, 30, 255), pixel 1 = (40, 50, 60, 128), planar like Photoshop stores it.
inline Vector<uint8_t> make_file(int p_compression, int p_channels) {
	Vector<uint8_t> f;
	for (char c : { '8', 'B', 'P', 'S' }) {
		f.push_back(c);
	}
	put(f, 1, 2);
	put(f, 0, 4);
	put(f, 0, 2);
	put(f, p_channels, 2);
	put(f, 1, 4); // Height.
	put(f, 2, 4); // Width.
	put(f, 8, 2);
	put(f, 3, 2); // RGB.
	put(f, 0, 4); // Color mode data.
	put(f, 0, 4); // Image resources.
	put(f, 0, 4); // Layer and mask info.
	put(f, p_compression, 2);
	const uint8_t planes[4][2] = { { 10, 40 }, { 20, 50 }, { 30, 60 }, { 255, 128 } };
	if (p_compression == 0) {
		for (int c = 0; c < p_channels; c++) {
			f.push_back(planes[c][0]);
			f.push_back(planes[c][1]);
		}
	} else {
		for (int c = 0; c < p_channels; c++) {
			put(f, 3, 2); // Byte count of the only scanline: literal run of 2 = 1 header byte + 2 values.
		}
		for (int c = 0; c < p_channels; c++) {
			f.push_back(1);
			f.push_back(planes[c][0]);
			f.push_back(planes[c][1]);
		}
	}
	return f;
}

TEST_CASE("[UnityPSD] The flattened image of a Photoshop file is read, raw and PackBits") {
	for (int compression = 0; compression <= 1; compression++) {
		Ref<Image> rgba;
		rgba.instantiate();
		REQUIRE(ImageLoaderPSD::decode(make_file(compression, 4), rgba) == OK);
		CHECK(rgba->get_width() == 2);
		CHECK(rgba->get_height() == 1);
		CHECK(rgba->get_format() == Image::FORMAT_RGBA8);
		CHECK(px(rgba, 0) == color(10, 20, 30, 255));
		CHECK(px(rgba, 1) == color(40, 50, 60, 128));

		Ref<Image> rgb;
		rgb.instantiate();
		REQUIRE(ImageLoaderPSD::decode(make_file(compression, 3), rgb) == OK);
		CHECK(rgb->get_format() == Image::FORMAT_RGB8);
		CHECK(px(rgb, 1) == color(40, 50, 60));
	}
}

TEST_CASE("[UnityPSD] A repeat run in PackBits expands to the pixels") {
	Ref<Image> img;
	img.instantiate();
	// Three scanlines of two bytes each: header byte -1 repeats the next value twice.
	Vector<uint8_t> g = make_file(1, 3);
	g.resize(26 + 12 + 2);
	for (int c = 0; c < 3; c++) {
		put(g, 2, 2);
	}
	for (int c = 0; c < 3; c++) {
		g.push_back(uint8_t(-1));
		g.push_back(7 + c);
	}
	REQUIRE(ImageLoaderPSD::decode(g, img) == OK);
	CHECK(px(img, 0) == color(7, 8, 9));
	CHECK(px(img, 1) == color(7, 8, 9));
}

TEST_CASE("[UnityPSD] Unsupported and broken files are refused") {
	Ref<Image> img;
	img.instantiate();
	Vector<uint8_t> bad = make_file(0, 3);
	bad.write[0] = 'X';
	ERR_PRINT_OFF;
	CHECK(ImageLoaderPSD::decode(bad, img) != OK);
	Vector<uint8_t> cut = make_file(0, 3);
	cut.resize(cut.size() - 2);
	CHECK(ImageLoaderPSD::decode(cut, img) != OK);
	ERR_PRINT_ON;
}

} // namespace TestUnityPSD
