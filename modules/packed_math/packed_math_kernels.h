/**************************************************************************/
/*  packed_math_kernels.h                                                 */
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

// Loops of PackedMath that exist three times: built for the lowest level of the platform, for AVX2 and for AVX-512 (x86-64).
// The right one is picked at run time by CPUFeatures. Plain types only, so that the three builds share no code with each other
// or with the rest of the engine: a shared inline function built twice with different instruction sets could be merged by the
// linker into the wrong one and crash on a CPU that lacks the instructions.
//
// Every loop gives the same result on every level: no fused multiply-add, and sums keep one fixed order (8 running sums).
// All counts are numbers of elements; vectors are packed floats (x, y or x, y, z per element).

struct PackedMathKernels {
	// Sum of 8 running sums over p_count floats (the caller adds the chunks in order).
	double (*sum_chunk)(const float *p_a, int p_count);
	double (*dot_chunk)(const float *p_a, const float *p_b, int p_count);
	void (*clamp)(float *p_out, const float *p_a, float p_min, float p_max, int p_count);
	void (*min2)(float *p_out, const float *p_a, const float *p_b, int p_count);
	void (*max2)(float *p_out, const float *p_a, const float *p_b, int p_count);

	void (*vec3_length)(float *p_out, const float *p_xyz, int p_count);
	void (*vec3_distance_to)(float *p_out, const float *p_xyz, float p_x, float p_y, float p_z, int p_count);
	// p_m: 9 basis values by rows, then the origin x, y, z.
	void (*vec3_transform)(float *p_out_xyz, const float *p_xyz, const float *p_m, int p_count);
	void (*vec2_length)(float *p_out, const float *p_xy, int p_count);
	// p_m: 4 values (x axis x, y axis x, x axis y, y axis y) then the origin x, y.
	void (*vec2_transform)(float *p_out_xy, const float *p_xy, const float *p_m, int p_count);
};

extern const PackedMathKernels packed_math_kernels_baseline;
#ifdef PACKED_MATH_HAVE_AVX2
extern const PackedMathKernels packed_math_kernels_avx2;
#endif
#ifdef PACKED_MATH_HAVE_AVX512
extern const PackedMathKernels packed_math_kernels_avx512;
#endif
