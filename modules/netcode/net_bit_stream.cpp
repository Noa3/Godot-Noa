/**************************************************************************/
/*  net_bit_stream.cpp                                                    */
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

#include "net_bit_stream.h"

#include "core/math/quaternion.h"
#include "core/object/class_db.h"

void NetBitWriter::_bind_methods() {
	ClassDB::bind_method(D_METHOD("write_bits", "value", "bits"), &NetBitWriter::write_bits);
	ClassDB::bind_method(D_METHOD("write_bool", "value"), &NetBitWriter::write_bool);
	ClassDB::bind_method(D_METHOD("write_uint", "value", "bits"), &NetBitWriter::write_uint);
	ClassDB::bind_method(D_METHOD("write_varint", "value"), &NetBitWriter::write_varint);
	ClassDB::bind_method(D_METHOD("write_zigzag", "value"), &NetBitWriter::write_zigzag);
	ClassDB::bind_method(D_METHOD("write_float", "value", "min", "max", "bits"), &NetBitWriter::write_float);
	ClassDB::bind_method(D_METHOD("write_vector2", "value", "min", "max", "bits"), &NetBitWriter::write_vector2);
	ClassDB::bind_method(D_METHOD("write_vector3", "value", "min", "max", "bits"), &NetBitWriter::write_vector3);
	ClassDB::bind_method(D_METHOD("write_quaternion", "value", "bits_per_component"), &NetBitWriter::write_quaternion, DEFVAL(10));
	ClassDB::bind_method(D_METHOD("write_angle", "radians", "bits"), &NetBitWriter::write_angle, DEFVAL(12));
	ClassDB::bind_method(D_METHOD("write_bytes", "data"), &NetBitWriter::write_bytes);
	ClassDB::bind_method(D_METHOD("get_bit_count"), &NetBitWriter::get_bit_count);
	ClassDB::bind_method(D_METHOD("get_bytes"), &NetBitWriter::get_bytes);
	ClassDB::bind_method(D_METHOD("clear"), &NetBitWriter::clear);
	ClassDB::bind_static_method("NetBitWriter", D_METHOD("quantize_float", "value", "min", "max", "bits"), &NetBitWriter::quantize_float);
}

uint64_t NetBitWriter::float_to_bits(double p_value, double p_min, double p_max, int p_bits) {
	const uint64_t max_int = p_bits >= 64 ? UINT64_MAX : ((uint64_t(1) << p_bits) - 1);
	if (!(p_max > p_min) || !Math::is_finite(p_value)) {
		return 0;
	}
	const double t = CLAMP((p_value - p_min) / (p_max - p_min), 0.0, 1.0);
	return uint64_t(Math::round(t * double(max_int)));
}

double NetBitWriter::bits_to_float(uint64_t p_bits, double p_min, double p_max, int p_bits_count) {
	const uint64_t max_int = p_bits_count >= 64 ? UINT64_MAX : ((uint64_t(1) << p_bits_count) - 1);
	if (max_int == 0) {
		return p_min;
	}
	return p_min + (p_max - p_min) * (double(p_bits) / double(max_int));
}

double NetBitWriter::quantize_float(double p_value, double p_min, double p_max, int p_bits) {
	return bits_to_float(float_to_bits(p_value, p_min, p_max, p_bits), p_min, p_max, p_bits);
}

void NetBitWriter::write_bits(uint64_t p_value, int p_bits) {
	ERR_FAIL_COND(p_bits < 0 || p_bits > 64);
	// Written in pieces of at most 32 bits so that the scratch (64 bit) never overflows.
	while (p_bits > 0) {
		const int n = MIN(p_bits, 32);
		const uint64_t part = p_value & ((uint64_t(1) << n) - 1);
		scratch |= part << scratch_bits;
		scratch_bits += n;
		bit_count += n;
		while (scratch_bits >= 8) {
			bytes.push_back(uint8_t(scratch & 0xFF));
			scratch >>= 8;
			scratch_bits -= 8;
		}
		p_value >>= n;
		p_bits -= n;
	}
}

void NetBitWriter::write_uint(int64_t p_value, int p_bits) {
	ERR_FAIL_COND(p_bits < 0 || p_bits > 63);
	ERR_FAIL_COND_MSG(p_value < 0 || (uint64_t(p_value) >> p_bits) != 0, "NetBitWriter.write_uint: the value does not fit in the bits.");
	write_bits(uint64_t(p_value), p_bits);
}

void NetBitWriter::write_varint(uint64_t p_value) {
	// 7 bits per byte, the 8th says that more follow.
	do {
		uint8_t b = p_value & 0x7F;
		p_value >>= 7;
		if (p_value) {
			b |= 0x80;
		}
		write_bits(b, 8);
	} while (p_value);
}

void NetBitWriter::write_zigzag(int64_t p_value) {
	write_varint((uint64_t(p_value) << 1) ^ uint64_t(p_value >> 63));
}

void NetBitWriter::write_float(double p_value, double p_min, double p_max, int p_bits) {
	ERR_FAIL_COND(p_bits < 1 || p_bits > 32);
	write_bits(float_to_bits(p_value, p_min, p_max, p_bits), p_bits);
}

void NetBitWriter::write_vector2(const Vector2 &p_value, double p_min, double p_max, int p_bits) {
	write_float(p_value.x, p_min, p_max, p_bits);
	write_float(p_value.y, p_min, p_max, p_bits);
}

void NetBitWriter::write_vector3(const Vector3 &p_value, double p_min, double p_max, int p_bits) {
	write_float(p_value.x, p_min, p_max, p_bits);
	write_float(p_value.y, p_min, p_max, p_bits);
	write_float(p_value.z, p_min, p_max, p_bits);
}

void NetBitWriter::write_quaternion(const Quaternion &p_value, int p_bits_per_component) {
	ERR_FAIL_COND(p_bits_per_component < 4 || p_bits_per_component > 16);
	// "Smallest three": the largest component follows from the others (unit length), so only its index and the
	// other three are sent. The sign is fixed so that the largest component is positive.
	Quaternion q = p_value.is_finite() ? p_value : Quaternion();
	if (!q.is_normalized()) {
		q = q.length_squared() > CMP_EPSILON ? q.normalized() : Quaternion();
	}
	const real_t comps[4] = { q.x, q.y, q.z, q.w };
	int largest = 0;
	for (int i = 1; i < 4; i++) {
		if (Math::abs(comps[i]) > Math::abs(comps[largest])) {
			largest = i;
		}
	}
	const double sign = comps[largest] < 0 ? -1.0 : 1.0;
	write_bits(largest, 2);
	const double range = 0.70710678118654752; // The others are at most 1/sqrt(2).
	for (int i = 0; i < 4; i++) {
		if (i != largest) {
			write_float(comps[i] * sign, -range, range, p_bits_per_component);
		}
	}
}

void NetBitWriter::write_angle(double p_radians, int p_bits) {
	ERR_FAIL_COND(p_bits < 1 || p_bits > 32);
	const double a = Math::fposmod(p_radians, Math::TAU);
	const uint64_t steps = uint64_t(1) << p_bits;
	write_bits(uint64_t(Math::round(a / Math::TAU * double(steps))) % steps, p_bits);
}

void NetBitWriter::write_bytes(const PackedByteArray &p_data) {
	for (int i = 0; i < p_data.size(); i++) {
		write_bits(p_data[i], 8);
	}
}

void NetBitWriter::append(const NetBitWriter *p_other) {
	ERR_FAIL_NULL(p_other);
	// Copy bit by bit in pieces of 8: the other writer is a few bytes long, this is not a hot path.
	const PackedByteArray other = p_other->get_bytes();
	int64_t left = p_other->bit_count;
	for (int i = 0; i < other.size() && left > 0; i++) {
		const int n = int(MIN(int64_t(8), left));
		write_bits(other[i], n);
		left -= n;
	}
}

PackedByteArray NetBitWriter::get_bytes() const {
	PackedByteArray out;
	out.resize(bytes.size() + (scratch_bits > 0 ? 1 : 0));
	if (bytes.size() > 0) {
		memcpy(out.ptrw(), bytes.ptr(), bytes.size());
	}
	if (scratch_bits > 0) {
		out.set(bytes.size(), uint8_t(scratch & 0xFF));
	}
	return out;
}

void NetBitWriter::clear() {
	bytes.clear();
	scratch = 0;
	scratch_bits = 0;
	bit_count = 0;
}

void NetBitReader::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_bytes", "bytes"), &NetBitReader::set_bytes);
	ClassDB::bind_method(D_METHOD("read_bits", "bits"), &NetBitReader::read_bits);
	ClassDB::bind_method(D_METHOD("read_bool"), &NetBitReader::read_bool);
	ClassDB::bind_method(D_METHOD("read_uint", "bits"), &NetBitReader::read_uint);
	ClassDB::bind_method(D_METHOD("read_varint"), &NetBitReader::read_varint);
	ClassDB::bind_method(D_METHOD("read_zigzag"), &NetBitReader::read_zigzag);
	ClassDB::bind_method(D_METHOD("read_float", "min", "max", "bits"), &NetBitReader::read_float);
	ClassDB::bind_method(D_METHOD("read_vector2", "min", "max", "bits"), &NetBitReader::read_vector2);
	ClassDB::bind_method(D_METHOD("read_vector3", "min", "max", "bits"), &NetBitReader::read_vector3);
	ClassDB::bind_method(D_METHOD("read_quaternion", "bits_per_component"), &NetBitReader::read_quaternion, DEFVAL(10));
	ClassDB::bind_method(D_METHOD("read_angle", "bits"), &NetBitReader::read_angle, DEFVAL(12));
	ClassDB::bind_method(D_METHOD("read_bytes", "count"), &NetBitReader::read_bytes);
	ClassDB::bind_method(D_METHOD("is_valid"), &NetBitReader::is_valid);
	ClassDB::bind_method(D_METHOD("get_bits_left"), &NetBitReader::get_bits_left);
}

void NetBitReader::set_bytes(const PackedByteArray &p_bytes) {
	data.resize(p_bytes.size());
	if (p_bytes.size() > 0) {
		memcpy(data.ptrw(), p_bytes.ptr(), p_bytes.size());
	}
	bit_pos = 0;
	valid = true;
}

uint64_t NetBitReader::read_bits(int p_bits) {
	if (p_bits < 0 || p_bits > 64 || !valid || get_bits_left() < p_bits) {
		valid = false;
		return 0;
	}
	uint64_t out = 0;
	int got = 0;
	while (got < p_bits) {
		const int byte_index = int(bit_pos >> 3);
		const int bit_offset = int(bit_pos & 7);
		const int take = MIN(8 - bit_offset, p_bits - got);
		const uint64_t part = (uint64_t(data[byte_index]) >> bit_offset) & ((uint64_t(1) << take) - 1);
		out |= part << got;
		got += take;
		bit_pos += take;
	}
	return out;
}

uint64_t NetBitReader::read_varint() {
	uint64_t out = 0;
	for (int shift = 0; shift < 70; shift += 7) {
		const uint64_t b = read_bits(8);
		if (!valid) {
			return 0;
		}
		out |= (b & 0x7F) << shift;
		if (!(b & 0x80)) {
			return out;
		}
	}
	valid = false; // Longer than any 64 bit number.
	return 0;
}

int64_t NetBitReader::read_zigzag() {
	const uint64_t v = read_varint();
	return int64_t(v >> 1) ^ -int64_t(v & 1);
}

double NetBitReader::read_float(double p_min, double p_max, int p_bits) {
	if (p_bits < 1 || p_bits > 32) {
		valid = false;
		return 0.0;
	}
	return NetBitWriter::bits_to_float(read_bits(p_bits), p_min, p_max, p_bits);
}

Vector2 NetBitReader::read_vector2(double p_min, double p_max, int p_bits) {
	const double x = read_float(p_min, p_max, p_bits);
	const double y = read_float(p_min, p_max, p_bits);
	return Vector2(x, y);
}

Vector3 NetBitReader::read_vector3(double p_min, double p_max, int p_bits) {
	const double x = read_float(p_min, p_max, p_bits);
	const double y = read_float(p_min, p_max, p_bits);
	const double z = read_float(p_min, p_max, p_bits);
	return Vector3(x, y, z);
}

Quaternion NetBitReader::read_quaternion(int p_bits_per_component) {
	if (p_bits_per_component < 4 || p_bits_per_component > 16) {
		valid = false;
		return Quaternion();
	}
	const int largest = int(read_bits(2));
	const double range = 0.70710678118654752;
	double comps[4] = { 0, 0, 0, 0 };
	double sum = 0.0;
	for (int i = 0; i < 4; i++) {
		if (i != largest) {
			comps[i] = read_float(-range, range, p_bits_per_component);
			sum += comps[i] * comps[i];
		}
	}
	comps[largest] = Math::sqrt(MAX(0.0, 1.0 - sum));
	return Quaternion(comps[0], comps[1], comps[2], comps[3]).normalized();
}

double NetBitReader::read_angle(int p_bits) {
	if (p_bits < 1 || p_bits > 32) {
		valid = false;
		return 0.0;
	}
	const uint64_t steps = uint64_t(1) << p_bits;
	return double(read_bits(p_bits)) / double(steps) * Math::TAU;
}

PackedByteArray NetBitReader::read_bytes(int p_count) {
	PackedByteArray out;
	if (p_count < 0 || get_bits_left() < int64_t(p_count) * 8) {
		valid = false;
		return out;
	}
	out.resize(p_count);
	for (int i = 0; i < p_count; i++) {
		out.set(i, uint8_t(read_bits(8)));
	}
	return out;
}
