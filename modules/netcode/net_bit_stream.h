/**************************************************************************/
/*  net_bit_stream.h                                                      */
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

#include "core/object/ref_counted.h"

// Writes values bit by bit into a byte array, so that small numbers take few bits on the wire.
class NetBitWriter : public RefCounted {
	GDCLASS(NetBitWriter, RefCounted);

	Vector<uint8_t> bytes;
	uint64_t scratch = 0;
	int scratch_bits = 0;
	int64_t bit_count = 0;

protected:
	static void _bind_methods();

public:
	void write_bits(uint64_t p_value, int p_bits);
	void write_bool(bool p_value) { write_bits(p_value ? 1 : 0, 1); }
	void write_uint(int64_t p_value, int p_bits);
	void write_varint(uint64_t p_value);
	void write_zigzag(int64_t p_value);
	void write_float(double p_value, double p_min, double p_max, int p_bits);
	void write_vector2(const Vector2 &p_value, double p_min, double p_max, int p_bits);
	void write_vector3(const Vector3 &p_value, double p_min, double p_max, int p_bits);
	void write_quaternion(const Quaternion &p_value, int p_bits_per_component = 10);
	void write_angle(double p_radians, int p_bits = 12);
	void write_bytes(const PackedByteArray &p_data);
	void append(const NetBitWriter *p_other);
	int64_t get_bit_count() const { return bit_count; }
	PackedByteArray get_bytes() const;
	void clear();

	// The value as the receiver will see it after quantization.
	static double quantize_float(double p_value, double p_min, double p_max, int p_bits);
	static uint64_t float_to_bits(double p_value, double p_min, double p_max, int p_bits);
	static double bits_to_float(uint64_t p_bits, double p_min, double p_max, int p_bits_count);
};

// Reads what NetBitWriter wrote. Reading past the end, or a bad value, does not crash: the reader turns invalid and
// returns zeros, so data from an untrusted peer can be checked with is_valid() afterwards.
class NetBitReader : public RefCounted {
	GDCLASS(NetBitReader, RefCounted);

	Vector<uint8_t> data;
	int64_t bit_pos = 0;
	bool valid = true;

protected:
	static void _bind_methods();

public:
	void set_bytes(const PackedByteArray &p_bytes);
	uint64_t read_bits(int p_bits);
	bool read_bool() { return read_bits(1) != 0; }
	int64_t read_uint(int p_bits) { return int64_t(read_bits(p_bits)); }
	uint64_t read_varint();
	int64_t read_zigzag();
	double read_float(double p_min, double p_max, int p_bits);
	Vector2 read_vector2(double p_min, double p_max, int p_bits);
	Vector3 read_vector3(double p_min, double p_max, int p_bits);
	Quaternion read_quaternion(int p_bits_per_component = 10);
	double read_angle(int p_bits = 12);
	PackedByteArray read_bytes(int p_count);
	bool is_valid() const { return valid; }
	int64_t get_bits_left() const { return int64_t(data.size()) * 8 - bit_pos; }
	void invalidate() { valid = false; }
};
