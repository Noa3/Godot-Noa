/**************************************************************************/
/*  navigation_mover_2d.cpp                                               */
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

#ifndef NAVIGATION_2D_DISABLED

#include "navigation_mover_2d.h"

#include "navigation_mover_math.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/2d/node_2d.h"
#include "servers/navigation_2d/navigation_server_2d.h"

#ifndef PHYSICS_2D_DISABLED
#include "scene/2d/physics/character_body_2d.h"
#include "scene/2d/physics/rigid_body_2d.h"
#endif // PHYSICS_2D_DISABLED

real_t NavigationMover2D::path_length_from(const Vector2 &p_from, const Vector<Vector2> &p_path, int p_index) {
	real_t length = 0.0;
	Vector2 previous = p_from;
	for (int i = MAX(p_index, 0); i < p_path.size(); i++) {
		length += previous.distance_to(p_path[i]);
		previous = p_path[i];
	}
	return length;
}

real_t NavigationMover2D::_effective_stop() const {
	// One pixel is the smallest stopping distance that arrives reliably.
	return NavigationMoverMath::effective_stopping_distance(stopping_distance, 1.0);
}

Node2D *NavigationMover2D::_get_body() const {
	return Object::cast_to<Node2D>(get_parent());
}

void NavigationMover2D::_physics_step(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	Node2D *body = _get_body();
	if (!body || !body->is_inside_tree()) {
		return;
	}

	const bool navigating = !is_navigation_finished();
	if (!navigating && current_velocity.is_zero_approx()) {
		return; // Idle: the parent belongs to the user's own code.
	}

	Vector2 desired;
	if (navigating && !stopped) {
		const Vector2 direction = get_next_path_position() - body->get_global_position();
		if (direction.length_squared() > CMP_EPSILON2) {
			real_t target_speed = speed;
			if (auto_braking) {
				// The navigation ends within the stopping distance of the target, or, when the target cannot be
				// reached (it is off the mesh), at the last waypoint.
				const bool reachable = get_final_position().distance_to(get_target_position()) <= get_target_desired_distance();
				const real_t stop = reachable ? _effective_stop() : MAX(get_path_desired_distance(), _effective_stop());
				target_speed = NavigationMoverMath::braking_speed(speed, acceleration, get_remaining_distance() - stop);
			}
			desired = direction.normalized() * target_speed;
		}
	}

	if (!navigating && !stopped) {
		// Arrived: stand still at once.
		current_velocity = Vector2();
	} else if (acceleration > 0.0) {
		current_velocity = current_velocity.move_toward(desired, acceleration * p_delta);
	} else {
		current_velocity = desired;
	}

	if (navigating && get_avoidance_enabled()) {
		// The avoidance result comes back through velocity_computed.
		pending_delta = p_delta;
		set_velocity(current_velocity);
	} else {
		_apply_velocity(current_velocity, p_delta);
	}
}

void NavigationMover2D::_on_velocity_computed(const Vector2 &p_safe_velocity) {
	if (!is_inside_tree() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	_apply_velocity(p_safe_velocity, pending_delta > 0.0 ? pending_delta : get_physics_process_delta_time());
}

void NavigationMover2D::_apply_velocity(const Vector2 &p_velocity, real_t p_delta) {
	Node2D *body = _get_body();
	if (!body || !body->is_inside_tree()) {
		return;
	}

	if (update_rotation && angular_speed > 0.0 && p_velocity.length_squared() > 0.0001) {
		// The parent faces along its +X axis, like a sprite that looks to the right.
		const real_t angle = Math::angle_difference(body->get_global_rotation(), p_velocity.angle());
		const real_t max_step = Math::deg_to_rad(angular_speed) * p_delta;
		body->set_global_rotation(body->get_global_rotation() + CLAMP(angle, -max_step, max_step));
	}

	if (!update_position) {
		return;
	}

#ifndef PHYSICS_2D_DISABLED
	CharacterBody2D *character = Object::cast_to<CharacterBody2D>(body);
	if (character) {
		character->set_velocity(p_velocity);
		character->move_and_slide();
		return;
	}
#endif // PHYSICS_2D_DISABLED

	body->set_global_position(body->get_global_position() + p_velocity * p_delta);
}

void NavigationMover2D::set_speed(real_t p_speed) {
	speed = MAX(p_speed, (real_t)0.0);
	// The avoidance would otherwise cut the speed down to its own limit.
	set_max_speed(MAX(speed, (real_t)0.01));
}

real_t NavigationMover2D::get_speed() const {
	return speed;
}

void NavigationMover2D::set_angular_speed(real_t p_degrees_per_second) {
	angular_speed = MAX(p_degrees_per_second, (real_t)0.0);
}

real_t NavigationMover2D::get_angular_speed() const {
	return angular_speed;
}

void NavigationMover2D::set_acceleration(real_t p_acceleration) {
	acceleration = MAX(p_acceleration, (real_t)0.0);
}

real_t NavigationMover2D::get_acceleration() const {
	return acceleration;
}

void NavigationMover2D::set_stopping_distance(real_t p_distance) {
	stopping_distance = MAX(p_distance, (real_t)0.0);
	set_target_desired_distance(_effective_stop());
}

real_t NavigationMover2D::get_stopping_distance() const {
	return stopping_distance;
}

void NavigationMover2D::set_auto_braking(bool p_enabled) {
	auto_braking = p_enabled;
}

bool NavigationMover2D::get_auto_braking() const {
	return auto_braking;
}

void NavigationMover2D::set_update_position(bool p_enabled) {
	update_position = p_enabled;
}

bool NavigationMover2D::get_update_position() const {
	return update_position;
}

void NavigationMover2D::set_update_rotation(bool p_enabled) {
	update_rotation = p_enabled;
}

bool NavigationMover2D::get_update_rotation() const {
	return update_rotation;
}

void NavigationMover2D::set_stopped(bool p_stopped) {
	stopped = p_stopped;
}

bool NavigationMover2D::is_stopped() const {
	return stopped;
}

bool NavigationMover2D::set_destination(const Vector2 &p_position) {
	if (!is_inside_tree() || !_get_body()) {
		return false;
	}
	Vector2 target = p_position;
	// Use the point of the navigation mesh that is closest to the position, the way the path search does anyway.
	NavigationServer2D *server = NavigationServer2D::get_singleton();
	const RID map = get_navigation_map();
	if (server && map.is_valid() && server->map_get_iteration_id(map) != 0 && !server->map_get_regions(map).is_empty()) {
		target = server->map_get_closest_point(map, p_position);
	}
	set_target_position(target);
	return true;
}

Vector2 NavigationMover2D::get_destination() const {
	return get_target_position();
}

void NavigationMover2D::reset_path() {
	Node2D *body = _get_body();
	if (!body || !body->is_inside_tree()) {
		return;
	}
	// Making the current position the target ends the navigation on the next update.
	set_target_position(body->get_global_position());
}

void NavigationMover2D::warp(const Vector2 &p_position) {
	Node2D *body = _get_body();
	if (!body || !body->is_inside_tree()) {
		return;
	}
	body->set_global_position(p_position);
	current_velocity = Vector2();
	if (!is_navigation_finished()) {
		// Plan the path again from the new position.
		set_target_position(get_target_position());
	}
}

bool NavigationMover2D::has_path() {
	return !is_navigation_finished() && !get_current_navigation_path().is_empty();
}

real_t NavigationMover2D::get_remaining_distance() {
	Node2D *body = _get_body();
	if (!body || !body->is_inside_tree() || is_navigation_finished()) {
		return 0.0;
	}
	const Vector2 position = body->get_global_position();
	const Vector<Vector2> &path = get_current_navigation_path();
	if (path.is_empty()) {
		return position.distance_to(get_target_position());
	}
	return path_length_from(position, path, get_current_navigation_path_index());
}

Vector2 NavigationMover2D::get_current_velocity() const {
	return current_velocity;
}

PackedStringArray NavigationMover2D::get_configuration_warnings() const {
	PackedStringArray warnings = NavigationAgent2D::get_configuration_warnings();

#ifndef PHYSICS_2D_DISABLED
	if (Object::cast_to<RigidBody2D>(get_parent())) {
		warnings.push_back(RTR("A RigidBody2D is moved by the physics engine. NavigationMover2D moves a CharacterBody2D or any other Node2D. For a RigidBody2D, read get_current_velocity() and apply it yourself."));
	}
#endif // PHYSICS_2D_DISABLED

	return warnings;
}

void NavigationMover2D::_validate_property(PropertyInfo &p_property) const {
	// The stopping distance and the speed replace these properties.
	if (p_property.name == "target_desired_distance" || p_property.name == "max_speed") {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

void NavigationMover2D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_INTERNAL_PHYSICS_PROCESS: {
			_physics_step(get_physics_process_delta_time());
		} break;
	}
}

void NavigationMover2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_speed", "speed"), &NavigationMover2D::set_speed);
	ClassDB::bind_method(D_METHOD("get_speed"), &NavigationMover2D::get_speed);
	ClassDB::bind_method(D_METHOD("set_angular_speed", "degrees_per_second"), &NavigationMover2D::set_angular_speed);
	ClassDB::bind_method(D_METHOD("get_angular_speed"), &NavigationMover2D::get_angular_speed);
	ClassDB::bind_method(D_METHOD("set_acceleration", "acceleration"), &NavigationMover2D::set_acceleration);
	ClassDB::bind_method(D_METHOD("get_acceleration"), &NavigationMover2D::get_acceleration);
	ClassDB::bind_method(D_METHOD("set_stopping_distance", "distance"), &NavigationMover2D::set_stopping_distance);
	ClassDB::bind_method(D_METHOD("get_stopping_distance"), &NavigationMover2D::get_stopping_distance);
	ClassDB::bind_method(D_METHOD("set_auto_braking", "enabled"), &NavigationMover2D::set_auto_braking);
	ClassDB::bind_method(D_METHOD("get_auto_braking"), &NavigationMover2D::get_auto_braking);
	ClassDB::bind_method(D_METHOD("set_update_position", "enabled"), &NavigationMover2D::set_update_position);
	ClassDB::bind_method(D_METHOD("get_update_position"), &NavigationMover2D::get_update_position);
	ClassDB::bind_method(D_METHOD("set_update_rotation", "enabled"), &NavigationMover2D::set_update_rotation);
	ClassDB::bind_method(D_METHOD("get_update_rotation"), &NavigationMover2D::get_update_rotation);
	ClassDB::bind_method(D_METHOD("set_stopped", "stopped"), &NavigationMover2D::set_stopped);
	ClassDB::bind_method(D_METHOD("is_stopped"), &NavigationMover2D::is_stopped);

	ClassDB::bind_method(D_METHOD("set_destination", "position"), &NavigationMover2D::set_destination);
	ClassDB::bind_method(D_METHOD("get_destination"), &NavigationMover2D::get_destination);
	ClassDB::bind_method(D_METHOD("reset_path"), &NavigationMover2D::reset_path);
	ClassDB::bind_method(D_METHOD("warp", "position"), &NavigationMover2D::warp);
	ClassDB::bind_method(D_METHOD("has_path"), &NavigationMover2D::has_path);
	ClassDB::bind_method(D_METHOD("get_remaining_distance"), &NavigationMover2D::get_remaining_distance);
	ClassDB::bind_method(D_METHOD("get_current_velocity"), &NavigationMover2D::get_current_velocity);

	ADD_GROUP("Movement", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed", PROPERTY_HINT_RANGE, "0,2000,0.1,or_greater,suffix:px/s"), "set_speed", "get_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "angular_speed", PROPERTY_HINT_RANGE, U"0,1080,0.1,or_greater,suffix:\u00B0/s"), "set_angular_speed", "get_angular_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "acceleration", PROPERTY_HINT_RANGE, U"0,10000,0.1,or_greater,suffix:px/s\u00B2"), "set_acceleration", "get_acceleration");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "stopping_distance", PROPERTY_HINT_RANGE, "0,500,0.1,or_greater,suffix:px"), "set_stopping_distance", "get_stopping_distance");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_braking"), "set_auto_braking", "get_auto_braking");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "stopped"), "set_stopped", "is_stopped");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "update_position"), "set_update_position", "get_update_position");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "update_rotation"), "set_update_rotation", "get_update_rotation");
}

NavigationMover2D::NavigationMover2D() {
	// Pixel based defaults for a walking character (the base class defaults are coarse).
	set_path_desired_distance(8.0);
	set_max_speed(MAX(speed, (real_t)0.01));
	set_target_desired_distance(_effective_stop());
	connect("velocity_computed", callable_mp(this, &NavigationMover2D::_on_velocity_computed));
}

#endif // NAVIGATION_2D_DISABLED
