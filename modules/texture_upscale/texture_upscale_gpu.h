/**************************************************************************/
/*  texture_upscale_gpu.h                                                 */
/**************************************************************************/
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

#include "core/io/image.h"

#ifdef TEXTURE_UPSCALE_GPU

// The filter of TextureUpscaler on the graphics card, in compute shaders on a separate rendering device (the same
// way the Betsy compressor works). It gives the same picture as the CPU code, within a level or two, and frees the
// CPU. Thread-safe: calls from several threads run one after the other.
class TextureUpscaleGPU {
public:
	struct Settings {
		int scale = 2;
		bool tileable = true;
		float sharpen = 0.0f; // 0: no sharpening, the blur passes are skipped.
		float grain_amplitude = 0.0f; // In 8-bit levels, before the noise is normalised.
		bool normals = false;
	};

	// Creates the device on first use. Call it on the main thread. Returns whether a usable device exists.
	static bool initialize();
	static bool is_available();
	// p_image must be RGBA8. Returns an RGBA8 image of the new size, or null if the card could not do it.
	static Ref<Image> upscale(const Ref<Image> &p_image, const Settings &p_settings);
	static void free_device();
};

#endif // TEXTURE_UPSCALE_GPU
