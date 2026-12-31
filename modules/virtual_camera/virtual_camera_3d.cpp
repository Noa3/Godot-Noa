/**************************************************************************/
/*  virtual_camera_3d.cpp                                                 */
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

#include "virtual_camera_3d.h"

#include "camera_blend.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"

LocalVector<VirtualCamera3D *> VirtualCamera3D::all_cameras;
uint64_t VirtualCamera3D::activation_counter = 0;

Node3D *VirtualCamera3D::_get_target(const NodePath &p_path) const {
	if (p_path.is_empty() || !is_inside_tree()) {
		return nullptr;
	}
	return Object::cast_to<Node3D>(get_node_or_null(p_path));
}

void VirtualCamera3D::_update_pose(float p_delta) {
	Node3D *follow_node = _get_target(follow);
	Node3D *look_node = _get_target(look_at);
	if (!follow_node && !look_node) {
		return;
	}
	Transform3D xf = get_global_transform();
	if (follow_node) {
		const Transform3D target = follow_node->get_global_transform();
		const Vector3 wanted = follow_offset_in_target_space ? target.xform(follow_offset) : target.origin + follow_offset;
		xf.origin = snap_next ? wanted : xf.origin.lerp(wanted, CameraBlendMath::damp_factor(follow_damping, p_delta));
	}
	if (look_node) {
		const Vector3 point = look_node->get_global_position() + look_at_offset;
		const Vector3 local = xf.affine_inverse().xform(point);
		if (snap_next) {
			if (!(point - xf.origin).is_zero_approx()) {
				xf = xf.looking_at(point, Vector3(0, 1, 0));
			}
		} else if (local.length_squared() > 1e-8f) {
			// Angles of the target from the middle of the picture, as seen from the camera.
			const float yaw = Math::atan2(local.x, -local.z);
			const float pitch = Math::atan2(local.y, Vector2(local.x, local.z).length());
			const float zone_x = Math::deg_to_rad(dead_zone.x);
			const float zone_y = Math::deg_to_rad(dead_zone.y);
			const float need_yaw = SIGN(yaw) * MAX(Math::abs(yaw) - zone_x, 0.0f);
			const float need_pitch = SIGN(pitch) * MAX(Math::abs(pitch) - zone_y, 0.0f);
			const float f = CameraBlendMath::damp_factor(aim_damping, p_delta);
			Basis b = xf.basis * Basis(Vector3(0, 1, 0), -need_yaw * f) * Basis(Vector3(1, 0, 0), need_pitch * f);
			// Keep the horizon level: rebuild the basis from the viewing direction.
			const Vector3 forward = -b.get_column(2).normalized();
			if (Math::abs(forward.y) < 0.999f) {
				b = Basis::looking_at(forward, Vector3(0, 1, 0));
			} else {
				b.orthonormalize();
			}
			xf.basis = b;
		}
	}
	snap_next = false;
	set_global_transform(xf);
}

Transform3D VirtualCamera3D::get_shake_transform() const {
	float amount = 0.0f;
	float freq_time = 0.0f;
	if (shake_time < shake_duration && shake_duration > 0.0f) {
		const float left = 1.0f - shake_time / shake_duration;
		amount += shake_strength * left * left;
		freq_time = shake_time * shake_frequency;
	}
	Vector3 offset;
	float roll = 0.0f;
	if (amount > 0.0f) {
		offset += Vector3(CameraBlendMath::noise(freq_time, 1.0f), CameraBlendMath::noise(freq_time, 2.0f), 0.0f) * amount * 0.25f;
		roll += CameraBlendMath::noise(freq_time, 3.0f) * amount * 0.05f;
	}
	if (noise_amplitude > 0.0f) {
		const float t = noise_time * noise_frequency;
		offset += Vector3(CameraBlendMath::noise(t, 4.0f), CameraBlendMath::noise(t, 5.0f), CameraBlendMath::noise(t, 6.0f)) * noise_amplitude * 0.1f;
		roll += CameraBlendMath::noise(t, 7.0f) * noise_amplitude * 0.01f;
	}
	return Transform3D(Basis(Vector3(0, 0, 1), roll), offset);
}

void VirtualCamera3D::shake(float p_strength, float p_duration, float p_frequency) {
	shake_strength = MAX(p_strength, 0.0f);
	shake_duration = MAX(p_duration, 0.0f);
	shake_frequency = MAX(p_frequency, 0.1f);
	shake_time = 0.0f;
}

void VirtualCamera3D::set_priority(int p_priority) {
	priority = p_priority;
}

void VirtualCamera3D::set_active(bool p_active) {
	if (p_active && !active) {
		activation_order = ++activation_counter;
		snap_next = true;
	}
	active = p_active;
}

void VirtualCamera3D::set_follow(const NodePath &p_path) {
	follow = p_path;
	snap_next = true;
}

void VirtualCamera3D::set_look_at(const NodePath &p_path) {
	look_at = p_path;
	snap_next = true;
}

void VirtualCamera3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			all_cameras.push_back(this);
			activation_order = ++activation_counter;
			snap_next = true;
		} break;
		case NOTIFICATION_EXIT_TREE: {
			all_cameras.erase(this);
		} break;
		case NOTIFICATION_READY: {
			// After the nodes it follows (default priority 0) and before the brain.
			set_process_priority(900);
			set_process(true);
		} break;
		case NOTIFICATION_PROCESS: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			const float delta = get_process_delta_time();
			if (shake_time < shake_duration) {
				shake_time += delta;
			}
			noise_time += delta;
			_update_pose(delta);
		} break;
	}
}

void VirtualCamera3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_priority", "priority"), &VirtualCamera3D::set_priority);
	ClassDB::bind_method(D_METHOD("get_priority"), &VirtualCamera3D::get_priority);
	ClassDB::bind_method(D_METHOD("set_active", "active"), &VirtualCamera3D::set_active);
	ClassDB::bind_method(D_METHOD("is_active"), &VirtualCamera3D::is_active);
	ClassDB::bind_method(D_METHOD("set_follow", "path"), &VirtualCamera3D::set_follow);
	ClassDB::bind_method(D_METHOD("get_follow"), &VirtualCamera3D::get_follow);
	ClassDB::bind_method(D_METHOD("set_follow_offset", "offset"), &VirtualCamera3D::set_follow_offset);
	ClassDB::bind_method(D_METHOD("get_follow_offset"), &VirtualCamera3D::get_follow_offset);
	ClassDB::bind_method(D_METHOD("set_follow_offset_in_target_space", "enable"), &VirtualCamera3D::set_follow_offset_in_target_space);
	ClassDB::bind_method(D_METHOD("is_follow_offset_in_target_space"), &VirtualCamera3D::is_follow_offset_in_target_space);
	ClassDB::bind_method(D_METHOD("set_follow_damping", "seconds"), &VirtualCamera3D::set_follow_damping);
	ClassDB::bind_method(D_METHOD("get_follow_damping"), &VirtualCamera3D::get_follow_damping);
	ClassDB::bind_method(D_METHOD("set_look_at_target", "path"), &VirtualCamera3D::set_look_at);
	ClassDB::bind_method(D_METHOD("get_look_at_target"), &VirtualCamera3D::get_look_at);
	ClassDB::bind_method(D_METHOD("set_look_at_offset", "offset"), &VirtualCamera3D::set_look_at_offset);
	ClassDB::bind_method(D_METHOD("get_look_at_offset"), &VirtualCamera3D::get_look_at_offset);
	ClassDB::bind_method(D_METHOD("set_dead_zone", "degrees"), &VirtualCamera3D::set_dead_zone);
	ClassDB::bind_method(D_METHOD("get_dead_zone"), &VirtualCamera3D::get_dead_zone);
	ClassDB::bind_method(D_METHOD("set_aim_damping", "seconds"), &VirtualCamera3D::set_aim_damping);
	ClassDB::bind_method(D_METHOD("get_aim_damping"), &VirtualCamera3D::get_aim_damping);
	ClassDB::bind_method(D_METHOD("set_fov", "fov"), &VirtualCamera3D::set_fov);
	ClassDB::bind_method(D_METHOD("get_fov"), &VirtualCamera3D::get_fov);
	ClassDB::bind_method(D_METHOD("set_blend_time", "seconds"), &VirtualCamera3D::set_blend_time);
	ClassDB::bind_method(D_METHOD("get_blend_time"), &VirtualCamera3D::get_blend_time);
	ClassDB::bind_method(D_METHOD("set_blend_style", "style"), &VirtualCamera3D::set_blend_style);
	ClassDB::bind_method(D_METHOD("get_blend_style"), &VirtualCamera3D::get_blend_style);
	ClassDB::bind_method(D_METHOD("set_noise_amplitude", "amplitude"), &VirtualCamera3D::set_noise_amplitude);
	ClassDB::bind_method(D_METHOD("get_noise_amplitude"), &VirtualCamera3D::get_noise_amplitude);
	ClassDB::bind_method(D_METHOD("set_noise_frequency", "frequency"), &VirtualCamera3D::set_noise_frequency);
	ClassDB::bind_method(D_METHOD("get_noise_frequency"), &VirtualCamera3D::get_noise_frequency);
	ClassDB::bind_method(D_METHOD("shake", "strength", "duration", "frequency"), &VirtualCamera3D::shake, DEFVAL(15.0));
	ClassDB::bind_method(D_METHOD("is_shaking"), &VirtualCamera3D::is_shaking);
	ClassDB::bind_method(D_METHOD("get_shake_transform"), &VirtualCamera3D::get_shake_transform);
	ClassDB::bind_method(D_METHOD("snap_to_targets"), &VirtualCamera3D::snap_to_targets);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "priority"), "set_priority", "get_priority");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "active"), "set_active", "is_active");
	ADD_GROUP("Follow", "follow_");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "follow", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node3D"), "set_follow", "get_follow");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "follow_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_follow_offset", "get_follow_offset");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "follow_offset_in_target_space"), "set_follow_offset_in_target_space", "is_follow_offset_in_target_space");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "follow_damping", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater,suffix:s"), "set_follow_damping", "get_follow_damping");
	ADD_GROUP("Look At", "look_at_");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "look_at_target", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node3D"), "set_look_at_target", "get_look_at_target");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "look_at_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_look_at_offset", "get_look_at_offset");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "dead_zone", PROPERTY_HINT_NONE, "suffix:\u00b0"), "set_dead_zone", "get_dead_zone");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "aim_damping", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater,suffix:s"), "set_aim_damping", "get_aim_damping");
	ADD_GROUP("Lens", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fov", PROPERTY_HINT_RANGE, "1,179,0.1,degrees"), "set_fov", "get_fov");
	ADD_GROUP("Blend", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blend_time", PROPERTY_HINT_RANGE, "-1,10,0.01,or_greater,suffix:s"), "set_blend_time", "get_blend_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "blend_style", PROPERTY_HINT_ENUM, "Brain Default:-1,Cut:0,Linear:1,Ease In:2,Ease Out:3,Ease In Out:4"), "set_blend_style", "get_blend_style");
	ADD_GROUP("Noise", "noise_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_amplitude", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_noise_amplitude", "get_noise_amplitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_frequency", PROPERTY_HINT_RANGE, "0,20,0.01,or_greater"), "set_noise_frequency", "get_noise_frequency");
}

VirtualCamera3D::VirtualCamera3D() {
}
