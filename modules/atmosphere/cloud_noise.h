/**************************************************************************/
/*  cloud_noise.h                                                         */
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

#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/math/vector4.h"
#include "core/templates/vector.h"
#include "scene/resources/image_texture.h"

// The noise the cloud layer is made of: a small 3D texture with the shape of the clouds (Perlin-Worley in red, three
// octaves of Worley noise in green, blue and alpha) and a flat texture with the large scale coverage. Both repeat
// without a seam. They are generated once, on first use, and can also be read on the CPU, so that cloud shadows and
// scripts see the same clouds as the sky shader.
class CloudNoise {
public:
	static constexpr int SHAPE_SIZE = 64;
	static constexpr int COVERAGE_SIZE = 256;

private:
	static Vector<uint8_t> shape_data; // RGBA8, SHAPE_SIZE^3.
	static Vector<uint8_t> coverage_data; // L8, COVERAGE_SIZE^2.
	static Ref<ImageTexture3D> shape_texture;
	static Ref<ImageTexture> coverage_texture;

	static void _generate();

public:
	// Generates the noise if that has not happened yet.
	static void ensure();
	static Ref<ImageTexture3D> get_shape_texture();
	static Ref<ImageTexture> get_coverage_texture();

	// Both wrap around. The shape is read with a trilinear filter, the coverage with a bilinear one, like the GPU does.
	static Vector4 sample_shape(const Vector3 &p_uvw);
	static float sample_coverage(const Vector2 &p_uv);

	static void cleanup();
};
