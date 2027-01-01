/**************************************************************************/
/*  packed_math.h                                                         */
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

#include "core/math/transform_2d.h"
#include "core/math/transform_3d.h"
#include "core/object/object.h"
#include "core/variant/typed_array.h"
#include "core/variant/variant.h"

// Fast calculations on whole Packed arrays. The `PackedMath` singleton.
class PackedMath : public Object {
	GDCLASS(PackedMath, Object);

	static PackedMath *singleton;

	int parallel_threshold = 0; // 0: by the cost of each operation, -1: never, above 0: this many elements for every operation.

public:
	// How much work one element is. Decides from which size an operation is split over the threads.
	enum Cost {
		COST_CHEAP, // One or two simple operations per element (add, sum): limited by memory, threads help late.
		COST_MEDIUM, // A square root or a few more operations (length, normalize, distance).
		COST_HEAVY, // A matrix per element (transform).
		COST_BUFFER, // Writes 8 to 16 floats per element (MultiMesh buffers).
		COST_REDUCE, // Sums and dot products: limited by memory, measured to never gain from threads.
	};

private:
	bool _use_threads(int p_count, Cost p_cost) const;

protected:
	static void _bind_methods();

public:
	static PackedMath *get_singleton() { return singleton; }

	void set_parallel_threshold(int p_threshold);
	int get_parallel_threshold() const;

	// The instruction set level of the fast loops (see CPUFeatures). Setting it caps the level, it never goes above what the CPU can do.
	void set_cpu_level(const String &p_level);
	String get_cpu_level() const;
	String get_detected_cpu_level() const;

	// Float arrays.
	PackedFloat32Array add(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const;
	PackedFloat32Array sub(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const;
	PackedFloat32Array mul(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const;
	PackedFloat32Array div(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const;
	PackedFloat32Array min(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const;
	PackedFloat32Array max(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const;
	PackedFloat32Array add_scalar(const PackedFloat32Array &p_a, float p_value) const;
	PackedFloat32Array mul_scalar(const PackedFloat32Array &p_a, float p_value) const;
	PackedFloat32Array mul_add(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b, const PackedFloat32Array &p_c) const;
	PackedFloat32Array lerp(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b, float p_weight) const;
	PackedFloat32Array clamp(const PackedFloat32Array &p_a, float p_min, float p_max) const;
	PackedFloat32Array abs(const PackedFloat32Array &p_a) const;
	PackedFloat32Array sqrt(const PackedFloat32Array &p_a) const;
	double sum(const PackedFloat32Array &p_a) const;
	double dot(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const;
	float min_value(const PackedFloat32Array &p_a) const;
	float max_value(const PackedFloat32Array &p_a) const;

	// Vector3 arrays.
	PackedVector3Array vec3_add(const PackedVector3Array &p_a, const PackedVector3Array &p_b) const;
	PackedVector3Array vec3_sub(const PackedVector3Array &p_a, const PackedVector3Array &p_b) const;
	PackedVector3Array vec3_scale(const PackedVector3Array &p_a, float p_factor) const;
	PackedVector3Array vec3_scale_each(const PackedVector3Array &p_a, const PackedFloat32Array &p_factors) const;
	PackedVector3Array vec3_lerp(const PackedVector3Array &p_a, const PackedVector3Array &p_b, float p_weight) const;
	PackedVector3Array vec3_cross(const PackedVector3Array &p_a, const PackedVector3Array &p_b) const;
	PackedVector3Array vec3_normalize(const PackedVector3Array &p_a) const;
	PackedVector3Array vec3_transform(const PackedVector3Array &p_a, const Transform3D &p_transform) const;
	PackedFloat32Array vec3_length(const PackedVector3Array &p_a) const;
	PackedFloat32Array vec3_length_squared(const PackedVector3Array &p_a) const;
	PackedFloat32Array vec3_dot(const PackedVector3Array &p_a, const PackedVector3Array &p_b) const;
	PackedFloat32Array vec3_distance(const PackedVector3Array &p_a, const PackedVector3Array &p_b) const;
	PackedFloat32Array vec3_distance_to(const PackedVector3Array &p_a, const Vector3 &p_point) const;
	PackedFloat32Array vec3_distance_squared_to(const PackedVector3Array &p_a, const Vector3 &p_point) const;

	// Vector2 arrays.
	PackedVector2Array vec2_add(const PackedVector2Array &p_a, const PackedVector2Array &p_b) const;
	PackedVector2Array vec2_sub(const PackedVector2Array &p_a, const PackedVector2Array &p_b) const;
	PackedVector2Array vec2_scale(const PackedVector2Array &p_a, float p_factor) const;
	PackedVector2Array vec2_scale_each(const PackedVector2Array &p_a, const PackedFloat32Array &p_factors) const;
	PackedVector2Array vec2_lerp(const PackedVector2Array &p_a, const PackedVector2Array &p_b, float p_weight) const;
	PackedVector2Array vec2_normalize(const PackedVector2Array &p_a) const;
	PackedVector2Array vec2_transform(const PackedVector2Array &p_a, const Transform2D &p_transform) const;
	PackedVector2Array vec2_warp(const PackedVector2Array &p_points, const PackedVector2Array &p_lattice, const Rect2 &p_rect, int p_columns, int p_rows) const;
	PackedFloat32Array vec2_length(const PackedVector2Array &p_a) const;
	PackedFloat32Array vec2_length_squared(const PackedVector2Array &p_a) const;
	PackedFloat32Array vec2_dot(const PackedVector2Array &p_a, const PackedVector2Array &p_b) const;
	PackedFloat32Array vec2_distance(const PackedVector2Array &p_a, const PackedVector2Array &p_b) const;
	PackedFloat32Array vec2_distance_to(const PackedVector2Array &p_a, const Vector2 &p_point) const;
	PackedFloat32Array vec2_distance_squared_to(const PackedVector2Array &p_a, const Vector2 &p_point) const;

	// Buffers for MultiMesh.buffer.
	PackedFloat32Array multimesh_buffer_2d(const PackedVector2Array &p_positions, const PackedFloat32Array &p_angles, const PackedVector2Array &p_scales, const PackedColorArray &p_colors) const;
	PackedFloat32Array multimesh_buffer_3d(const PackedVector3Array &p_positions, const PackedFloat32Array &p_yaw_angles, const PackedVector3Array &p_scales, const PackedColorArray &p_colors) const;

	PackedMath();
	~PackedMath();
};
