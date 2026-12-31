/**************************************************************************/
/*  frame_preview.cpp                                                     */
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

#include "frame_preview.h"

#include "core/io/marshalls.h"
#include "core/math/math_funcs.h"

typedef RenderingDeviceCommons RDC;

static inline uint8_t _linear_to_srgb8(float p_value) {
	const float v = CLAMP(p_value, 0.0f, 1.0f);
	const float s = v <= 0.0031308f ? v * 12.92f : 1.055f * Math::pow(v, 1.0f / 2.4f) - 0.055f;
	return (uint8_t)Math::round(CLAMP(s, 0.0f, 1.0f) * 255.0f);
}

static inline uint8_t _unorm8(float p_value) {
	return (uint8_t)Math::round(CLAMP(p_value, 0.0f, 1.0f) * 255.0f);
}

// Unsigned small float (5 exponent bits, p_mantissa_bits mantissa bits, no sign).
static inline float _small_float(uint32_t p_bits, int p_mantissa_bits) {
	const uint32_t mantissa_mask = (1u << p_mantissa_bits) - 1;
	const uint32_t exponent = (p_bits >> p_mantissa_bits) & 0x1F;
	const uint32_t mantissa = p_bits & mantissa_mask;
	if (exponent == 0) {
		return Math::pow(2.0f, -14.0f) * (mantissa / float(1u << p_mantissa_bits));
	}
	if (exponent == 31) {
		return mantissa == 0 ? 65504.0f : 0.0f;
	}
	return Math::pow(2.0f, float(exponent) - 15.0f) * (1.0f + mantissa / float(1u << p_mantissa_bits));
}

bool FramePreview::is_depth_format(RDC::DataFormat p_format) {
	switch (p_format) {
		case RDC::DATA_FORMAT_D16_UNORM:
		case RDC::DATA_FORMAT_X8_D24_UNORM_PACK32:
		case RDC::DATA_FORMAT_D32_SFLOAT:
		case RDC::DATA_FORMAT_D24_UNORM_S8_UINT:
		case RDC::DATA_FORMAT_D32_SFLOAT_S8_UINT:
			return true;
		default:
			return false;
	}
}

Ref<Image> FramePreview::create(RDC::DataFormat p_format, int p_width, int p_height, const Vector<uint8_t> &p_data, const String &p_format_name, String &r_error) {
	ERR_FAIL_COND_V(p_width <= 0 || p_height <= 0, Ref<Image>());
	const int pixels = p_width * p_height;
	const uint8_t *src = p_data.ptr();
	const int size = p_data.size();

	// How many bytes one pixel needs in the data that RenderingDevice hands back.
	int pixel_bytes = 0;
	switch (p_format) {
		case RDC::DATA_FORMAT_R8G8B8A8_UNORM:
		case RDC::DATA_FORMAT_R8G8B8A8_SRGB:
		case RDC::DATA_FORMAT_B8G8R8A8_UNORM:
		case RDC::DATA_FORMAT_B8G8R8A8_SRGB:
		case RDC::DATA_FORMAT_A2B10G10R10_UNORM_PACK32:
		case RDC::DATA_FORMAT_A2R10G10B10_UNORM_PACK32:
		case RDC::DATA_FORMAT_B10G11R11_UFLOAT_PACK32:
		case RDC::DATA_FORMAT_X8_D24_UNORM_PACK32:
		case RDC::DATA_FORMAT_D24_UNORM_S8_UINT:
		case RDC::DATA_FORMAT_D32_SFLOAT:
		case RDC::DATA_FORMAT_D32_SFLOAT_S8_UINT:
			pixel_bytes = 4;
			break;
		case RDC::DATA_FORMAT_D16_UNORM:
			pixel_bytes = 2;
			break;
		case RDC::DATA_FORMAT_R16G16B16A16_SFLOAT:
			pixel_bytes = 8;
			break;
		case RDC::DATA_FORMAT_R32G32B32A32_SFLOAT:
			pixel_bytes = 16;
			break;
		default:
			r_error = vformat("The format %s cannot be shown yet.", p_format_name);
			return Ref<Image>();
	}
	if (size < pixels * pixel_bytes) {
		r_error = "The render target returned less data than expected.";
		return Ref<Image>();
	}

	Vector<uint8_t> out;
	out.resize(pixels * 4);
	uint8_t *dst = out.ptrw();

	if (is_depth_format(p_format)) {
		Vector<float> depth;
		depth.resize(pixels);
		float *d = depth.ptrw();
		for (int i = 0; i < pixels; i++) {
			switch (p_format) {
				case RDC::DATA_FORMAT_D16_UNORM: {
					d[i] = decode_uint16(src + i * 2) / 65535.0f;
				} break;
				case RDC::DATA_FORMAT_X8_D24_UNORM_PACK32:
				case RDC::DATA_FORMAT_D24_UNORM_S8_UINT: {
					d[i] = (decode_uint32(src + i * 4) & 0xFFFFFF) / 16777215.0f;
				} break;
				default: {
					d[i] = decode_float(src + i * 4);
				} break;
			}
		}
		// Stretch the values that are not the cleared background to the full range.
		float lo = 1e30f;
		float hi = -1e30f;
		for (int i = 0; i < pixels; i++) {
			const float v = d[i];
			if (!Math::is_finite(v) || v <= 0.0f || v >= 1.0f) {
				continue;
			}
			lo = MIN(lo, v);
			hi = MAX(hi, v);
		}
		if (lo > hi) {
			lo = 0.0f;
			hi = 1.0f;
		}
		const float range = MAX(hi - lo, 1e-6f);
		for (int i = 0; i < pixels; i++) {
			const float v = d[i];
			const uint8_t g = Math::is_finite(v) ? _unorm8((v - lo) / range) : 0;
			dst[i * 4 + 0] = g;
			dst[i * 4 + 1] = g;
			dst[i * 4 + 2] = g;
			dst[i * 4 + 3] = 255;
		}
		return Image::create_from_data(p_width, p_height, false, Image::FORMAT_RGBA8, out);
	}

	for (int i = 0; i < pixels; i++) {
		uint8_t *o = dst + i * 4;
		const uint8_t *p = src + i * pixel_bytes;
		switch (p_format) {
			case RDC::DATA_FORMAT_R8G8B8A8_UNORM:
			case RDC::DATA_FORMAT_R8G8B8A8_SRGB: {
				o[0] = p[0];
				o[1] = p[1];
				o[2] = p[2];
				o[3] = 255;
			} break;
			case RDC::DATA_FORMAT_B8G8R8A8_UNORM:
			case RDC::DATA_FORMAT_B8G8R8A8_SRGB: {
				o[0] = p[2];
				o[1] = p[1];
				o[2] = p[0];
				o[3] = 255;
			} break;
			case RDC::DATA_FORMAT_A2B10G10R10_UNORM_PACK32: {
				const uint32_t v = decode_uint32(p);
				o[0] = _linear_to_srgb8((v & 0x3FF) / 1023.0f);
				o[1] = _linear_to_srgb8(((v >> 10) & 0x3FF) / 1023.0f);
				o[2] = _linear_to_srgb8(((v >> 20) & 0x3FF) / 1023.0f);
				o[3] = 255;
			} break;
			case RDC::DATA_FORMAT_A2R10G10B10_UNORM_PACK32: {
				const uint32_t v = decode_uint32(p);
				o[0] = _linear_to_srgb8(((v >> 20) & 0x3FF) / 1023.0f);
				o[1] = _linear_to_srgb8(((v >> 10) & 0x3FF) / 1023.0f);
				o[2] = _linear_to_srgb8((v & 0x3FF) / 1023.0f);
				o[3] = 255;
			} break;
			case RDC::DATA_FORMAT_B10G11R11_UFLOAT_PACK32: {
				const uint32_t v = decode_uint32(p);
				o[0] = _linear_to_srgb8(_small_float(v & 0x7FF, 6));
				o[1] = _linear_to_srgb8(_small_float((v >> 11) & 0x7FF, 6));
				o[2] = _linear_to_srgb8(_small_float((v >> 22) & 0x3FF, 5));
				o[3] = 255;
			} break;
			case RDC::DATA_FORMAT_R16G16B16A16_SFLOAT: {
				o[0] = _linear_to_srgb8(Math::half_to_float(decode_uint16(p)));
				o[1] = _linear_to_srgb8(Math::half_to_float(decode_uint16(p + 2)));
				o[2] = _linear_to_srgb8(Math::half_to_float(decode_uint16(p + 4)));
				o[3] = 255;
			} break;
			case RDC::DATA_FORMAT_R32G32B32A32_SFLOAT: {
				o[0] = _linear_to_srgb8(decode_float(p));
				o[1] = _linear_to_srgb8(decode_float(p + 4));
				o[2] = _linear_to_srgb8(decode_float(p + 8));
				o[3] = 255;
			} break;
			default:
				break;
		}
	}
	return Image::create_from_data(p_width, p_height, false, Image::FORMAT_RGBA8, out);
}
