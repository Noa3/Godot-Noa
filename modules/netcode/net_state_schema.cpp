/**************************************************************************/
/*  net_state_schema.cpp                                                  */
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

#include "net_state_schema.h"

#include "core/io/marshalls.h"
#include "core/object/class_db.h"

void NetStateSchema::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_fields", "fields"), &NetStateSchema::set_fields);
	ClassDB::bind_method(D_METHOD("get_fields"), &NetStateSchema::get_fields);
	ClassDB::bind_method(D_METHOD("get_field_count"), &NetStateSchema::get_field_count);
	ClassDB::bind_method(D_METHOD("get_field_name", "index"), &NetStateSchema::get_field_name);
	ClassDB::bind_method(D_METHOD("get_field_type", "index"), &NetStateSchema::get_field_type);
	ClassDB::bind_method(D_METHOD("find_field", "name"), &NetStateSchema::find_field);
	ClassDB::bind_method(D_METHOD("add_bool", "name"), &NetStateSchema::add_bool);
	ClassDB::bind_method(D_METHOD("add_int", "name", "min", "max"), &NetStateSchema::add_int);
	ClassDB::bind_method(D_METHOD("add_float", "name", "min", "max", "bits"), &NetStateSchema::add_float, DEFVAL(16));
	ClassDB::bind_method(D_METHOD("add_vector2", "name", "min", "max", "bits"), &NetStateSchema::add_vector2, DEFVAL(16));
	ClassDB::bind_method(D_METHOD("add_vector3", "name", "min", "max", "bits"), &NetStateSchema::add_vector3, DEFVAL(16));
	ClassDB::bind_method(D_METHOD("add_quaternion", "name", "bits"), &NetStateSchema::add_quaternion, DEFVAL(10));
	ClassDB::bind_method(D_METHOD("add_angle", "name", "bits"), &NetStateSchema::add_angle, DEFVAL(12));
	ClassDB::bind_method(D_METHOD("add_variant", "name"), &NetStateSchema::add_variant);
	ClassDB::bind_method(D_METHOD("add_world_position", "name", "bits"), &NetStateSchema::add_world_position, DEFVAL(20));
	ClassDB::bind_method(D_METHOD("values_equal", "a", "b"), &NetStateSchema::values_equal);
	ClassDB::bind_method(D_METHOD("quantize", "values"), &NetStateSchema::quantize);
	ClassDB::bind_method(D_METHOD("encode", "values", "baseline"), &NetStateSchema::encode, DEFVAL(Array()));
	ClassDB::bind_method(D_METHOD("decode", "bytes", "baseline"), &NetStateSchema::decode, DEFVAL(Array()));

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "fields", PROPERTY_HINT_ARRAY_TYPE, "Dictionary", PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_EDITOR), "set_fields", "get_fields");

	BIND_ENUM_CONSTANT(FIELD_BOOL);
	BIND_ENUM_CONSTANT(FIELD_INT);
	BIND_ENUM_CONSTANT(FIELD_FLOAT);
	BIND_ENUM_CONSTANT(FIELD_VECTOR2);
	BIND_ENUM_CONSTANT(FIELD_VECTOR3);
	BIND_ENUM_CONSTANT(FIELD_QUATERNION);
	BIND_ENUM_CONSTANT(FIELD_ANGLE);
	BIND_ENUM_CONSTANT(FIELD_VARIANT);
	BIND_ENUM_CONSTANT(FIELD_WORLD_POSITION);
}

void NetStateSchema::set_fields(const Array &p_fields) {
	ERR_FAIL_COND_MSG(p_fields.size() > MAX_FIELDS, vformat("A schema can have at most %d fields.", MAX_FIELDS));
	Vector<Field> parsed;
	for (int i = 0; i < p_fields.size(); i++) {
		ERR_FAIL_COND(p_fields[i].get_type() != Variant::DICTIONARY);
		const Dictionary d = p_fields[i];
		Field f;
		f.name = d.get("name", "");
		const int type = d.get("type", FIELD_FLOAT);
		ERR_FAIL_INDEX(type, FIELD_WORLD_POSITION + 1);
		f.type = FieldType(type);
		f.min = d.get("min", 0.0);
		f.max = d.get("max", 1.0);
		f.bits = d.get("bits", 16);
		ERR_FAIL_COND_MSG(f.bits < 1 || f.bits > 32, "Field bits must be from 1 to 32.");
		parsed.push_back(f);
	}
	fields = parsed;
	emit_changed();
}

Array NetStateSchema::get_fields() const {
	Array out;
	for (const Field &f : fields) {
		Dictionary d;
		d["name"] = f.name;
		d["type"] = int(f.type);
		d["min"] = f.min;
		d["max"] = f.max;
		d["bits"] = f.bits;
		out.push_back(d);
	}
	return out;
}

String NetStateSchema::get_field_name(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, fields.size(), String());
	return fields[p_index].name;
}

NetStateSchema::FieldType NetStateSchema::get_field_type(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, fields.size(), FIELD_VARIANT);
	return fields[p_index].type;
}

int NetStateSchema::find_field(const String &p_name) const {
	for (int i = 0; i < fields.size(); i++) {
		if (fields[i].name == p_name) {
			return i;
		}
	}
	return -1;
}

#define ADD_FIELD_OR_FAIL(m_field) \
	ERR_FAIL_COND_MSG(fields.size() >= MAX_FIELDS, vformat("A schema can have at most %d fields.", MAX_FIELDS)); \
	fields.push_back(m_field); \
	emit_changed();

void NetStateSchema::add_bool(const String &p_name) {
	Field f;
	f.name = p_name;
	f.type = FIELD_BOOL;
	f.bits = 1;
	ADD_FIELD_OR_FAIL(f);
}

void NetStateSchema::add_int(const String &p_name, int64_t p_min, int64_t p_max) {
	ERR_FAIL_COND_MSG(p_max < p_min, "add_int: max must not be smaller than min.");
	ERR_FAIL_COND_MSG(uint64_t(p_max - p_min) >= (uint64_t(1) << 32), "add_int: the range must fit in 32 bits.");
	Field f;
	f.name = p_name;
	f.type = FIELD_INT;
	f.min = double(p_min);
	f.max = double(p_max);
	ADD_FIELD_OR_FAIL(f);
}

void NetStateSchema::add_float(const String &p_name, double p_min, double p_max, int p_bits) {
	ERR_FAIL_COND(p_bits < 1 || p_bits > 32);
	ERR_FAIL_COND_MSG(!(p_max > p_min), "add_float: max must be greater than min.");
	Field f;
	f.name = p_name;
	f.type = FIELD_FLOAT;
	f.min = p_min;
	f.max = p_max;
	f.bits = p_bits;
	ADD_FIELD_OR_FAIL(f);
}

void NetStateSchema::add_vector2(const String &p_name, double p_min, double p_max, int p_bits) {
	ERR_FAIL_COND(p_bits < 1 || p_bits > 32);
	ERR_FAIL_COND_MSG(!(p_max > p_min), "add_vector2: max must be greater than min.");
	Field f;
	f.name = p_name;
	f.type = FIELD_VECTOR2;
	f.min = p_min;
	f.max = p_max;
	f.bits = p_bits;
	ADD_FIELD_OR_FAIL(f);
}

void NetStateSchema::add_vector3(const String &p_name, double p_min, double p_max, int p_bits) {
	ERR_FAIL_COND(p_bits < 1 || p_bits > 32);
	ERR_FAIL_COND_MSG(!(p_max > p_min), "add_vector3: max must be greater than min.");
	Field f;
	f.name = p_name;
	f.type = FIELD_VECTOR3;
	f.min = p_min;
	f.max = p_max;
	f.bits = p_bits;
	ADD_FIELD_OR_FAIL(f);
}

void NetStateSchema::add_quaternion(const String &p_name, int p_bits) {
	ERR_FAIL_COND(p_bits < 4 || p_bits > 16);
	Field f;
	f.name = p_name;
	f.type = FIELD_QUATERNION;
	f.bits = p_bits;
	ADD_FIELD_OR_FAIL(f);
}

void NetStateSchema::add_angle(const String &p_name, int p_bits) {
	ERR_FAIL_COND(p_bits < 1 || p_bits > 32);
	Field f;
	f.name = p_name;
	f.type = FIELD_ANGLE;
	f.bits = p_bits;
	ADD_FIELD_OR_FAIL(f);
}

void NetStateSchema::add_variant(const String &p_name) {
	Field f;
	f.name = p_name;
	f.type = FIELD_VARIANT;
	ADD_FIELD_OR_FAIL(f);
}

static bool _is_simple_type(Variant::Type p_type) {
	switch (p_type) {
		case Variant::NIL:
		case Variant::BOOL:
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::STRING:
		case Variant::STRING_NAME:
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
		case Variant::VECTOR4:
		case Variant::COLOR:
		case Variant::QUATERNION:
			return true;
		default:
			return false;
	}
}

// Checks data from the network before it goes to the general decoder, which would print an error for every
// damaged packet: only simple types, and strings that fit.
bool NetStateSchema::_is_safe_variant_data(const PackedByteArray &p_bytes) {
	if (p_bytes.size() < 4) {
		return false;
	}
	const uint32_t header = decode_uint32(p_bytes.ptr());
	if ((header & 0xFF) >= Variant::VARIANT_MAX || !_is_simple_type(Variant::Type(header & 0xFF))) {
		return false;
	}
	if ((header & 0xFF) == Variant::STRING || (header & 0xFF) == Variant::STRING_NAME) {
		if (p_bytes.size() < 8) {
			return false;
		}
		const uint32_t len = decode_uint32(p_bytes.ptr() + 4);
		if (len > uint32_t(p_bytes.size() - 8)) {
			return false;
		}
	}
	return true;
}

void NetStateSchema::add_world_position(const String &p_name, int p_bits) {
	ERR_FAIL_COND(p_bits < 4 || p_bits > 32);
	Field f;
	f.name = p_name;
	f.type = FIELD_WORLD_POSITION;
	f.bits = p_bits;
	ADD_FIELD_OR_FAIL(f);
}

// The exact world position of the large world module is used by name, so that this module does not depend on it.
static double _world_cell_size() {
	const MethodBind *mb = ClassDB::get_method(SNAME("WorldPosition"), SNAME("get_cell_size"));
	if (!mb) {
		return 1024.0;
	}
	Callable::CallError err;
	const Variant v = mb->call(nullptr, nullptr, 0, err);
	return err.error == Callable::CallError::CALL_OK ? double(v) : 1024.0;
}

int NetStateSchema::_int_bits(const Field &p_field) {
	const uint64_t range = uint64_t(p_field.max - p_field.min);
	int bits = 0;
	while (bits < 64 && (range >> bits) != 0) {
		bits++;
	}
	return bits; // 0 bits when min == max.
}

void NetStateSchema::_write_field(NetBitWriter *p_writer, const Field &p_field, const Variant &p_value) const {
	switch (p_field.type) {
		case FIELD_BOOL:
			p_writer->write_bool(bool(p_value));
			break;
		case FIELD_INT: {
			const int64_t v = CLAMP(int64_t(p_value), int64_t(p_field.min), int64_t(p_field.max));
			p_writer->write_bits(uint64_t(v - int64_t(p_field.min)), _int_bits(p_field));
		} break;
		case FIELD_FLOAT:
			p_writer->write_float(double(p_value), p_field.min, p_field.max, p_field.bits);
			break;
		case FIELD_VECTOR2:
			p_writer->write_vector2(Vector2(p_value), p_field.min, p_field.max, p_field.bits);
			break;
		case FIELD_VECTOR3:
			p_writer->write_vector3(Vector3(p_value), p_field.min, p_field.max, p_field.bits);
			break;
		case FIELD_QUATERNION:
			p_writer->write_quaternion(Quaternion(p_value), p_field.bits);
			break;
		case FIELD_ANGLE:
			p_writer->write_angle(double(p_value), p_field.bits);
			break;
		case FIELD_WORLD_POSITION: {
			Object *obj = p_value;
			const double half = _world_cell_size() * 0.5;
			if (!obj || !ClassDB::is_parent_class(obj->get_class_name(), SNAME("WorldPosition"))) {
				ERR_PRINT(vformat("NetStateSchema: field '%s' needs a WorldPosition.", p_field.name));
				p_writer->write_varint(0);
				p_writer->write_zigzag(0);
				p_writer->write_zigzag(0);
				p_writer->write_zigzag(0);
				p_writer->write_vector3(Vector3(), -half, half, p_field.bits);
				break;
			}
			const Vector3i cell = obj->get(SNAME("cell"));
			p_writer->write_varint(uint64_t(int(obj->get(SNAME("space_id")))));
			p_writer->write_zigzag(cell.x);
			p_writer->write_zigzag(cell.y);
			p_writer->write_zigzag(cell.z);
			p_writer->write_vector3(obj->get(SNAME("offset")), -half, half, p_field.bits);
		} break;
		case FIELD_VARIANT: {
			// Only simple values: objects, arrays and dictionaries cannot be decoded from the network safely.
			int len = 0;
			Error err = encode_variant(p_value, nullptr, len, false);
			Vector<uint8_t> buf;
			if (err == OK && len <= MAX_VARIANT_BYTES) {
				buf.resize(len);
				err = encode_variant(p_value, buf.ptrw(), len, false);
			}
			if (err != OK || len > MAX_VARIANT_BYTES || !_is_simple_type(p_value.get_type())) {
				ERR_PRINT(vformat("NetStateSchema: field '%s' cannot be sent (only simple values: bool, numbers, strings, vectors, colors; at most %d bytes).", p_field.name, MAX_VARIANT_BYTES));
				p_writer->write_varint(0);
				break;
			}
			p_writer->write_varint(uint64_t(len));
			for (int i = 0; i < len; i++) {
				p_writer->write_bits(buf[i], 8);
			}
		} break;
	}
}

Variant NetStateSchema::_read_field(NetBitReader *p_reader, const Field &p_field) const {
	switch (p_field.type) {
		case FIELD_BOOL:
			return p_reader->read_bool();
		case FIELD_INT: {
			const int64_t v = int64_t(p_reader->read_bits(_int_bits(p_field))) + int64_t(p_field.min);
			if (v > int64_t(p_field.max)) {
				p_reader->invalidate();
				return Variant();
			}
			return v;
		}
		case FIELD_FLOAT:
			return p_reader->read_float(p_field.min, p_field.max, p_field.bits);
		case FIELD_VECTOR2:
			return p_reader->read_vector2(p_field.min, p_field.max, p_field.bits);
		case FIELD_VECTOR3:
			return p_reader->read_vector3(p_field.min, p_field.max, p_field.bits);
		case FIELD_QUATERNION:
			return p_reader->read_quaternion(p_field.bits);
		case FIELD_ANGLE:
			return p_reader->read_angle(p_field.bits);
		case FIELD_WORLD_POSITION: {
			const uint64_t space = p_reader->read_varint();
			const int64_t cx = p_reader->read_zigzag();
			const int64_t cy = p_reader->read_zigzag();
			const int64_t cz = p_reader->read_zigzag();
			const double half = _world_cell_size() * 0.5;
			const Vector3 offset = p_reader->read_vector3(-half, half, p_field.bits);
			if (!p_reader->is_valid() || space > uint64_t(INT32_MAX) || Math::abs(cx) > INT32_MAX || Math::abs(cy) > INT32_MAX || Math::abs(cz) > INT32_MAX) {
				p_reader->invalidate();
				return Variant();
			}
			Variant created = ClassDB::instantiate(SNAME("WorldPosition"));
			Object *obj = created;
			if (!obj) {
				p_reader->invalidate(); // The large world module is not part of this build.
				return Variant();
			}
			obj->set(SNAME("space_id"), int(space));
			obj->set(SNAME("cell"), Vector3i(int32_t(cx), int32_t(cy), int32_t(cz)));
			obj->set(SNAME("offset"), offset);
			return created;
		}
		case FIELD_VARIANT: {
			const uint64_t len = p_reader->read_varint();
			if (len > uint64_t(MAX_VARIANT_BYTES)) {
				p_reader->invalidate();
				return Variant();
			}
			if (len == 0) {
				return Variant();
			}
			const PackedByteArray bytes = p_reader->read_bytes(int(len));
			if (!p_reader->is_valid()) {
				return Variant();
			}
			if (!_is_safe_variant_data(bytes)) {
				p_reader->invalidate();
				return Variant();
			}
			Variant v;
			int used = 0;
			if (decode_variant(v, bytes.ptr(), bytes.size(), &used, false) != OK) {
				p_reader->invalidate();
				return Variant();
			}
			return v;
		}
	}
	return Variant();
}

Ref<NetStateSchema> NetStateSchema::create_from_sample(const Dictionary &p_sample, double p_float_range) {
	Ref<NetStateSchema> schema;
	schema.instantiate();
	for (const Variant &key : p_sample.keys()) {
		const String name = key;
		const Variant &v = p_sample[key];
		switch (v.get_type()) {
			case Variant::BOOL:
				schema->add_bool(name);
				break;
			case Variant::INT:
				schema->add_int(name, -32768, 32767);
				break;
			case Variant::FLOAT:
				schema->add_float(name, -p_float_range, p_float_range, 12);
				break;
			case Variant::VECTOR2:
				schema->add_vector2(name, -p_float_range, p_float_range, 12);
				break;
			case Variant::VECTOR3:
				schema->add_vector3(name, -p_float_range, p_float_range, 12);
				break;
			case Variant::QUATERNION:
				schema->add_quaternion(name, 10);
				break;
			default:
				schema->add_variant(name);
				break;
		}
	}
	return schema;
}

Array NetStateSchema::quantize(const Array &p_values) const {
	ERR_FAIL_COND_V_MSG(p_values.size() != fields.size(), Array(), vformat("NetStateSchema: expected %d values, got %d.", fields.size(), p_values.size()));
	Array out;
	for (int i = 0; i < fields.size(); i++) {
		Ref<NetBitWriter> w;
		w.instantiate();
		_write_field(w.ptr(), fields[i], p_values[i]);
		Ref<NetBitReader> r;
		r.instantiate();
		r->set_bytes(w->get_bytes());
		out.push_back(_read_field(r.ptr(), fields[i]));
	}
	return out;
}

bool NetStateSchema::values_equal(const Array &p_a, const Array &p_b) const {
	if (p_a.size() != fields.size() || p_b.size() != fields.size()) {
		return false;
	}
	for (int i = 0; i < fields.size(); i++) {
		Ref<NetBitWriter> a;
		a.instantiate();
		Ref<NetBitWriter> b;
		b.instantiate();
		_write_field(a.ptr(), fields[i], p_a[i]);
		_write_field(b.ptr(), fields[i], p_b[i]);
		if (a->get_bytes() != b->get_bytes()) {
			return false;
		}
	}
	return true;
}

bool NetStateSchema::encode_into(NetBitWriter *p_writer, const Array &p_values, const Array &p_baseline) const {
	ERR_FAIL_COND_V_MSG(p_values.size() != fields.size(), false, vformat("NetStateSchema: expected %d values, got %d.", fields.size(), p_values.size()));
	const bool delta = !p_baseline.is_empty();
	ERR_FAIL_COND_V_MSG(delta && p_baseline.size() != fields.size(), false, "NetStateSchema: the baseline must have one value per field.");
	p_writer->write_bool(delta);
	if (!delta) {
		for (int i = 0; i < fields.size(); i++) {
			_write_field(p_writer, fields[i], p_values[i]);
		}
		return true;
	}
	// Which fields changed (compared as packed bits, so noise below the step size is not sent)?
	Vector<bool> changed;
	changed.resize(fields.size());
	for (int i = 0; i < fields.size(); i++) {
		Ref<NetBitWriter> a;
		a.instantiate();
		Ref<NetBitWriter> b;
		b.instantiate();
		_write_field(a.ptr(), fields[i], p_values[i]);
		_write_field(b.ptr(), fields[i], p_baseline[i]);
		changed.write[i] = a->get_bytes() != b->get_bytes();
		p_writer->write_bool(changed[i]);
	}
	for (int i = 0; i < fields.size(); i++) {
		if (changed[i]) {
			_write_field(p_writer, fields[i], p_values[i]);
		}
	}
	return true;
}

PackedByteArray NetStateSchema::encode(const Array &p_values, const Array &p_baseline) const {
	Ref<NetBitWriter> w;
	w.instantiate();
	if (!encode_into(w.ptr(), p_values, p_baseline)) {
		return PackedByteArray();
	}
	return w->get_bytes();
}

Array NetStateSchema::decode_from(NetBitReader *p_reader, const Array &p_baseline) const {
	const bool delta = p_reader->read_bool();
	if (!p_reader->is_valid()) {
		return Array();
	}
	Array out;
	if (!delta) {
		for (int i = 0; i < fields.size(); i++) {
			out.push_back(_read_field(p_reader, fields[i]));
		}
		return p_reader->is_valid() ? out : Array();
	}
	Vector<bool> changed;
	changed.resize(fields.size());
	for (int i = 0; i < fields.size(); i++) {
		changed.write[i] = p_reader->read_bool();
	}
	const bool have_baseline = p_baseline.size() == fields.size();
	for (int i = 0; i < fields.size(); i++) {
		if (changed[i]) {
			const Variant v = _read_field(p_reader, fields[i]);
			out.push_back(v);
		} else {
			out.push_back(have_baseline ? p_baseline[i] : Variant());
		}
	}
	if (!p_reader->is_valid() || !have_baseline) {
		return Array();
	}
	return out;
}

Array NetStateSchema::decode(const PackedByteArray &p_bytes, const Array &p_baseline) const {
	Ref<NetBitReader> r;
	r.instantiate();
	r->set_bytes(p_bytes);
	return decode_from(r.ptr(), p_baseline);
}
