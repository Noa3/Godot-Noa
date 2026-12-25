/**************************************************************************/
/*  mathf.cpp                                                             */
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

#include "mathf.h"

#include "core/math/math_funcs.h"
#include "core/object/class_db.h"

real_t Mathf::repeat(real_t p_t, real_t p_length) {
	return Math::fposmod(p_t, p_length);
}

real_t Mathf::delta_angle(real_t p_current, real_t p_target) {
	real_t d = repeat(p_target - p_current, 360);
	if (d > 180) {
		d -= 360;
	}
	return d;
}

real_t Mathf::move_towards_angle(real_t p_current, real_t p_target, real_t p_max_delta) {
	real_t d = delta_angle(p_current, p_target);
	if (-p_max_delta < d && d < p_max_delta) {
		return p_target;
	}
	return Math::move_toward(p_current, p_current + d, p_max_delta);
}

real_t Mathf::lerp_angle_degrees(real_t p_a, real_t p_b, real_t p_t) {
	return p_a + delta_angle(p_a, p_b) * CLAMP(p_t, (real_t)0, (real_t)1);
}

// Shared smoothing factor of the critically damped spring.
static _FORCE_INLINE_ real_t _damp_exp(real_t p_omega_dt) {
	return 1 / (1 + p_omega_dt + 0.48 * p_omega_dt * p_omega_dt + 0.235 * p_omega_dt * p_omega_dt * p_omega_dt);
}

real_t Mathf::smooth_damp(real_t p_current, real_t p_target, real_t p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed, real_t &r_new_velocity) {
	p_smooth_time = MAX((real_t)0.0001, p_smooth_time);
	real_t omega = 2 / p_smooth_time;
	real_t e = _damp_exp(omega * p_delta);

	real_t max_change = p_max_speed * p_smooth_time;
	real_t change = CLAMP(p_current - p_target, -max_change, max_change);
	real_t target = p_current - change;

	real_t temp = (p_velocity + omega * change) * p_delta;
	r_new_velocity = (p_velocity - omega * temp) * e;
	real_t output = target + (change + temp) * e;

	// Do not overshoot the original target.
	if ((p_target - p_current > 0) == (output > p_target)) {
		output = p_target;
		r_new_velocity = (output - p_target) / p_delta;
	}
	return output;
}

Vector2 Mathf::smooth_damp_vector2(const Vector2 &p_current, const Vector2 &p_target, const Vector2 &p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed, Vector2 &r_new_velocity) {
	p_smooth_time = MAX((real_t)0.0001, p_smooth_time);
	real_t omega = 2 / p_smooth_time;
	real_t e = _damp_exp(omega * p_delta);

	Vector2 change = p_current - p_target;
	real_t max_change = p_max_speed * p_smooth_time;
	change = change.limit_length(max_change);
	Vector2 target = p_current - change;

	Vector2 temp = (p_velocity + change * omega) * p_delta;
	r_new_velocity = (p_velocity - temp * omega) * e;
	Vector2 output = target + (change + temp) * e;

	if ((p_target - p_current).dot(output - p_target) > 0) {
		output = p_target;
		r_new_velocity = (output - p_target) / p_delta;
	}
	return output;
}

Vector3 Mathf::smooth_damp_vector3(const Vector3 &p_current, const Vector3 &p_target, const Vector3 &p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed, Vector3 &r_new_velocity) {
	p_smooth_time = MAX((real_t)0.0001, p_smooth_time);
	real_t omega = 2 / p_smooth_time;
	real_t e = _damp_exp(omega * p_delta);

	Vector3 change = p_current - p_target;
	real_t max_change = p_max_speed * p_smooth_time;
	change = change.limit_length(max_change);
	Vector3 target = p_current - change;

	Vector3 temp = (p_velocity + change * omega) * p_delta;
	r_new_velocity = (p_velocity - temp * omega) * e;
	Vector3 output = target + (change + temp) * e;

	if ((p_target - p_current).dot(output - p_target) > 0) {
		output = p_target;
		r_new_velocity = (output - p_target) / p_delta;
	}
	return output;
}

Dictionary Mathf::_smooth_damp(real_t p_current, real_t p_target, real_t p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed) {
	real_t v;
	real_t value = smooth_damp(p_current, p_target, p_velocity, p_smooth_time, p_delta, p_max_speed, v);
	Dictionary d;
	d["value"] = value;
	d["velocity"] = v;
	return d;
}

Dictionary Mathf::_smooth_damp_vector2(const Vector2 &p_current, const Vector2 &p_target, const Vector2 &p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed) {
	Vector2 v;
	Vector2 value = smooth_damp_vector2(p_current, p_target, p_velocity, p_smooth_time, p_delta, p_max_speed, v);
	Dictionary d;
	d["value"] = value;
	d["velocity"] = v;
	return d;
}

Dictionary Mathf::_smooth_damp_vector3(const Vector3 &p_current, const Vector3 &p_target, const Vector3 &p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed) {
	Vector3 v;
	Vector3 value = smooth_damp_vector3(p_current, p_target, p_velocity, p_smooth_time, p_delta, p_max_speed, v);
	Dictionary d;
	d["value"] = value;
	d["velocity"] = v;
	return d;
}

void Mathf::_bind_methods() {
	ClassDB::bind_static_method("Mathf", D_METHOD("repeat", "t", "length"), &Mathf::repeat);
	ClassDB::bind_static_method("Mathf", D_METHOD("delta_angle", "current", "target"), &Mathf::delta_angle);
	ClassDB::bind_static_method("Mathf", D_METHOD("move_towards_angle", "current", "target", "max_delta"), &Mathf::move_towards_angle);
	ClassDB::bind_static_method("Mathf", D_METHOD("lerp_angle_degrees", "a", "b", "t"), &Mathf::lerp_angle_degrees);
	ClassDB::bind_static_method("Mathf", D_METHOD("smooth_damp", "current", "target", "velocity", "smooth_time", "delta", "max_speed"), &Mathf::_smooth_damp, DEFVAL(Math::INF));
	ClassDB::bind_static_method("Mathf", D_METHOD("smooth_damp_vector2", "current", "target", "velocity", "smooth_time", "delta", "max_speed"), &Mathf::_smooth_damp_vector2, DEFVAL(Math::INF));
	ClassDB::bind_static_method("Mathf", D_METHOD("smooth_damp_vector3", "current", "target", "velocity", "smooth_time", "delta", "max_speed"), &Mathf::_smooth_damp_vector3, DEFVAL(Math::INF));
}
