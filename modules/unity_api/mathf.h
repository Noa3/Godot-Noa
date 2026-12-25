/**************************************************************************/
/*  mathf.h                                                               */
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

#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/object/object.h"
#include "core/variant/dictionary.h"

// Math helpers familiar to people coming from other engines' `Mathf` classes,
// for operations Godot's built-in `@GlobalScope` math does not offer.
// All methods are static; the class cannot be instantiated.
class Mathf : public Object {
	GDCLASS(Mathf, Object);

protected:
	static void _bind_methods();

public:
	static real_t repeat(real_t p_t, real_t p_length);
	static real_t delta_angle(real_t p_current, real_t p_target);
	static real_t move_towards_angle(real_t p_current, real_t p_target, real_t p_max_delta);
	static real_t lerp_angle_degrees(real_t p_a, real_t p_b, real_t p_t);

	// Critically damped spring, see "Game Programming Gems 4", chapter 1.10.
	static real_t smooth_damp(real_t p_current, real_t p_target, real_t p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed, real_t &r_new_velocity);
	static Vector2 smooth_damp_vector2(const Vector2 &p_current, const Vector2 &p_target, const Vector2 &p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed, Vector2 &r_new_velocity);
	static Vector3 smooth_damp_vector3(const Vector3 &p_current, const Vector3 &p_target, const Vector3 &p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed, Vector3 &r_new_velocity);

private:
	// Script-facing wrappers that return {"value": ..., "velocity": ...}.
	static Dictionary _smooth_damp(real_t p_current, real_t p_target, real_t p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed);
	static Dictionary _smooth_damp_vector2(const Vector2 &p_current, const Vector2 &p_target, const Vector2 &p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed);
	static Dictionary _smooth_damp_vector3(const Vector3 &p_current, const Vector3 &p_target, const Vector3 &p_velocity, real_t p_smooth_time, real_t p_delta, real_t p_max_speed);
};
