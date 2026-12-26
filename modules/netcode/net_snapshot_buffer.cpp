/**************************************************************************/
/*  net_snapshot_buffer.cpp                                               */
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

#include "net_snapshot_buffer.h"

#include "core/math/basis.h"
#include "core/math/color.h"
#include "core/math/quaternion.h"
#include "core/math/transform_2d.h"
#include "core/math/transform_3d.h"
#include "core/object/class_db.h"

void NetSnapshotBuffer::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_capacity", "capacity"), &NetSnapshotBuffer::set_capacity);
	ClassDB::bind_method(D_METHOD("get_capacity"), &NetSnapshotBuffer::get_capacity);
	ClassDB::bind_method(D_METHOD("set_max_extrapolation", "seconds"), &NetSnapshotBuffer::set_max_extrapolation);
	ClassDB::bind_method(D_METHOD("get_max_extrapolation"), &NetSnapshotBuffer::get_max_extrapolation);
	ClassDB::bind_method(D_METHOD("set_teleport_distance", "distance"), &NetSnapshotBuffer::set_teleport_distance);
	ClassDB::bind_method(D_METHOD("get_teleport_distance"), &NetSnapshotBuffer::get_teleport_distance);

	ClassDB::bind_method(D_METHOD("set_angle_indices", "indices"), &NetSnapshotBuffer::set_angle_indices);
	ClassDB::bind_method(D_METHOD("get_angle_indices"), &NetSnapshotBuffer::get_angle_indices);

	ClassDB::bind_method(D_METHOD("push", "time", "values"), &NetSnapshotBuffer::push);
	ClassDB::bind_method(D_METHOD("sample", "time"), &NetSnapshotBuffer::sample);
	ClassDB::bind_method(D_METHOD("has_samples_around", "time"), &NetSnapshotBuffer::has_samples_around);
	ClassDB::bind_method(D_METHOD("get_size"), &NetSnapshotBuffer::get_size);
	ClassDB::bind_method(D_METHOD("get_oldest_time"), &NetSnapshotBuffer::get_oldest_time);
	ClassDB::bind_method(D_METHOD("get_newest_time"), &NetSnapshotBuffer::get_newest_time);
	ClassDB::bind_method(D_METHOD("trim_before", "time"), &NetSnapshotBuffer::trim_before);
	ClassDB::bind_method(D_METHOD("clear"), &NetSnapshotBuffer::clear);

	ClassDB::bind_static_method("NetSnapshotBuffer", D_METHOD("interpolate_values", "from", "to", "weight", "teleport_distance"), &NetSnapshotBuffer::interpolate_values, DEFVAL(0.0));

	ADD_PROPERTY(PropertyInfo(Variant::INT, "capacity", PROPERTY_HINT_RANGE, "2,1024,1"), "set_capacity", "get_capacity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_extrapolation", PROPERTY_HINT_RANGE, "0,2,0.001,suffix:s"), "set_max_extrapolation", "get_max_extrapolation");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "angle_indices"), "set_angle_indices", "get_angle_indices");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "teleport_distance", PROPERTY_HINT_RANGE, "0,100000,0.01,or_greater,suffix:m"), "set_teleport_distance", "get_teleport_distance");
}

static double _distance_between(const Variant &p_a, const Variant &p_b) {
	switch (p_a.get_type()) {
		case Variant::FLOAT:
			return Math::abs(double(p_a) - double(p_b));
		case Variant::VECTOR2:
			return Vector2(p_a).distance_to(Vector2(p_b));
		case Variant::VECTOR3:
			return Vector3(p_a).distance_to(Vector3(p_b));
		case Variant::TRANSFORM2D:
			return Transform2D(p_a).get_origin().distance_to(Transform2D(p_b).get_origin());
		case Variant::TRANSFORM3D:
			return Transform3D(p_a).origin.distance_to(Transform3D(p_b).origin);
		default:
			return 0.0;
	}
}

// Exact world positions (WorldPosition of the large world module) are objects with these two methods.
// They are used by name, so that this module does not depend on the large world module.
static bool _is_world_position(const Variant &p_value) {
	if (p_value.get_type() != Variant::OBJECT) {
		return false;
	}
	Object *obj = p_value;
	return obj && obj->has_method(SNAME("relative_to")) && obj->has_method(SNAME("moved_by"));
}

Variant NetSnapshotBuffer::interpolate_values(const Variant &p_from, const Variant &p_to, double p_weight, double p_teleport_distance) {
	if (_is_world_position(p_from) && _is_world_position(p_to)) {
		Object *a = p_from;
		bool valid_a = false;
		bool valid_b = false;
		const Variant space_a = a->get(SNAME("space_id"), &valid_a);
		const Variant space_b = Object::cast_to<Object>(p_to)->get(SNAME("space_id"), &valid_b);
		if (valid_a && valid_b && space_a != space_b) {
			// Another space (a different scale or world): nothing to slide between.
			return p_weight >= 1.0 ? p_to : p_from;
		}
		// relative_to() is "this as seen from the other": the way from a to b is b.relative_to(a).
		Object *b = p_to;
		const Variant arg = p_from;
		const Variant *args[1] = { &arg };
		Callable::CallError err;
		const Variant diff = b->callp(SNAME("relative_to"), args, 1, err);
		if (err.error != Callable::CallError::CALL_OK || diff.get_type() != Variant::VECTOR3) {
			// Different spaces or no common reference: jump.
			return p_weight >= 1.0 ? p_to : p_from;
		}
		const Vector3 d = diff;
		if (p_teleport_distance > 0.0 && d.length() > p_teleport_distance) {
			return p_weight >= 1.0 ? p_to : p_from;
		}
		const Variant step = d * (real_t)CLAMP(p_weight, 0.0, 1.0);
		const Variant *step_args[1] = { &step };
		const Variant moved = a->callp(SNAME("moved_by"), step_args, 1, err);
		return err.error == Callable::CallError::CALL_OK ? moved : p_from;
	}
	if (p_from.get_type() != p_to.get_type()) {
		return p_weight >= 1.0 ? p_to : p_from;
	}
	if (p_teleport_distance > 0.0 && _distance_between(p_from, p_to) > p_teleport_distance) {
		// A jump (respawn, teleport): do not slide across the map.
		return p_weight >= 1.0 ? p_to : p_from;
	}
	const real_t w = (real_t)CLAMP(p_weight, 0.0, 1.0);
	switch (p_from.get_type()) {
		case Variant::FLOAT:
			return Math::lerp(double(p_from), double(p_to), CLAMP(p_weight, 0.0, 1.0));
		case Variant::VECTOR2:
			return Vector2(p_from).lerp(Vector2(p_to), w);
		case Variant::VECTOR3:
			return Vector3(p_from).lerp(Vector3(p_to), w);
		case Variant::VECTOR4:
			return Vector4(p_from).lerp(Vector4(p_to), w);
		case Variant::COLOR:
			return Color(p_from).lerp(Color(p_to), w);
		case Variant::QUATERNION: {
			const Quaternion a = p_from;
			const Quaternion b = p_to;
			if (!a.is_normalized() || !b.is_normalized()) {
				return w >= 1.0 ? p_to : p_from;
			}
			return a.slerp(b, w);
		}
		case Variant::BASIS: {
			const Basis a = p_from;
			const Basis b = p_to;
			return Basis(a.get_rotation_quaternion().slerp(b.get_rotation_quaternion(), w)).scaled_local(a.get_scale().lerp(b.get_scale(), w));
		}
		case Variant::TRANSFORM2D: {
			const Transform2D a = p_from;
			const Transform2D b = p_to;
			return a.interpolate_with(b, w);
		}
		case Variant::TRANSFORM3D: {
			const Transform3D a = p_from;
			const Transform3D b = p_to;
			return a.interpolate_with(b, w);
		}
		default:
			// Booleans, integers, strings, ... change when the newer state is reached.
			return p_weight >= 1.0 ? p_to : p_from;
	}
}

Variant NetSnapshotBuffer::extrapolate_values(const Variant &p_prev, const Variant &p_last, double p_prev_time, double p_last_time, double p_time) {
	const double span = p_last_time - p_prev_time;
	if (span <= 0.0 || p_prev.get_type() != p_last.get_type()) {
		return p_last;
	}
	// Continue with the last known velocity; only for values where that makes sense.
	const real_t k = (real_t)((p_time - p_last_time) / span);
	switch (p_last.get_type()) {
		case Variant::FLOAT:
			return double(p_last) + (double(p_last) - double(p_prev)) * double(k);
		case Variant::VECTOR2:
			return Vector2(p_last) + (Vector2(p_last) - Vector2(p_prev)) * k;
		case Variant::VECTOR3:
			return Vector3(p_last) + (Vector3(p_last) - Vector3(p_prev)) * k;
		case Variant::TRANSFORM3D: {
			Transform3D t = p_last;
			t.origin += (t.origin - Transform3D(p_prev).origin) * k;
			return t;
		}
		case Variant::TRANSFORM2D: {
			Transform2D t = p_last;
			t.set_origin(t.get_origin() + (t.get_origin() - Transform2D(p_prev).get_origin()) * k);
			return t;
		}
		default:
			return p_last;
	}
}

void NetSnapshotBuffer::set_capacity(int p_capacity) {
	capacity = CLAMP(p_capacity, 2, 1024);
	while ((int)snapshots.size() > capacity) {
		snapshots.remove_at(0);
	}
}

void NetSnapshotBuffer::set_max_extrapolation(double p_seconds) {
	max_extrapolation = MAX(0.0, p_seconds);
}

void NetSnapshotBuffer::set_teleport_distance(double p_distance) {
	teleport_distance = MAX(0.0, p_distance);
}

void NetSnapshotBuffer::push(double p_time, const Array &p_values) {
	ERR_FAIL_COND_MSG(!Math::is_finite(p_time), "Snapshot time must be a finite number.");
	// Most snapshots arrive in order, so search from the back.
	int index = snapshots.size();
	while (index > 0 && snapshots[index - 1].time > p_time) {
		index--;
	}
	if (index > 0 && snapshots[index - 1].time == p_time) {
		snapshots[index - 1].values = p_values.duplicate();
		return;
	}
	Snapshot s;
	s.time = p_time;
	s.values = p_values.duplicate();
	snapshots.insert(index, s);
	while ((int)snapshots.size() > capacity) {
		snapshots.remove_at(0);
	}
}

bool NetSnapshotBuffer::has_samples_around(double p_time) const {
	return snapshots.size() >= 2 && snapshots[0].time <= p_time && snapshots[snapshots.size() - 1].time >= p_time;
}

Array NetSnapshotBuffer::sample(double p_time) const {
	if (snapshots.is_empty()) {
		return Array();
	}
	const int count = snapshots.size();
	if (p_time <= snapshots[0].time) {
		return snapshots[0].values.duplicate();
	}
	const Snapshot &last = snapshots[count - 1];
	if (p_time >= last.time) {
		Array out = last.values.duplicate();
		const double ahead = p_time - last.time;
		if (count >= 2 && ahead > 0.0 && max_extrapolation > 0.0) {
			const Snapshot &prev = snapshots[count - 2];
			const double t = MIN(p_time, last.time + max_extrapolation);
			for (int i = 0; i < out.size() && i < prev.values.size(); i++) {
				// Do not extrapolate across a teleport.
				if (teleport_distance > 0.0 && _distance_between(prev.values[i], last.values[i]) > teleport_distance) {
					continue;
				}
				if (angle_indices.has(i)) {
					continue; // An angle that keeps turning is rarely wanted.
				}
				out[i] = extrapolate_values(prev.values[i], last.values[i], prev.time, last.time, t);
			}
		}
		return out;
	}
	// Find the pair around the time (binary search).
	int lo = 0;
	int hi = count - 1;
	while (hi - lo > 1) {
		const int mid = (lo + hi) / 2;
		if (snapshots[mid].time <= p_time) {
			lo = mid;
		} else {
			hi = mid;
		}
	}
	const Snapshot &a = snapshots[lo];
	const Snapshot &b = snapshots[hi];
	const double span = b.time - a.time;
	const double weight = span > 0.0 ? (p_time - a.time) / span : 1.0;
	Array out;
	const int n = MIN(a.values.size(), b.values.size());
	out.resize(n);
	for (int i = 0; i < n; i++) {
		if (a.values[i].get_type() == Variant::FLOAT && b.values[i].get_type() == Variant::FLOAT && angle_indices.has(i)) {
			// Angles take the short way around the circle.
			out[i] = Math::lerp_angle(double(a.values[i]), double(b.values[i]), CLAMP(weight, 0.0, 1.0));
			continue;
		}
		out[i] = interpolate_values(a.values[i], b.values[i], weight, teleport_distance);
	}
	return out;
}

double NetSnapshotBuffer::get_oldest_time() const {
	return snapshots.is_empty() ? 0.0 : snapshots[0].time;
}

double NetSnapshotBuffer::get_newest_time() const {
	return snapshots.is_empty() ? 0.0 : snapshots[snapshots.size() - 1].time;
}

void NetSnapshotBuffer::trim_before(double p_time) {
	// Keep one snapshot at or before the time, so that the time can still be sampled.
	while (snapshots.size() > 2 && snapshots[1].time <= p_time) {
		snapshots.remove_at(0);
	}
}

void NetSnapshotBuffer::clear() {
	snapshots.clear();
}
