/**************************************************************************/
/*  virtual_camera_2d.cpp                                                 */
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

#include "virtual_camera_2d.h"

#include "camera_blend.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "scene/main/viewport.h"

LocalVector<VirtualCamera2D *> VirtualCamera2D::all_cameras;
uint64_t VirtualCamera2D::activation_counter = 0;

Node2D *VirtualCamera2D::_get_target() const {
	if (follow.is_empty() || !is_inside_tree()) {
		return nullptr;
	}
	return Object::cast_to<Node2D>(get_node_or_null(follow));
}

void VirtualCamera2D::_update_pose(float p_delta) {
	Node2D *target = _get_target();
	if (!target && !confine_enabled) {
		snap_next = false;
		return;
	}
	Vector2 cam_pos = get_global_position();
	if (target) {
		const Vector2 target_position = target->get_global_position();

		// Look ahead: the smoothed velocity of the target times the look-ahead time.
		if (snap_next || p_delta <= 0.0f || look_ahead_time <= 0.0f) {
			look_ahead_offset = Vector2();
		} else {
			const Vector2 ahead = (target_position - last_target_position) / p_delta * look_ahead_time;
			look_ahead_offset = look_ahead_offset.lerp(ahead, CameraBlendMath::damp_factor(look_ahead_smoothing, p_delta));
		}
		last_target_position = target_position;

		const Vector2 wanted = target_position + follow_offset + look_ahead_offset;
		if (snap_next) {
			cam_pos = wanted;
		} else {
			// The target may move inside the dead zone without moving the camera.
			const Vector2 diff = wanted - cam_pos;
			const Vector2 need = Vector2(SIGN(diff.x) * MAX(Math::abs(diff.x) - dead_zone.x, 0.0f), SIGN(diff.y) * MAX(Math::abs(diff.y) - dead_zone.y, 0.0f));
			cam_pos += need * CameraBlendMath::damp_factor(follow_damping, p_delta);
		}
	}
	if (confine_enabled) {
		cam_pos = CameraBlendMath::confine_to_rect(cam_pos, confine_rect, _get_view_size());
	}
	snap_next = false;
	set_global_position(cam_pos);
}

Vector2 VirtualCamera2D::_get_view_size() const {
	if (!is_inside_tree() || !get_viewport()) {
		return Vector2();
	}
	return get_viewport()->get_visible_rect().size / zoom;
}

Vector2 VirtualCamera2D::get_shake_offset() const {
	Vector2 offset;
	if (shake_time < shake_duration && shake_duration > 0.0f) {
		const float left = 1.0f - shake_time / shake_duration;
		const float t = shake_time * shake_frequency;
		offset += Vector2(CameraBlendMath::noise(t, 1.0f), CameraBlendMath::noise(t, 2.0f)) * shake_strength * left * left;
	}
	if (noise_amplitude > 0.0f) {
		const float t = noise_time * noise_frequency;
		offset += Vector2(CameraBlendMath::noise(t, 4.0f), CameraBlendMath::noise(t, 5.0f)) * noise_amplitude;
	}
	return offset / zoom;
}

void VirtualCamera2D::shake(float p_strength, float p_duration, float p_frequency) {
	shake_strength = MAX(p_strength, 0.0f);
	shake_duration = MAX(p_duration, 0.0f);
	shake_frequency = MAX(p_frequency, 0.1f);
	shake_time = 0.0f;
}

void VirtualCamera2D::set_active(bool p_active) {
	if (p_active && !active) {
		activation_order = ++activation_counter;
		snap_next = true;
	}
	active = p_active;
}

void VirtualCamera2D::set_follow(const NodePath &p_path) {
	follow = p_path;
	snap_next = true;
}

void VirtualCamera2D::_notification(int p_what) {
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

void VirtualCamera2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_priority", "priority"), &VirtualCamera2D::set_priority);
	ClassDB::bind_method(D_METHOD("get_priority"), &VirtualCamera2D::get_priority);
	ClassDB::bind_method(D_METHOD("set_active", "active"), &VirtualCamera2D::set_active);
	ClassDB::bind_method(D_METHOD("is_active"), &VirtualCamera2D::is_active);
	ClassDB::bind_method(D_METHOD("set_follow", "path"), &VirtualCamera2D::set_follow);
	ClassDB::bind_method(D_METHOD("get_follow"), &VirtualCamera2D::get_follow);
	ClassDB::bind_method(D_METHOD("set_follow_offset", "offset"), &VirtualCamera2D::set_follow_offset);
	ClassDB::bind_method(D_METHOD("get_follow_offset"), &VirtualCamera2D::get_follow_offset);
	ClassDB::bind_method(D_METHOD("set_follow_damping", "seconds"), &VirtualCamera2D::set_follow_damping);
	ClassDB::bind_method(D_METHOD("get_follow_damping"), &VirtualCamera2D::get_follow_damping);
	ClassDB::bind_method(D_METHOD("set_dead_zone", "size"), &VirtualCamera2D::set_dead_zone);
	ClassDB::bind_method(D_METHOD("get_dead_zone"), &VirtualCamera2D::get_dead_zone);
	ClassDB::bind_method(D_METHOD("set_look_ahead_time", "seconds"), &VirtualCamera2D::set_look_ahead_time);
	ClassDB::bind_method(D_METHOD("get_look_ahead_time"), &VirtualCamera2D::get_look_ahead_time);
	ClassDB::bind_method(D_METHOD("set_look_ahead_smoothing", "seconds"), &VirtualCamera2D::set_look_ahead_smoothing);
	ClassDB::bind_method(D_METHOD("get_look_ahead_smoothing"), &VirtualCamera2D::get_look_ahead_smoothing);
	ClassDB::bind_method(D_METHOD("set_zoom", "zoom"), &VirtualCamera2D::set_zoom);
	ClassDB::bind_method(D_METHOD("get_zoom"), &VirtualCamera2D::get_zoom);
	ClassDB::bind_method(D_METHOD("set_confine_enabled", "enabled"), &VirtualCamera2D::set_confine_enabled);
	ClassDB::bind_method(D_METHOD("is_confine_enabled"), &VirtualCamera2D::is_confine_enabled);
	ClassDB::bind_method(D_METHOD("set_confine_rect", "rect"), &VirtualCamera2D::set_confine_rect);
	ClassDB::bind_method(D_METHOD("get_confine_rect"), &VirtualCamera2D::get_confine_rect);
	ClassDB::bind_method(D_METHOD("set_blend_time", "seconds"), &VirtualCamera2D::set_blend_time);
	ClassDB::bind_method(D_METHOD("get_blend_time"), &VirtualCamera2D::get_blend_time);
	ClassDB::bind_method(D_METHOD("set_blend_style", "style"), &VirtualCamera2D::set_blend_style);
	ClassDB::bind_method(D_METHOD("get_blend_style"), &VirtualCamera2D::get_blend_style);
	ClassDB::bind_method(D_METHOD("set_noise_amplitude", "amplitude"), &VirtualCamera2D::set_noise_amplitude);
	ClassDB::bind_method(D_METHOD("get_noise_amplitude"), &VirtualCamera2D::get_noise_amplitude);
	ClassDB::bind_method(D_METHOD("set_noise_frequency", "frequency"), &VirtualCamera2D::set_noise_frequency);
	ClassDB::bind_method(D_METHOD("get_noise_frequency"), &VirtualCamera2D::get_noise_frequency);
	ClassDB::bind_method(D_METHOD("shake", "strength", "duration", "frequency"), &VirtualCamera2D::shake, DEFVAL(15.0));
	ClassDB::bind_method(D_METHOD("is_shaking"), &VirtualCamera2D::is_shaking);
	ClassDB::bind_method(D_METHOD("get_shake_offset"), &VirtualCamera2D::get_shake_offset);
	ClassDB::bind_method(D_METHOD("snap_to_target"), &VirtualCamera2D::snap_to_target);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "priority"), "set_priority", "get_priority");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "active"), "set_active", "is_active");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "zoom", PROPERTY_HINT_RANGE, "0.01,16,0.01,or_greater"), "set_zoom", "get_zoom");
	ADD_GROUP("Follow", "follow_");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "follow", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node2D"), "set_follow", "get_follow");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "follow_offset", PROPERTY_HINT_NONE, "suffix:px"), "set_follow_offset", "get_follow_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "follow_damping", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater,suffix:s"), "set_follow_damping", "get_follow_damping");
	ADD_GROUP("Framing", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "dead_zone", PROPERTY_HINT_NONE, "suffix:px"), "set_dead_zone", "get_dead_zone");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "look_ahead_time", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater,suffix:s"), "set_look_ahead_time", "get_look_ahead_time");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "look_ahead_smoothing", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater,suffix:s"), "set_look_ahead_smoothing", "get_look_ahead_smoothing");
	ADD_GROUP("Confine", "confine_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "confine_enabled"), "set_confine_enabled", "is_confine_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::RECT2, "confine_rect", PROPERTY_HINT_NONE, "suffix:px"), "set_confine_rect", "get_confine_rect");
	ADD_GROUP("Blend", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blend_time", PROPERTY_HINT_RANGE, "-1,10,0.01,or_greater,suffix:s"), "set_blend_time", "get_blend_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "blend_style", PROPERTY_HINT_ENUM, "Brain Default:-1,Cut:0,Linear:1,Ease In:2,Ease Out:3,Ease In Out:4"), "set_blend_style", "get_blend_style");
	ADD_GROUP("Noise", "noise_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_amplitude", PROPERTY_HINT_RANGE, "0,50,0.01,or_greater,suffix:px"), "set_noise_amplitude", "get_noise_amplitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_frequency", PROPERTY_HINT_RANGE, "0,20,0.01,or_greater"), "set_noise_frequency", "get_noise_frequency");
}
