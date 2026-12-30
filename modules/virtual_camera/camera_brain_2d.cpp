/**************************************************************************/
/*  camera_brain_2d.cpp                                                   */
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

#include "camera_brain_2d.h"

#include "camera_blend.h"
#include "virtual_camera_2d.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"

Camera2D *CameraBrain2D::_get_camera() const {
	if (!camera_path.is_empty()) {
		return Object::cast_to<Camera2D>(get_node_or_null(camera_path));
	}
	return Object::cast_to<Camera2D>(get_parent());
}

VirtualCamera2D *CameraBrain2D::_pick() const {
	VirtualCamera2D *best = nullptr;
	for (VirtualCamera2D *vc : VirtualCamera2D::get_all()) {
		if (!vc->is_active() || !vc->is_inside_tree()) {
			continue;
		}
		if (!best || vc->get_priority() > best->get_priority() || (vc->get_priority() == best->get_priority() && vc->get_activation_order() > best->get_activation_order())) {
			best = vc;
		}
	}
	return best;
}

VirtualCamera2D *CameraBrain2D::get_active_camera() const {
	return Object::cast_to<VirtualCamera2D>(ObjectDB::get_instance(active_id));
}

float CameraBrain2D::get_blend_progress() const {
	if (blend_duration <= 0.0f) {
		return 1.0f;
	}
	return CLAMP(blend_elapsed / blend_duration, 0.0f, 1.0f);
}

void CameraBrain2D::cut() {
	blend_elapsed = blend_duration;
}

void CameraBrain2D::_update(float p_delta) {
	Camera2D *camera = _get_camera();
	VirtualCamera2D *target = _pick();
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
	goal.position = target->get_global_position();
	goal.zoom = target->get_zoom();
	Pose out = goal;
	if (blend_duration > 0.0f && blend_elapsed < blend_duration) {
		const float w = CameraBlendMath::ease(blend_elapsed / blend_duration, blend_curve);
		out.position = blend_from.position.lerp(goal.position, w);
		// Zoom is blended on a log scale so that 1 to 4 looks as even as 4 to 16.
		out.zoom = Math::exp(Math::lerp(Math::log(blend_from.zoom), Math::log(goal.zoom), w));
	}
	last_pose = out;
	has_last_pose = true;

	// The shake of the camera that is shown.
	camera->set_global_position(out.position + target->get_shake_offset());
	camera->set_zoom(Vector2(out.zoom, out.zoom));
}

void CameraBrain2D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			// After the virtual cameras (900) and everything they follow, before PixelPerfectCamera2D (1100).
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

void CameraBrain2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_camera_path", "path"), &CameraBrain2D::set_camera_path);
	ClassDB::bind_method(D_METHOD("get_camera_path"), &CameraBrain2D::get_camera_path);
	ClassDB::bind_method(D_METHOD("set_default_blend_time", "seconds"), &CameraBrain2D::set_default_blend_time);
	ClassDB::bind_method(D_METHOD("get_default_blend_time"), &CameraBrain2D::get_default_blend_time);
	ClassDB::bind_method(D_METHOD("set_default_blend_style", "style"), &CameraBrain2D::set_default_blend_style);
	ClassDB::bind_method(D_METHOD("get_default_blend_style"), &CameraBrain2D::get_default_blend_style);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &CameraBrain2D::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &CameraBrain2D::is_enabled);
	ClassDB::bind_method(D_METHOD("get_active_camera"), &CameraBrain2D::get_active_camera);
	ClassDB::bind_method(D_METHOD("is_blending"), &CameraBrain2D::is_blending);
	ClassDB::bind_method(D_METHOD("get_blend_progress"), &CameraBrain2D::get_blend_progress);
	ClassDB::bind_method(D_METHOD("cut"), &CameraBrain2D::cut);
	ClassDB::bind_method(D_METHOD("update", "delta"), &CameraBrain2D::update);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "camera", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Camera2D"), "set_camera_path", "get_camera_path");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "default_blend_time", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater,suffix:s"), "set_default_blend_time", "get_default_blend_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "default_blend_style", PROPERTY_HINT_ENUM, "Cut,Linear,Ease In,Ease Out,Ease In Out"), "set_default_blend_style", "get_default_blend_style");

	ADD_SIGNAL(MethodInfo("camera_changed", PropertyInfo(Variant::OBJECT, "virtual_camera", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "VirtualCamera2D")));

	BIND_ENUM_CONSTANT(BLEND_CUT);
	BIND_ENUM_CONSTANT(BLEND_LINEAR);
	BIND_ENUM_CONSTANT(BLEND_EASE_IN);
	BIND_ENUM_CONSTANT(BLEND_EASE_OUT);
	BIND_ENUM_CONSTANT(BLEND_EASE_IN_OUT);
}
