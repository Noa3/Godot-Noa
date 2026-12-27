/**************************************************************************/
/*  navigation_mover_3d.cpp                                               */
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

#ifndef NAVIGATION_3D_DISABLED

#include "navigation_mover_3d.h"

#include "navigation_agent_types.h"
#include "navigation_areas.h"
#include "navigation_mover_math.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/3d/node_3d.h"
#include "servers/navigation_3d/navigation_server_3d.h"

#ifndef PHYSICS_3D_DISABLED
#include "scene/3d/physics/character_body_3d.h"
#include "scene/3d/physics/rigid_body_3d.h"
#endif // PHYSICS_3D_DISABLED

real_t NavigationMover3D::braking_speed(real_t p_max_speed, real_t p_acceleration, real_t p_distance_left) {
	return NavigationMoverMath::braking_speed(p_max_speed, p_acceleration, p_distance_left);
}

real_t NavigationMover3D::path_length_from(const Vector3 &p_from, const Vector<Vector3> &p_path, int p_index, real_t p_height_offset) {
	real_t length = 0.0;
	Vector3 previous = p_from;
	for (int i = MAX(p_index, 0); i < p_path.size(); i++) {
		const Vector3 point = p_path[i] - Vector3(0, p_height_offset, 0);
		length += previous.distance_to(point);
		previous = point;
	}
	return length;
}

real_t NavigationMover3D::effective_stopping_distance(real_t p_stopping_distance) {
	return NavigationMoverMath::effective_stopping_distance(p_stopping_distance);
}

Node3D *NavigationMover3D::_get_body() const {
	return Object::cast_to<Node3D>(get_parent());
}

bool NavigationMover3D::_is_physics_body(Node3D *p_body) const {
#ifndef PHYSICS_3D_DISABLED
	return Object::cast_to<CharacterBody3D>(p_body) != nullptr;
#else
	return false;
#endif // PHYSICS_3D_DISABLED
}

void NavigationMover3D::_physics_step(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	Node3D *body = _get_body();
	if (!body || !body->is_inside_tree()) {
		return;
	}

	const bool physics_body = _is_physics_body(body);
	const bool navigating = !is_navigation_finished();

	if (!navigating && current_velocity.is_zero_approx()) {
		return; // Idle: the parent belongs to the user's own code.
	}

	Vector3 desired;
	if (navigating && !stopped) {
		const Vector3 position = body->get_global_position();
		Vector3 direction = get_next_path_position() - position;
		if (physics_body) {
			direction.y = 0.0;
		}
		if (direction.length_squared() > CMP_EPSILON2) {
			real_t target_speed = speed;
			if (auto_braking) {
				// The navigation ends within the stopping distance of the target, or, when the target cannot be
				// reached (it is off the mesh), at the last waypoint.
				const bool reachable = get_final_position().distance_to(get_target_position()) <= get_target_desired_distance();
				const real_t stop = reachable ? effective_stopping_distance(stopping_distance) : MAX(get_path_desired_distance(), effective_stopping_distance(stopping_distance));
				target_speed = braking_speed(speed, acceleration, get_remaining_distance() - stop);
			}
			desired = direction.normalized() * target_speed;
		}
	}

	if (!navigating && !stopped) {
		// Arrived: stand still at once.
		current_velocity = Vector3();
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

void NavigationMover3D::_on_velocity_computed(const Vector3 &p_safe_velocity) {
	if (!is_inside_tree() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	_apply_velocity(p_safe_velocity, pending_delta > 0.0 ? pending_delta : get_physics_process_delta_time());
}

void NavigationMover3D::_apply_velocity(const Vector3 &p_velocity, real_t p_delta) {
	Node3D *body = _get_body();
	if (!body || !body->is_inside_tree()) {
		return;
	}

	if (update_rotation && angular_speed > 0.0) {
		Vector3 wanted(p_velocity.x, 0.0, p_velocity.z);
		Transform3D transform = body->get_global_transform();
		Vector3 forward = -transform.basis.get_column(2);
		forward.y = 0.0;
		if (wanted.length_squared() > 0.0001 && forward.length_squared() > CMP_EPSILON2) {
			const real_t angle = forward.normalized().signed_angle_to(wanted.normalized(), Vector3(0, 1, 0));
			const real_t max_step = Math::deg_to_rad(angular_speed) * p_delta;
			const real_t step = CLAMP(angle, -max_step, max_step);
			transform.basis = Basis(Vector3(0, 1, 0), step) * transform.basis;
			body->set_global_transform(transform);
		}
	}

	if (!update_position) {
		return;
	}

#ifndef PHYSICS_3D_DISABLED
	CharacterBody3D *character = Object::cast_to<CharacterBody3D>(body);
	if (character) {
		Vector3 velocity = character->get_velocity();
		velocity.x = p_velocity.x;
		velocity.z = p_velocity.z;
		if (use_gravity) {
			if (character->is_on_floor()) {
				velocity.y = MAX(velocity.y, (real_t)0.0);
			} else {
				const real_t gravity = GLOBAL_GET("physics/3d/default_gravity");
				const Vector3 gravity_vector = GLOBAL_GET("physics/3d/default_gravity_vector");
				velocity += gravity_vector * gravity * p_delta;
			}
		} else {
			velocity.y = p_velocity.y;
		}
		character->set_velocity(velocity);
		character->move_and_slide();
		return;
	}
#endif // PHYSICS_3D_DISABLED

	body->set_global_position(body->get_global_position() + p_velocity * p_delta);
}

void NavigationMover3D::set_speed(real_t p_speed) {
	speed = MAX(p_speed, (real_t)0.0);
	// The avoidance would otherwise cut the speed down to its own limit.
	set_max_speed(MAX(speed, (real_t)0.01));
}

real_t NavigationMover3D::get_speed() const {
	return speed;
}

void NavigationMover3D::set_angular_speed(real_t p_degrees_per_second) {
	angular_speed = MAX(p_degrees_per_second, (real_t)0.0);
}

real_t NavigationMover3D::get_angular_speed() const {
	return angular_speed;
}

void NavigationMover3D::set_acceleration(real_t p_acceleration) {
	acceleration = MAX(p_acceleration, (real_t)0.0);
}

real_t NavigationMover3D::get_acceleration() const {
	return acceleration;
}

void NavigationMover3D::set_stopping_distance(real_t p_distance) {
	stopping_distance = MAX(p_distance, (real_t)0.0);
	set_target_desired_distance(effective_stopping_distance(stopping_distance));
}

real_t NavigationMover3D::get_stopping_distance() const {
	return stopping_distance;
}

void NavigationMover3D::set_auto_braking(bool p_enabled) {
	auto_braking = p_enabled;
}

bool NavigationMover3D::get_auto_braking() const {
	return auto_braking;
}

void NavigationMover3D::set_update_position(bool p_enabled) {
	update_position = p_enabled;
}

bool NavigationMover3D::get_update_position() const {
	return update_position;
}

void NavigationMover3D::set_update_rotation(bool p_enabled) {
	update_rotation = p_enabled;
}

bool NavigationMover3D::get_update_rotation() const {
	return update_rotation;
}

void NavigationMover3D::set_use_gravity(bool p_enabled) {
	use_gravity = p_enabled;
}

bool NavigationMover3D::get_use_gravity() const {
	return use_gravity;
}

void NavigationMover3D::set_stopped(bool p_stopped) {
	stopped = p_stopped;
}

bool NavigationMover3D::is_stopped() const {
	return stopped;
}

void NavigationMover3D::_apply_agent_type() {
	Node3D *body = _get_body();
	if (!body || !body->is_inside_tree() || !body->is_inside_world()) {
		return;
	}
	// An empty or unknown type gives the default map of the world.
	set_navigation_map(NavigationAgentTypes::get_map(body->get_world_3d().ptr(), agent_type));
}

void NavigationMover3D::set_area_cost(int p_area, real_t p_cost) {
	ERR_FAIL_COND_MSG(p_area < 1 || p_area > NavigationAreas::AREA_COUNT, "Area number must be between 1 and 32 inclusive.");
	ERR_FAIL_COND_MSG(p_cost < 0.0, "The area cost must not be negative. Use reset_area_cost() to use the cost of the area again.");
	set_layer_travel_cost(p_area, p_cost);
}

real_t NavigationMover3D::get_area_cost(int p_area) const {
	ERR_FAIL_COND_V_MSG(p_area < 1 || p_area > NavigationAreas::AREA_COUNT, 1.0, "Area number must be between 1 and 32 inclusive.");
	const real_t override_cost = get_layer_travel_cost(p_area);
	return override_cost >= 0.0 ? override_cost : NavigationAreas::get_area_cost(p_area);
}

void NavigationMover3D::reset_area_cost(int p_area) {
	ERR_FAIL_COND_MSG(p_area < 1 || p_area > NavigationAreas::AREA_COUNT, "Area number must be between 1 and 32 inclusive.");
	set_layer_travel_cost(p_area, -1.0);
}

void NavigationMover3D::set_agent_type(const String &p_type) {
	if (agent_type == p_type) {
		return;
	}
	agent_type = p_type;
	_apply_agent_type();
}

String NavigationMover3D::get_agent_type() const {
	return agent_type;
}

bool NavigationMover3D::set_destination(const Vector3 &p_position) {
	if (!is_inside_tree() || !_get_body()) {
		return false;
	}
	Vector3 target = p_position;
	// Use the point of the navigation mesh that is closest to the position, the way the path search does anyway.
	// That keeps the target and the end of the path at the same height, so that arriving is recognized.
	NavigationServer3D *server = NavigationServer3D::get_singleton();
	const RID map = get_navigation_map();
	if (server && map.is_valid() && server->map_get_iteration_id(map) != 0 && !server->map_get_regions(map).is_empty()) {
		target = server->map_get_closest_point(map, p_position);
	}
	set_target_position(target);
	return true;
}

Vector3 NavigationMover3D::get_destination() const {
	return get_target_position();
}

void NavigationMover3D::reset_path() {
	Node3D *body = _get_body();
	if (!body || !body->is_inside_tree()) {
		return;
	}
	// Making the current position the target ends the navigation on the next update.
	set_target_position(body->get_global_position());
}

void NavigationMover3D::warp(const Vector3 &p_position) {
	Node3D *body = _get_body();
	if (!body || !body->is_inside_tree()) {
		return;
	}
	body->set_global_position(p_position);
	current_velocity = Vector3();
	if (!is_navigation_finished()) {
		// Plan the path again from the new position.
		set_target_position(get_target_position());
	}
}

bool NavigationMover3D::has_path() {
	return !is_navigation_finished() && !get_current_navigation_path().is_empty();
}

real_t NavigationMover3D::get_remaining_distance() {
	Node3D *body = _get_body();
	if (!body || !body->is_inside_tree() || is_navigation_finished()) {
		return 0.0;
	}
	const Vector3 position = body->get_global_position();
	const Vector<Vector3> &path = get_current_navigation_path();
	if (path.is_empty()) {
		return position.distance_to(get_target_position());
	}
	return path_length_from(position, path, get_current_navigation_path_index(), get_path_height_offset());
}

Vector3 NavigationMover3D::get_current_velocity() const {
	return current_velocity;
}

PackedStringArray NavigationMover3D::get_configuration_warnings() const {
	PackedStringArray warnings = NavigationAgent3D::get_configuration_warnings();

#ifndef PHYSICS_3D_DISABLED
	if (Object::cast_to<RigidBody3D>(get_parent())) {
		warnings.push_back(RTR("A RigidBody3D is moved by the physics engine. NavigationMover3D moves a CharacterBody3D or any other Node3D. For a RigidBody3D, read get_current_velocity() and apply it yourself."));
	}
#endif // PHYSICS_3D_DISABLED

	return warnings;
}

void NavigationMover3D::_validate_property(PropertyInfo &p_property) const {
	// The stopping distance and the speed replace these properties.
	if (p_property.name == "target_desired_distance" || p_property.name == "max_speed") {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
	if (p_property.name == "agent_type") {
		// Suggest the types of the project settings, but do not forbid other names.
		p_property.hint = PROPERTY_HINT_ENUM_SUGGESTION;
		p_property.hint_string = String(",").join(NavigationAgentTypes::get_type_names());
	}
}

void NavigationMover3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_POST_ENTER_TREE: {
			_apply_agent_type();
		} break;

		case NOTIFICATION_INTERNAL_PHYSICS_PROCESS: {
			_physics_step(get_physics_process_delta_time());
		} break;
	}
}

void NavigationMover3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_speed", "speed"), &NavigationMover3D::set_speed);
	ClassDB::bind_method(D_METHOD("get_speed"), &NavigationMover3D::get_speed);
	ClassDB::bind_method(D_METHOD("set_angular_speed", "degrees_per_second"), &NavigationMover3D::set_angular_speed);
	ClassDB::bind_method(D_METHOD("get_angular_speed"), &NavigationMover3D::get_angular_speed);
	ClassDB::bind_method(D_METHOD("set_acceleration", "acceleration"), &NavigationMover3D::set_acceleration);
	ClassDB::bind_method(D_METHOD("get_acceleration"), &NavigationMover3D::get_acceleration);
	ClassDB::bind_method(D_METHOD("set_stopping_distance", "distance"), &NavigationMover3D::set_stopping_distance);
	ClassDB::bind_method(D_METHOD("get_stopping_distance"), &NavigationMover3D::get_stopping_distance);
	ClassDB::bind_method(D_METHOD("set_auto_braking", "enabled"), &NavigationMover3D::set_auto_braking);
	ClassDB::bind_method(D_METHOD("get_auto_braking"), &NavigationMover3D::get_auto_braking);
	ClassDB::bind_method(D_METHOD("set_update_position", "enabled"), &NavigationMover3D::set_update_position);
	ClassDB::bind_method(D_METHOD("get_update_position"), &NavigationMover3D::get_update_position);
	ClassDB::bind_method(D_METHOD("set_update_rotation", "enabled"), &NavigationMover3D::set_update_rotation);
	ClassDB::bind_method(D_METHOD("get_update_rotation"), &NavigationMover3D::get_update_rotation);
	ClassDB::bind_method(D_METHOD("set_use_gravity", "enabled"), &NavigationMover3D::set_use_gravity);
	ClassDB::bind_method(D_METHOD("get_use_gravity"), &NavigationMover3D::get_use_gravity);
	ClassDB::bind_method(D_METHOD("set_stopped", "stopped"), &NavigationMover3D::set_stopped);
	ClassDB::bind_method(D_METHOD("is_stopped"), &NavigationMover3D::is_stopped);

	ClassDB::bind_method(D_METHOD("set_area_cost", "area", "cost"), &NavigationMover3D::set_area_cost);
	ClassDB::bind_method(D_METHOD("get_area_cost", "area"), &NavigationMover3D::get_area_cost);
	ClassDB::bind_method(D_METHOD("reset_area_cost", "area"), &NavigationMover3D::reset_area_cost);

	ClassDB::bind_method(D_METHOD("set_agent_type", "agent_type"), &NavigationMover3D::set_agent_type);
	ClassDB::bind_method(D_METHOD("get_agent_type"), &NavigationMover3D::get_agent_type);

	ClassDB::bind_method(D_METHOD("set_destination", "position"), &NavigationMover3D::set_destination);
	ClassDB::bind_method(D_METHOD("get_destination"), &NavigationMover3D::get_destination);
	ClassDB::bind_method(D_METHOD("reset_path"), &NavigationMover3D::reset_path);
	ClassDB::bind_method(D_METHOD("warp", "position"), &NavigationMover3D::warp);
	ClassDB::bind_method(D_METHOD("has_path"), &NavigationMover3D::has_path);
	ClassDB::bind_method(D_METHOD("get_remaining_distance"), &NavigationMover3D::get_remaining_distance);
	ClassDB::bind_method(D_METHOD("get_current_velocity"), &NavigationMover3D::get_current_velocity);

	ADD_GROUP("Movement", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed", PROPERTY_HINT_RANGE, "0,100,0.01,or_greater,suffix:m/s"), "set_speed", "get_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "angular_speed", PROPERTY_HINT_RANGE, U"0,1080,0.1,or_greater,suffix:\u00B0/s"), "set_angular_speed", "get_angular_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "acceleration", PROPERTY_HINT_RANGE, U"0,100,0.01,or_greater,suffix:m/s\u00B2"), "set_acceleration", "get_acceleration");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "stopping_distance", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater,suffix:m"), "set_stopping_distance", "get_stopping_distance");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_braking"), "set_auto_braking", "get_auto_braking");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "stopped"), "set_stopped", "is_stopped");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "update_position"), "set_update_position", "get_update_position");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "update_rotation"), "set_update_rotation", "get_update_rotation");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_gravity"), "set_use_gravity", "get_use_gravity");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "agent_type", PROPERTY_HINT_ENUM_SUGGESTION, ""), "set_agent_type", "get_agent_type");
}

NavigationMover3D::NavigationMover3D() {
	// Sensible defaults for a walking character (the base class defaults of 1 m are coarse).
	set_path_desired_distance(0.3);
	set_max_speed(MAX(speed, (real_t)0.01));
	// Like an area mask of "everything": the mover walks on every area unless told otherwise.
	set_navigation_layers(0xFFFFFFFF);
	set_target_desired_distance(effective_stopping_distance(stopping_distance));
	connect("velocity_computed", callable_mp(this, &NavigationMover3D::_on_velocity_computed));
}

#endif // NAVIGATION_3D_DISABLED
