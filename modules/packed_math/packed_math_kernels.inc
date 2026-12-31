/**************************************************************************/
/*  packed_math_kernels.inc                                               */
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

// The loops of PackedMath. Included once per instruction set level by kernels_baseline.cpp, kernels_avx2.cpp and
// kernels_avx512.cpp, each of which defines PACKED_MATH_KERNELS_NAME first. Everything here has internal linkage.
// Only plain C++ and the C math functions: nothing of the engine's headers (see packed_math_kernels.h).
// The expressions match the engine's own Vector2/Vector3/Transform functions operation by operation.

#include "packed_math_kernels.h"

#include <cmath>

namespace {

double sum_chunk(const float *p_a, int p_count) {
	double lane[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	int i = 0;
	for (; i + 8 <= p_count; i += 8) {
		for (int l = 0; l < 8; l++) {
			lane[l] += (double)p_a[i + l];
		}
	}
	for (; i < p_count; i++) {
		lane[0] += (double)p_a[i];
	}
	return ((lane[0] + lane[1]) + (lane[2] + lane[3])) + ((lane[4] + lane[5]) + (lane[6] + lane[7]));
}

double dot_chunk(const float *p_a, const float *p_b, int p_count) {
	double lane[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	int i = 0;
	for (; i + 8 <= p_count; i += 8) {
		for (int l = 0; l < 8; l++) {
			const float product = p_a[i + l] * p_b[i + l];
			lane[l] += (double)product;
		}
	}
	for (; i < p_count; i++) {
		const float product = p_a[i] * p_b[i];
		lane[0] += (double)product;
	}
	return ((lane[0] + lane[1]) + (lane[2] + lane[3])) + ((lane[4] + lane[5]) + (lane[6] + lane[7]));
}

void clamp(float *__restrict p_out, const float *__restrict p_a, float p_min, float p_max, int p_count) {
	for (int i = 0; i < p_count; i++) {
		const float v = p_a[i];
		p_out[i] = v < p_min ? p_min : (v > p_max ? p_max : v);
	}
}

void min2(float *__restrict p_out, const float *__restrict p_a, const float *__restrict p_b, int p_count) {
	for (int i = 0; i < p_count; i++) {
		p_out[i] = p_b[i] < p_a[i] ? p_b[i] : p_a[i];
	}
}

void max2(float *__restrict p_out, const float *__restrict p_a, const float *__restrict p_b, int p_count) {
	for (int i = 0; i < p_count; i++) {
		p_out[i] = p_b[i] > p_a[i] ? p_b[i] : p_a[i];
	}
}

void vec3_length(float *__restrict p_out, const float *__restrict p_xyz, int p_count) {
	for (int i = 0; i < p_count; i++) {
		const float x = p_xyz[i * 3];
		const float y = p_xyz[i * 3 + 1];
		const float z = p_xyz[i * 3 + 2];
		p_out[i] = sqrtf(x * x + y * y + z * z);
	}
}

void vec3_distance_to(float *__restrict p_out, const float *__restrict p_xyz, float p_x, float p_y, float p_z, int p_count) {
	for (int i = 0; i < p_count; i++) {
		const float x = p_xyz[i * 3] - p_x;
		const float y = p_xyz[i * 3 + 1] - p_y;
		const float z = p_xyz[i * 3 + 2] - p_z;
		p_out[i] = sqrtf(x * x + y * y + z * z);
	}
}

void vec3_transform(float *__restrict p_out_xyz, const float *__restrict p_xyz, const float *p_m, int p_count) {
	const float m0 = p_m[0], m1 = p_m[1], m2 = p_m[2], m3 = p_m[3], m4 = p_m[4], m5 = p_m[5], m6 = p_m[6], m7 = p_m[7], m8 = p_m[8];
	const float ox = p_m[9], oy = p_m[10], oz = p_m[11];
	for (int i = 0; i < p_count; i++) {
		const float x = p_xyz[i * 3];
		const float y = p_xyz[i * 3 + 1];
		const float z = p_xyz[i * 3 + 2];
		p_out_xyz[i * 3] = m0 * x + m1 * y + m2 * z + ox;
		p_out_xyz[i * 3 + 1] = m3 * x + m4 * y + m5 * z + oy;
		p_out_xyz[i * 3 + 2] = m6 * x + m7 * y + m8 * z + oz;
	}
}

void vec2_length(float *__restrict p_out, const float *__restrict p_xy, int p_count) {
	for (int i = 0; i < p_count; i++) {
		const float x = p_xy[i * 2];
		const float y = p_xy[i * 2 + 1];
		p_out[i] = sqrtf(x * x + y * y);
	}
}

void vec2_transform(float *__restrict p_out_xy, const float *__restrict p_xy, const float *p_m, int p_count) {
	const float ax = p_m[0], bx = p_m[1], ay = p_m[2], by = p_m[3], ox = p_m[4], oy = p_m[5];
	for (int i = 0; i < p_count; i++) {
		const float x = p_xy[i * 2];
		const float y = p_xy[i * 2 + 1];
		p_out_xy[i * 2] = ax * x + bx * y + ox;
		p_out_xy[i * 2 + 1] = ay * x + by * y + oy;
	}
}

} // namespace

extern const PackedMathKernels PACKED_MATH_KERNELS_NAME = {
	sum_chunk,
	dot_chunk,
	clamp,
	min2,
	max2,
	vec3_length,
	vec3_distance_to,
	vec3_transform,
	vec2_length,
	vec2_transform,
};
