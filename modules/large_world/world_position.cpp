/**************************************************************************/
/*  world_position.cpp                                                    */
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

#include "world_position.h"

#include "core/config/project_settings.h"
#include "core/io/marshalls.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"

double WorldPosition::cell_size = 1024.0;

void WorldPosition::init_settings() {
	GLOBAL_DEF_RST(PropertyInfo(Variant::FLOAT, "large_world/cell_size", PROPERTY_HINT_RANGE, "1,1048576,1,or_greater,suffix:m"), 1024.0);
	set_cell_size_internal(GLOBAL_GET("large_world/cell_size"));
}

void WorldPosition::set_cell_size_internal(double p_size) {
	if (!(p_size >= 1.0)) {
		p_size = 1.0;
	}
	// A power of two keeps every shift by whole cells exact in a 32-bit float.
	cell_size = Math::pow(2.0, Math::round(Math::log(p_size) / Math::log(2.0)));
}

// Offsets are kept as 32-bit values in every build (the byte format has 32 bits), so a position is the same
// in a single and in a double precision build, and survives a trip through bytes unchanged.
static _FORCE_INLINE_ real_t _q(double p_value) {
	return (real_t)(float)p_value;
}

void WorldPosition::_normalize() {
	const double cs = cell_size;
	for (int i = 0; i < 3; i++) {
		const double o = offset[i];
		const double n = Math::floor((o + cs * 0.5) / cs);
		if (n != 0.0) {
			cell[i] += (int32_t)n;
			offset[i] = _q(o - n * cs);
		}
	}
}

void WorldPosition::set_offset(const Vector3 &p_offset) {
	for (int i = 0; i < 3; i++) {
		offset[i] = _q((double)p_offset[i]);
	}
	_normalize();
}

Ref<WorldPosition> WorldPosition::create(const Vector3i &p_cell, const Vector3 &p_offset, int p_space_id) {
	Ref<WorldPosition> p;
	p.instantiate();
	p->space_id = p_space_id;
	p->cell = p_cell;
	p->set_offset(p_offset);
	return p;
}

Ref<WorldPosition> WorldPosition::from_doubles(double p_x, double p_y, double p_z, int p_space_id) {
	Ref<WorldPosition> p;
	p.instantiate();
	p->space_id = p_space_id;
	const double v[3] = { p_x, p_y, p_z };
	for (int i = 0; i < 3; i++) {
		const double n = Math::floor((v[i] + cell_size * 0.5) / cell_size);
		p->cell[i] = (int32_t)n;
		p->offset[i] = _q(v[i] - n * cell_size);
	}
	return p;
}

Ref<WorldPosition> WorldPosition::from_local(const Vector3 &p_local, const Vector3i &p_origin_cell, int p_space_id) {
	Ref<WorldPosition> p;
	p.instantiate();
	p->space_id = p_space_id;
	p->cell = p_origin_cell;
	p->set_offset(p_local);
	return p;
}

void WorldPosition::get_doubles(double r_out[3]) const {
	for (int i = 0; i < 3; i++) {
		r_out[i] = (double)cell[i] * cell_size + (double)offset[i];
	}
}

PackedFloat64Array WorldPosition::to_doubles() const {
	double v[3];
	get_doubles(v);
	PackedFloat64Array a;
	a.push_back(v[0]);
	a.push_back(v[1]);
	a.push_back(v[2]);
	return a;
}

Vector3 WorldPosition::relative_to(const Ref<WorldPosition> &p_other) const {
	ERR_FAIL_COND_V(p_other.is_null(), Vector3());
	ERR_FAIL_COND_V_MSG(p_other->space_id != space_id, Vector3(), vformat("Cannot measure between two different spaces (%d and %d).", space_id, p_other->space_id));
	Vector3 r;
	for (int i = 0; i < 3; i++) {
		r[i] = (real_t)((double)((int64_t)cell[i] - (int64_t)p_other->cell[i]) * cell_size + ((double)offset[i] - (double)p_other->offset[i]));
	}
	return r;
}

Vector3 WorldPosition::to_local(const Vector3i &p_origin_cell) const {
	Vector3 r;
	for (int i = 0; i < 3; i++) {
		r[i] = (real_t)((double)((int64_t)cell[i] - (int64_t)p_origin_cell[i]) * cell_size + (double)offset[i]);
	}
	return r;
}

Ref<WorldPosition> WorldPosition::moved_by(const Vector3 &p_delta) const {
	Ref<WorldPosition> p;
	p.instantiate();
	p->space_id = space_id;
	p->cell = cell;
	for (int i = 0; i < 3; i++) {
		const double o = (double)offset[i] + (double)p_delta[i];
		const double n = Math::floor((o + cell_size * 0.5) / cell_size);
		p->cell[i] = (int32_t)((int64_t)cell[i] + (int64_t)n);
		p->offset[i] = _q(o - n * cell_size);
	}
	return p;
}

double WorldPosition::distance_squared_to(const Ref<WorldPosition> &p_other) const {
	ERR_FAIL_COND_V(p_other.is_null(), 0.0);
	ERR_FAIL_COND_V_MSG(p_other->space_id != space_id, 0.0, vformat("Cannot measure between two different spaces (%d and %d).", space_id, p_other->space_id));
	double sum = 0.0;
	for (int i = 0; i < 3; i++) {
		const double d = (double)((int64_t)cell[i] - (int64_t)p_other->cell[i]) * cell_size + ((double)offset[i] - (double)p_other->offset[i]);
		sum += d * d;
	}
	return sum;
}

double WorldPosition::distance_to(const Ref<WorldPosition> &p_other) const {
	return Math::sqrt(distance_squared_to(p_other));
}

Ref<WorldPosition> WorldPosition::lerp_to(const Ref<WorldPosition> &p_to, double p_weight) const {
	ERR_FAIL_COND_V(p_to.is_null(), Ref<WorldPosition>());
	ERR_FAIL_COND_V_MSG(p_to->space_id != space_id, Ref<WorldPosition>(), "Cannot interpolate between two different spaces.");
	// Differences of whole cells are summed in 64 bits, so the weight is applied to an exact value.
	Ref<WorldPosition> p;
	p.instantiate();
	p->space_id = space_id;
	p->cell = cell;
	for (int i = 0; i < 3; i++) {
		const double d = (double)((int64_t)p_to->cell[i] - (int64_t)cell[i]) * cell_size + ((double)p_to->offset[i] - (double)offset[i]);
		const double o = (double)offset[i] + d * p_weight;
		const double n = Math::floor((o + cell_size * 0.5) / cell_size);
		p->cell[i] = (int32_t)((int64_t)cell[i] + (int64_t)n);
		p->offset[i] = _q(o - n * cell_size);
	}
	return p;
}

bool WorldPosition::is_equal(const Ref<WorldPosition> &p_other) const {
	if (p_other.is_null()) {
		return false;
	}
	return space_id == p_other->space_id && cell == p_other->cell && offset == p_other->offset;
}

bool WorldPosition::is_equal_approx(const Ref<WorldPosition> &p_other, double p_epsilon) const {
	if (p_other.is_null() || p_other->space_id != space_id) {
		return false;
	}
	return distance_squared_to(p_other) <= p_epsilon * p_epsilon;
}

Ref<WorldPosition> WorldPosition::duplicate() const {
	Ref<WorldPosition> p;
	p.instantiate();
	p->space_id = space_id;
	p->cell = cell;
	p->offset = offset;
	return p;
}

PackedByteArray WorldPosition::to_bytes() const {
	PackedByteArray b;
	b.resize(BYTES_SIZE);
	uint8_t *w = b.ptrw();
	w[0] = BYTES_VERSION;
	encode_uint32((uint32_t)space_id, w + 1);
	for (int i = 0; i < 3; i++) {
		encode_uint32((uint32_t)cell[i], w + 5 + i * 4);
		encode_float((float)offset[i], w + 17 + i * 4);
	}
	return b;
}

Ref<WorldPosition> WorldPosition::from_bytes(const PackedByteArray &p_bytes) {
	ERR_FAIL_COND_V_MSG(p_bytes.size() < BYTES_SIZE, Ref<WorldPosition>(), "WorldPosition bytes are too short.");
	const uint8_t *r = p_bytes.ptr();
	ERR_FAIL_COND_V_MSG(r[0] != BYTES_VERSION, Ref<WorldPosition>(), vformat("Unknown WorldPosition byte format version %d.", r[0]));
	Ref<WorldPosition> p;
	p.instantiate();
	p->space_id = (int32_t)decode_uint32(r + 1);
	Vector3 off;
	for (int i = 0; i < 3; i++) {
		p->cell[i] = (int32_t)decode_uint32(r + 5 + i * 4);
		off[i] = decode_float(r + 17 + i * 4);
	}
	p->set_offset(off);
	return p;
}

String WorldPosition::_to_string() {
	return vformat("WorldPosition(space %d, cell %s, offset %s)", space_id, Vector3(cell), offset);
}

void WorldPosition::_bind_methods() {
	ClassDB::bind_static_method("WorldPosition", D_METHOD("create", "cell", "offset", "space_id"), &WorldPosition::create, DEFVAL(0));
	ClassDB::bind_static_method("WorldPosition", D_METHOD("from_doubles", "x", "y", "z", "space_id"), &WorldPosition::from_doubles, DEFVAL(0));
	ClassDB::bind_static_method("WorldPosition", D_METHOD("from_bytes", "bytes"), &WorldPosition::from_bytes);
	ClassDB::bind_static_method("WorldPosition", D_METHOD("get_cell_size"), &WorldPosition::get_cell_size);

	ClassDB::bind_method(D_METHOD("set_space_id", "space_id"), &WorldPosition::set_space_id);
	ClassDB::bind_method(D_METHOD("get_space_id"), &WorldPosition::get_space_id);
	ClassDB::bind_method(D_METHOD("set_cell", "cell"), &WorldPosition::set_cell);
	ClassDB::bind_method(D_METHOD("get_cell"), &WorldPosition::get_cell);
	ClassDB::bind_method(D_METHOD("set_offset", "offset"), &WorldPosition::set_offset);
	ClassDB::bind_method(D_METHOD("get_offset"), &WorldPosition::get_offset);

	ClassDB::bind_method(D_METHOD("to_doubles"), &WorldPosition::to_doubles);
	ClassDB::bind_method(D_METHOD("relative_to", "other"), &WorldPosition::relative_to);
	ClassDB::bind_method(D_METHOD("moved_by", "delta"), &WorldPosition::moved_by);
	ClassDB::bind_method(D_METHOD("distance_to", "other"), &WorldPosition::distance_to);
	ClassDB::bind_method(D_METHOD("distance_squared_to", "other"), &WorldPosition::distance_squared_to);
	ClassDB::bind_method(D_METHOD("lerp_to", "to", "weight"), &WorldPosition::lerp_to);
	ClassDB::bind_method(D_METHOD("is_equal", "other"), &WorldPosition::is_equal);
	ClassDB::bind_method(D_METHOD("is_equal_approx", "other", "epsilon"), &WorldPosition::is_equal_approx, DEFVAL(0.001));
	ClassDB::bind_method(D_METHOD("duplicate"), &WorldPosition::duplicate);
	ClassDB::bind_method(D_METHOD("to_bytes"), &WorldPosition::to_bytes);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "space_id"), "set_space_id", "get_space_id");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3I, "cell"), "set_cell", "get_cell");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "offset"), "set_offset", "get_offset");
}
