/**************************************************************************/
/*  navigation_mover_math.h                                               */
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

#include "core/math/math_funcs.h"
#include "core/typedefs.h"

// Movement helpers shared by NavigationMover2D and NavigationMover3D.
namespace NavigationMoverMath {

// Largest speed that still lets the agent stop within the distance with the given deceleration.
inline real_t braking_speed(real_t p_max_speed, real_t p_acceleration, real_t p_distance_left) {
	if (p_acceleration <= 0.0) {
		return p_max_speed;
	}
	return MIN(p_max_speed, (real_t)Math::sqrt(2.0 * p_acceleration * MAX(p_distance_left, (real_t)0.0)));
}

// The smallest distance that is used as the stopping distance, so that arriving always completes.
inline real_t effective_stopping_distance(real_t p_stopping_distance, real_t p_minimum = 0.05) {
	return MAX(p_stopping_distance, p_minimum);
}

} // namespace NavigationMoverMath
