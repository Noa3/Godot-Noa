/**************************************************************************/
/*  world_position.h                                                      */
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

#include "core/math/vector3.h"
#include "core/math/vector3i.h"
#include "core/object/ref_counted.h"
#include "core/variant/typed_array.h"

// An exact position in a very large world, made of a whole number of cells and an offset inside the cell.
// A 32-bit float has only 24 bits of precision, so at 10 km from the origin it can only tell 1 mm apart,
// at 1000 km only 6 cm. Splitting the position keeps the precision the same everywhere and needs no
// 64-bit floats, so it also works in the normal (single precision) build and on the network.
class WorldPosition : public RefCounted {
	GDCLASS(WorldPosition, RefCounted);

	int space_id = 0;
	Vector3i cell;
	Vector3 offset;

	static double cell_size;

	void _normalize();

protected:
	static void _bind_methods();

public:
	static const uint8_t BYTES_VERSION = 1;
	static const int BYTES_SIZE = 29;

	static void init_settings();
	static double get_cell_size() { return cell_size; }
	// Test hook: only used before any position exists. Rounded to a power of two.
	static void set_cell_size_internal(double p_size);

	void set_space_id(int p_space_id) { space_id = p_space_id; }
	int get_space_id() const { return space_id; }
	void set_cell(const Vector3i &p_cell) { cell = p_cell; }
	Vector3i get_cell() const { return cell; }
	void set_offset(const Vector3 &p_offset);
	Vector3 get_offset() const { return offset; }

	static Ref<WorldPosition> create(const Vector3i &p_cell, const Vector3 &p_offset, int p_space_id = 0);
	static Ref<WorldPosition> from_doubles(double p_x, double p_y, double p_z, int p_space_id = 0);
	// Cell and offset from a plain position around a known origin cell.
	static Ref<WorldPosition> from_local(const Vector3 &p_local, const Vector3i &p_origin_cell, int p_space_id = 0);

	// The three absolute coordinates as 64-bit floats (exact up to about 4e15 units).
	void get_doubles(double r_out[3]) const;
	PackedFloat64Array to_doubles() const;

	Vector3 relative_to(const Ref<WorldPosition> &p_other) const;
	// Position of this point as seen from the origin cell, in local coordinates.
	Vector3 to_local(const Vector3i &p_origin_cell) const;
	Ref<WorldPosition> moved_by(const Vector3 &p_delta) const;
	double distance_to(const Ref<WorldPosition> &p_other) const;
	double distance_squared_to(const Ref<WorldPosition> &p_other) const;
	Ref<WorldPosition> lerp_to(const Ref<WorldPosition> &p_to, double p_weight) const;
	bool is_equal(const Ref<WorldPosition> &p_other) const;
	bool is_equal_approx(const Ref<WorldPosition> &p_other, double p_epsilon = 0.001) const;
	Ref<WorldPosition> duplicate() const;

	PackedByteArray to_bytes() const;
	static Ref<WorldPosition> from_bytes(const PackedByteArray &p_bytes);

	String _to_string() override;
};
