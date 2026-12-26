/**************************************************************************/
/*  net_state_schema.h                                                    */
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

#include "net_bit_stream.h"

#include "core/io/resource.h"

// Describes the values of one networked object (their types and how exact they must be) and packs them into as few
// bits as possible. A state can be sent in full, or as a difference to a state the receiver is known to have.
class NetStateSchema : public Resource {
	GDCLASS(NetStateSchema, Resource);

public:
	enum FieldType {
		FIELD_BOOL,
		FIELD_INT,
		FIELD_FLOAT,
		FIELD_VECTOR2,
		FIELD_VECTOR3,
		FIELD_QUATERNION,
		FIELD_ANGLE,
		FIELD_VARIANT,
		FIELD_WORLD_POSITION,
	};

	struct Field {
		String name;
		FieldType type = FIELD_FLOAT;
		double min = 0.0;
		double max = 1.0;
		int bits = 16;
	};

	static constexpr int MAX_FIELDS = 256;
	static constexpr int MAX_VARIANT_BYTES = 1024;

private:
	Vector<Field> fields;

	void _write_field(NetBitWriter *p_writer, const Field &p_field, const Variant &p_value) const;
	Variant _read_field(NetBitReader *p_reader, const Field &p_field) const;
	static int _int_bits(const Field &p_field);
	static bool _is_safe_variant_data(const PackedByteArray &p_bytes);

protected:
	static void _bind_methods();

public:
	void set_fields(const Array &p_fields);
	Array get_fields() const;
	int get_field_count() const { return fields.size(); }
	String get_field_name(int p_index) const;
	FieldType get_field_type(int p_index) const;
	int find_field(const String &p_name) const;

	void add_bool(const String &p_name);
	void add_int(const String &p_name, int64_t p_min, int64_t p_max);
	void add_float(const String &p_name, double p_min, double p_max, int p_bits = 16);
	void add_vector2(const String &p_name, double p_min, double p_max, int p_bits = 16);
	void add_vector3(const String &p_name, double p_min, double p_max, int p_bits = 16);
	void add_quaternion(const String &p_name, int p_bits = 10);
	void add_angle(const String &p_name, int p_bits = 12);
	void add_variant(const String &p_name);
	void add_world_position(const String &p_name, int p_bits = 20);

	// Returns the values as the receiver sees them after packing and unpacking.
	// A schema with one field per entry of a sample dictionary (bool, int, float, Vector2/3, Quaternion; the rest
	// travels as a simple variant). Floats get 12 bits in [-range, range]. Used for the inputs of players.
	static Ref<NetStateSchema> create_from_sample(const Dictionary &p_sample, double p_float_range = 1.0);
	Array quantize(const Array &p_values) const;
	PackedByteArray encode(const Array &p_values, const Array &p_baseline = Array()) const;
	// The same, into a stream that holds more than one state. Returns false if the values do not fit the schema.
	bool encode_into(NetBitWriter *p_writer, const Array &p_values, const Array &p_baseline = Array()) const;
	// Reads one state from the stream and leaves the stream after it. Returns an empty array if a baseline was
	// needed and is missing (the stream is still advanced past the state); check the reader's is_valid() for damage.
	Array decode_from(NetBitReader *p_reader, const Array &p_baseline = Array()) const;
	bool values_equal(const Array &p_a, const Array &p_b) const;
	// Returns an empty array if the data is damaged or does not fit the schema.
	Array decode(const PackedByteArray &p_bytes, const Array &p_baseline = Array()) const;
};

VARIANT_ENUM_CAST(NetStateSchema::FieldType);
