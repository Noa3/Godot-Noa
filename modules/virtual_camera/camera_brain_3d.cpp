/**************************************************************************/
/*  camera_brain_3d.cpp                                                   */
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

#include "camera_brain_3d.h"

#include "camera_blend.h"
#include "virtual_camera_3d.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"

Camera3D *CameraBrain3D::_get_camera() const {
	if (!camera_path.is_empty()) {
		return Object::cast_to<Camera3D>(get_node_or_null(camera_path));
	}
	return Object::cast_to<Camera3D>(get_parent());
}

VirtualCamera3D *CameraBrain3D::_pick() const {
	VirtualCamera3D *best = nullptr;
	for (VirtualCamera3D *vc : VirtualCamera3D::get_all()) {
		if (!vc->is_active() || !vc->is_inside_tree()) {
			continue;
		}
		if (!best || vc->get_priority() > best->get_priority() || (vc->get_priority() == best->get_priority() && vc->get_activation_order() > best->get_activation_order())) {
			best = vc;
		}
	}
	return best;
}

VirtualCamera3D *CameraBrain3D::get_active_camera() const {
	return Object::cast_to<VirtualCamera3D>(ObjectDB::get_instance(active_id));
}

float CameraBrain3D::get_blend_progress() const {
	if (blend_duration <= 0.0f) {
		return 1.0f;
	}
	return CLAMP(blend_elapsed / blend_duration, 0.0f, 1.0f);
}

void CameraBrain3D::cut() {
	blend_elapsed = blend_duration;
}

void CameraBrain3D::_update(float p_delta) {
	Camera3D *camera = _get_camera();
	VirtualCamera3D *target = _pick();
	if (!camera || !target || !enabled) {
		return;
	}
	if (target->get_instance_id() != active_id) {
		float time = target->get_blend_time() >= 0.0f ? target->get_blend_time() : default_blend_time;
		blend_curve = target->get_blend_style() >= 0 ? target->get_blend_style() : int(default_blend_style);
		if (!has_last_pose || blend_curve == BLEND_CUT) {
			time = 0.0f;
		}
		blend_from = last_pose;
		blend_elapsed = 0.0f;
		blend_duration = time;
		active_id = target->get_instance_id();
		emit_signal(SNAME("camera_changed"), target);
	}
	if (blend_elapsed < blend_duration) {
		blend_elapsed += p_delta;
	}

	Pose goal;
	goal.transform = target->get_global_transform().orthonormalized();
	goal.fov = target->get_fov();
	Pose out = goal;
	if (blend_duration > 0.0f && blend_elapsed < blend_duration) {
		const float w = CameraBlendMath::ease(blend_elapsed / blend_duration, blend_curve);
		const Quaternion qa = blend_from.transform.basis.get_rotation_quaternion();
		const Quaternion qb = goal.transform.basis.get_rotation_quaternion();
		out.transform = Transform3D(Basis(qa.slerp(qb, w)), blend_from.transform.origin.lerp(goal.transform.origin, w));
		out.fov = Math::lerp(blend_from.fov, goal.fov, w);
	}
	last_pose = out;
	has_last_pose = true;

	// The shake of the camera that is shown, fading in with the blend.
	Transform3D shaken = out.transform;
	const Transform3D shake = target->get_shake_transform();
	if (!shake.is_equal_approx(Transform3D())) {
		shaken = out.transform * shake;
	}
	camera->set_global_transform(shaken);
	if (camera->get_projection() == Camera3D::PROJECTION_PERSPECTIVE) {
		camera->set_fov(out.fov);
	}
}

void CameraBrain3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			// After the virtual cameras (900) and everything they follow.
			set_process_priority(1000);
			set_process(true);
		} break;
		case NOTIFICATION_PROCESS: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				_update(get_process_delta_time());
			}
		} break;
	}
}

void CameraBrain3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_camera_path", "path"), &CameraBrain3D::set_camera_path);
	ClassDB::bind_method(D_METHOD("get_camera_path"), &CameraBrain3D::get_camera_path);
	ClassDB::bind_method(D_METHOD("set_default_blend_time", "seconds"), &CameraBrain3D::set_default_blend_time);
	ClassDB::bind_method(D_METHOD("get_default_blend_time"), &CameraBrain3D::get_default_blend_time);
	ClassDB::bind_method(D_METHOD("set_default_blend_style", "style"), &CameraBrain3D::set_default_blend_style);
	ClassDB::bind_method(D_METHOD("get_default_blend_style"), &CameraBrain3D::get_default_blend_style);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &CameraBrain3D::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &CameraBrain3D::is_enabled);
	ClassDB::bind_method(D_METHOD("get_active_camera"), &CameraBrain3D::get_active_camera);
	ClassDB::bind_method(D_METHOD("is_blending"), &CameraBrain3D::is_blending);
	ClassDB::bind_method(D_METHOD("get_blend_progress"), &CameraBrain3D::get_blend_progress);
	ClassDB::bind_method(D_METHOD("cut"), &CameraBrain3D::cut);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "camera", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Camera3D"), "set_camera_path", "get_camera_path");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "default_blend_time", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater,suffix:s"), "set_default_blend_time", "get_default_blend_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "default_blend_style", PROPERTY_HINT_ENUM, "Cut,Linear,Ease In,Ease Out,Ease In Out"), "set_default_blend_style", "get_default_blend_style");

	ADD_SIGNAL(MethodInfo("camera_changed", PropertyInfo(Variant::OBJECT, "virtual_camera", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "VirtualCamera3D")));

	BIND_ENUM_CONSTANT(BLEND_CUT);
	BIND_ENUM_CONSTANT(BLEND_LINEAR);
	BIND_ENUM_CONSTANT(BLEND_EASE_IN);
	BIND_ENUM_CONSTANT(BLEND_EASE_OUT);
	BIND_ENUM_CONSTANT(BLEND_EASE_IN_OUT);
}

CameraBrain3D::CameraBrain3D() {
}
