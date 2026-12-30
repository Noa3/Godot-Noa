/**************************************************************************/
/*  navigation_mover_2d.h                                                 */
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

#include "scene/2d/navigation/navigation_agent_2d.h"

// The 2D counterpart of NavigationMover3D: a NavigationAgent2D that also moves its parent.
class NavigationMover2D : public NavigationAgent2D {
	GDCLASS(NavigationMover2D, NavigationAgent2D);

	real_t speed = 200.0;
	real_t angular_speed = 360.0; // Degrees per second.
	real_t acceleration = 800.0;
	real_t stopping_distance = 0.0;
	bool auto_braking = true;
	bool update_position = true;
	bool update_rotation = false;
	bool stopped = false;

	Vector2 current_velocity;
	real_t pending_delta = 0.0;

	real_t _effective_stop() const;
	Node2D *_get_body() const;
	void _physics_step(double p_delta);
	void _apply_velocity(const Vector2 &p_velocity, real_t p_delta);
	void _on_velocity_computed(const Vector2 &p_safe_velocity);

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &p_property) const;

public:
	// Length of the path from a position along the given waypoints (starting at the index).
	static real_t path_length_from(const Vector2 &p_from, const Vector<Vector2> &p_path, int p_index);

	void set_speed(real_t p_speed);
	real_t get_speed() const;
	void set_angular_speed(real_t p_degrees_per_second);
	real_t get_angular_speed() const;
	void set_acceleration(real_t p_acceleration);
	real_t get_acceleration() const;
	void set_stopping_distance(real_t p_distance);
	real_t get_stopping_distance() const;
	void set_auto_braking(bool p_enabled);
	bool get_auto_braking() const;
	void set_update_position(bool p_enabled);
	bool get_update_position() const;
	void set_update_rotation(bool p_enabled);
	bool get_update_rotation() const;
	void set_stopped(bool p_stopped);
	bool is_stopped() const;

	bool set_destination(const Vector2 &p_position);
	Vector2 get_destination() const;
	void reset_path();
	void warp(const Vector2 &p_position);
	bool has_path();
	real_t get_remaining_distance();
	Vector2 get_current_velocity() const;

	PackedStringArray get_configuration_warnings() const override;

	NavigationMover2D();
};
