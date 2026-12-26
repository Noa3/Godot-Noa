/**************************************************************************/
/*  navigation_mover_3d.h                                                 */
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

#include "scene/3d/navigation/navigation_agent_3d.h"

// A NavigationAgent3D that also moves its parent node (the "NavMesh Agent" workflow known from other
// engines): set a destination, and the parent walks there with speed, acceleration, braking and turning.
// Everything the NavigationAgent3D can do (avoidance, layers, path settings, debug) still works.
class NavigationMover3D : public NavigationAgent3D {
	GDCLASS(NavigationMover3D, NavigationAgent3D);

	real_t speed = 3.5;
	real_t angular_speed = 120.0; // Degrees per second.
	real_t acceleration = 8.0;
	real_t stopping_distance = 0.0;
	bool auto_braking = true;
	bool update_position = true;
	bool update_rotation = true;
	bool use_gravity = true;
	bool stopped = false;
	String agent_type;

	Vector3 current_velocity;
	real_t pending_delta = 0.0;

	Node3D *_get_body() const;
	bool _is_physics_body(Node3D *p_body) const;
	void _physics_step(double p_delta);
	void _apply_velocity(const Vector3 &p_velocity, real_t p_delta);
	void _on_velocity_computed(const Vector3 &p_safe_velocity);
	void _apply_agent_type();

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &p_property) const;

public:
	// Largest speed that still lets the agent stop within the distance with the given deceleration.
	static real_t braking_speed(real_t p_max_speed, real_t p_acceleration, real_t p_distance_left);
	// Length of the path from a position along the given waypoints (starting at the index).
	static real_t path_length_from(const Vector3 &p_from, const Vector<Vector3> &p_path, int p_index, real_t p_height_offset);
	// The smallest distance that is used as the stopping distance, so that arriving always completes.
	static real_t effective_stopping_distance(real_t p_stopping_distance);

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
	void set_use_gravity(bool p_enabled);
	bool get_use_gravity() const;
	void set_stopped(bool p_stopped);
	bool is_stopped() const;
	// Area costs: the cost of walking on an area (navigation layer 1 to 32) for this agent only.
	void set_area_cost(int p_area, real_t p_cost);
	real_t get_area_cost(int p_area) const;
	void reset_area_cost(int p_area);

	void set_agent_type(const String &p_type);
	String get_agent_type() const;

	bool set_destination(const Vector3 &p_position);
	Vector3 get_destination() const;
	void reset_path();
	void warp(const Vector3 &p_position);
	bool has_path();
	real_t get_remaining_distance();
	Vector3 get_current_velocity() const;

	PackedStringArray get_configuration_warnings() const override;

	NavigationMover3D();
};
