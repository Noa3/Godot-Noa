/**************************************************************************/
/*  projectile_tracer_3d.cpp                                              */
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

#include "projectile_tracer_3d.h"

#include "floating_origin.h"

#include "core/config/project_settings.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "servers/physics_3d/direct_states/physics_direct_space_state_3d.h"

ProjectileTracer3D::ProjectileTracer3D() {
	const double g = GLOBAL_GET("physics/3d/default_gravity");
	const Vector3 gv = GLOBAL_GET("physics/3d/default_gravity_vector");
	gravity = gv * (real_t)g;
}

FloatingOrigin *ProjectileTracer3D::_get_origin() const {
	return origin_id.is_valid() ? Object::cast_to<FloatingOrigin>(ObjectDB::get_instance(origin_id)) : nullptr;
}

void ProjectileTracer3D::_origin_cell(double r_cell_origin[3]) const {
	// Absolute coordinates of the local zero point.
	const FloatingOrigin *o = _get_origin();
	const double cs = WorldPosition::get_cell_size();
	for (int i = 0; i < 3; i++) {
		r_cell_origin[i] = o ? (double)o->get_origin_cell()[i] * cs : 0.0;
	}
}

Vector3 ProjectileTracer3D::_to_local(const double p_abs[3]) const {
	double z[3];
	_origin_cell(z);
	return Vector3((real_t)(p_abs[0] - z[0]), (real_t)(p_abs[1] - z[1]), (real_t)(p_abs[2] - z[2]));
}

void ProjectileTracer3D::_from_local(const Vector3 &p_local, double r_abs[3]) const {
	double z[3];
	_origin_cell(z);
	for (int i = 0; i < 3; i++) {
		r_abs[i] = z[i] + (double)p_local[i];
	}
}

void ProjectileTracer3D::set_origin(Object *p_origin) {
	FloatingOrigin *o = Object::cast_to<FloatingOrigin>(p_origin);
	// Set it before start(): the state is kept in absolute coordinates, so a later change does not move the shot.
	origin_id = o ? o->get_instance_id() : ObjectID();
}

Object *ProjectileTracer3D::get_origin() const {
	return _get_origin();
}

void ProjectileTracer3D::start(const Vector3 &p_position, const Vector3 &p_velocity) {
	_from_local(p_position, pos);
	for (int i = 0; i < 3; i++) {
		vel[i] = (double)p_velocity[i];
	}
	time = 0.0;
	distance = 0.0;
	segments = 0;
	started = true;
	path.clear();
	if (record_path) {
		path.push_back(p_position);
	}
}

void ProjectileTracer3D::start_at(const Ref<WorldPosition> &p_position, const Vector3 &p_velocity) {
	ERR_FAIL_COND(p_position.is_null());
	p_position->get_doubles(pos);
	for (int i = 0; i < 3; i++) {
		vel[i] = (double)p_velocity[i];
	}
	time = 0.0;
	distance = 0.0;
	segments = 0;
	started = true;
	path.clear();
	if (record_path) {
		path.push_back(get_position());
	}
}

Vector3 ProjectileTracer3D::get_position() const {
	return _to_local(pos);
}

Ref<WorldPosition> ProjectileTracer3D::get_world_position() const {
	return WorldPosition::from_doubles(pos[0], pos[1], pos[2], _get_origin() ? _get_origin()->get_space_id() : 0);
}

Dictionary ProjectileTracer3D::_make_result(bool p_hit) const {
	Dictionary d;
	d["hit"] = p_hit;
	d["position"] = get_position();
	d["world_position"] = get_world_position();
	d["velocity"] = get_velocity();
	d["time"] = time;
	d["distance"] = distance;
	d["segments"] = segments;
	if (record_path) {
		d["path"] = path;
	}
	return d;
}

Dictionary ProjectileTracer3D::advance(Object *p_space, double p_delta) {
	ERR_FAIL_COND_V_MSG(!started, Dictionary(), "Call start() or start_at() before advance().");
	PhysicsDirectSpaceState3D *space = Object::cast_to<PhysicsDirectSpaceState3D>(p_space);
	ERR_FAIL_NULL_V_MSG(space, Dictionary(), "advance() needs a PhysicsDirectSpaceState3D, for example get_world_3d().direct_space_state.");

	PhysicsServer3DTypes::RayParameters rp;
	rp.collision_mask = collision_mask;
	rp.collide_with_bodies = collide_with_bodies;
	rp.collide_with_areas = collide_with_areas;
	rp.hit_from_inside = hit_from_inside;
	for (int i = 0; i < exclude.size(); i++) {
		rp.exclude.insert(exclude[i]);
	}

	double remaining = p_delta;
	// Safety net against endless loops on absurd values.
	int guard = 100000;
	while (remaining > 1e-9 && guard-- > 0) {
		const double speed = Math::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
		double dt = max_step_time;
		if (speed > 1e-6) {
			dt = MIN(dt, max_segment_length / speed);
		}
		dt = MIN(dt, remaining);
		dt = MAX(dt, 1e-6);

		// Fourth order Runge-Kutta over this piece (gravity and drag depend on the speed).
		auto accel = [&](const double v[3], double r_a[3]) {
			const double sp = Math::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
			for (int i = 0; i < 3; i++) {
				r_a[i] = (double)gravity[i] - drag_linear * v[i] - drag_quadratic * sp * v[i];
			}
		};
		double k1v[3], k2v[3], k3v[3], k4v[3], tmp[3];
		accel(vel, k1v);
		for (int i = 0; i < 3; i++) {
			tmp[i] = vel[i] + 0.5 * dt * k1v[i];
		}
		const double k2p[3] = { tmp[0], tmp[1], tmp[2] };
		accel(tmp, k2v);
		for (int i = 0; i < 3; i++) {
			tmp[i] = vel[i] + 0.5 * dt * k2v[i];
		}
		const double k3p[3] = { tmp[0], tmp[1], tmp[2] };
		accel(tmp, k3v);
		for (int i = 0; i < 3; i++) {
			tmp[i] = vel[i] + dt * k3v[i];
		}
		const double k4p[3] = { tmp[0], tmp[1], tmp[2] };
		accel(tmp, k4v);
		double next[3], next_vel[3];
		for (int i = 0; i < 3; i++) {
			next[i] = pos[i] + dt / 6.0 * (vel[i] + 2.0 * k2p[i] + 2.0 * k3p[i] + k4p[i]);
			next_vel[i] = vel[i] + dt / 6.0 * (k1v[i] + 2.0 * k2v[i] + 2.0 * k3v[i] + k4v[i]);
		}
		const Vector3 from = _to_local(pos);
		const Vector3 to = _to_local(next);
		rp.from = from;
		rp.to = to;
		PhysicsServer3DTypes::RayResult rr;
		segments++;
		if (from != to && space->intersect_ray(rp, rr)) {
			const double seg_len = (double)from.distance_to(to);
			const double hit_len = (double)from.distance_to(rr.position);
			const double frac = seg_len > 0.0 ? hit_len / seg_len : 0.0;
			// The hit point is the exact end point of the shot.
			_from_local(rr.position, pos);
			for (int i = 0; i < 3; i++) {
				vel[i] += (next_vel[i] - vel[i]) * frac;
			}
			time += dt * frac;
			distance += hit_len;
			if (record_path) {
				path.push_back(rr.position);
			}
			Dictionary d = _make_result(true);
			d["normal"] = rr.normal;
			d["collider_id"] = rr.collider_id;
			d["collider"] = rr.get_collider();
			d["shape"] = rr.shape;
			d["rid"] = rr.rid;
			d["face_index"] = rr.face_index;
			return d;
		}
		for (int i = 0; i < 3; i++) {
			pos[i] = next[i];
			vel[i] = next_vel[i];
		}
		time += dt;
		distance += (double)from.distance_to(to);
		remaining -= dt;
		if (record_path) {
			path.push_back(to);
		}
	}
	return _make_result(false);
}

Dictionary ProjectileTracer3D::trace(Object *p_space, const Vector3 &p_position, const Vector3 &p_velocity, double p_max_time) {
	start(p_position, p_velocity);
	const double limit = p_max_time >= 0.0 ? p_max_time : max_time;
	Dictionary last = _make_result(false);
	while (limit - time > 1e-7) {
		last = advance(p_space, MIN(max_step_time * 10.0, limit - time));
		if (last.is_empty() || bool(last["hit"])) {
			break;
		}
	}
	return last;
}

void ProjectileTracer3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_gravity", "gravity"), &ProjectileTracer3D::set_gravity);
	ClassDB::bind_method(D_METHOD("get_gravity"), &ProjectileTracer3D::get_gravity);
	ClassDB::bind_method(D_METHOD("set_drag_linear", "drag"), &ProjectileTracer3D::set_drag_linear);
	ClassDB::bind_method(D_METHOD("get_drag_linear"), &ProjectileTracer3D::get_drag_linear);
	ClassDB::bind_method(D_METHOD("set_drag_quadratic", "drag"), &ProjectileTracer3D::set_drag_quadratic);
	ClassDB::bind_method(D_METHOD("get_drag_quadratic"), &ProjectileTracer3D::get_drag_quadratic);
	ClassDB::bind_method(D_METHOD("set_max_segment_length", "length"), &ProjectileTracer3D::set_max_segment_length);
	ClassDB::bind_method(D_METHOD("get_max_segment_length"), &ProjectileTracer3D::get_max_segment_length);
	ClassDB::bind_method(D_METHOD("set_max_step_time", "time"), &ProjectileTracer3D::set_max_step_time);
	ClassDB::bind_method(D_METHOD("get_max_step_time"), &ProjectileTracer3D::get_max_step_time);
	ClassDB::bind_method(D_METHOD("set_max_time", "time"), &ProjectileTracer3D::set_max_time);
	ClassDB::bind_method(D_METHOD("get_max_time"), &ProjectileTracer3D::get_max_time);
	ClassDB::bind_method(D_METHOD("set_collision_mask", "mask"), &ProjectileTracer3D::set_collision_mask);
	ClassDB::bind_method(D_METHOD("get_collision_mask"), &ProjectileTracer3D::get_collision_mask);
	ClassDB::bind_method(D_METHOD("set_collide_with_bodies", "enable"), &ProjectileTracer3D::set_collide_with_bodies);
	ClassDB::bind_method(D_METHOD("is_collide_with_bodies_enabled"), &ProjectileTracer3D::is_collide_with_bodies_enabled);
	ClassDB::bind_method(D_METHOD("set_collide_with_areas", "enable"), &ProjectileTracer3D::set_collide_with_areas);
	ClassDB::bind_method(D_METHOD("is_collide_with_areas_enabled"), &ProjectileTracer3D::is_collide_with_areas_enabled);
	ClassDB::bind_method(D_METHOD("set_hit_from_inside", "enable"), &ProjectileTracer3D::set_hit_from_inside);
	ClassDB::bind_method(D_METHOD("is_hit_from_inside_enabled"), &ProjectileTracer3D::is_hit_from_inside_enabled);
	ClassDB::bind_method(D_METHOD("set_record_path", "enable"), &ProjectileTracer3D::set_record_path);
	ClassDB::bind_method(D_METHOD("is_record_path_enabled"), &ProjectileTracer3D::is_record_path_enabled);
	ClassDB::bind_method(D_METHOD("set_exclude", "exclude"), &ProjectileTracer3D::set_exclude);
	ClassDB::bind_method(D_METHOD("get_exclude"), &ProjectileTracer3D::get_exclude);
	ClassDB::bind_method(D_METHOD("set_origin", "origin"), &ProjectileTracer3D::set_origin);
	ClassDB::bind_method(D_METHOD("get_origin"), &ProjectileTracer3D::get_origin);

	ClassDB::bind_method(D_METHOD("start", "position", "velocity"), &ProjectileTracer3D::start);
	ClassDB::bind_method(D_METHOD("start_at", "position", "velocity"), &ProjectileTracer3D::start_at);
	ClassDB::bind_method(D_METHOD("advance", "space", "delta"), &ProjectileTracer3D::advance);
	ClassDB::bind_method(D_METHOD("trace", "space", "position", "velocity", "max_time"), &ProjectileTracer3D::trace, DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("get_position"), &ProjectileTracer3D::get_position);
	ClassDB::bind_method(D_METHOD("get_world_position"), &ProjectileTracer3D::get_world_position);
	ClassDB::bind_method(D_METHOD("get_velocity"), &ProjectileTracer3D::get_velocity);
	ClassDB::bind_method(D_METHOD("get_time"), &ProjectileTracer3D::get_time);
	ClassDB::bind_method(D_METHOD("get_distance"), &ProjectileTracer3D::get_distance);
	ClassDB::bind_method(D_METHOD("get_path"), &ProjectileTracer3D::get_path);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "gravity", PROPERTY_HINT_RANGE, "-100,100,0.001,or_less,or_greater,suffix:m/s\u00B2"), "set_gravity", "get_gravity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "drag_linear", PROPERTY_HINT_RANGE, "0,10,0.0001,or_greater"), "set_drag_linear", "get_drag_linear");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "drag_quadratic", PROPERTY_HINT_RANGE, "0,1,0.00001,or_greater"), "set_drag_quadratic", "get_drag_quadratic");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_segment_length", PROPERTY_HINT_RANGE, "0.01,100000,0.01,or_greater,suffix:m"), "set_max_segment_length", "get_max_segment_length");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_step_time", PROPERTY_HINT_RANGE, "0.0001,10,0.0001,or_greater,suffix:s"), "set_max_step_time", "get_max_step_time");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_time", PROPERTY_HINT_RANGE, "0,3600,0.1,or_greater,suffix:s"), "set_max_time", "get_max_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collide_with_bodies"), "set_collide_with_bodies", "is_collide_with_bodies_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collide_with_areas"), "set_collide_with_areas", "is_collide_with_areas_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hit_from_inside"), "set_hit_from_inside", "is_hit_from_inside_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "record_path"), "set_record_path", "is_record_path_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "exclude", PROPERTY_HINT_ARRAY_TYPE, "RID"), "set_exclude", "get_exclude");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "origin", PROPERTY_HINT_RESOURCE_TYPE, "FloatingOrigin", PROPERTY_USAGE_NONE), "set_origin", "get_origin");
}
