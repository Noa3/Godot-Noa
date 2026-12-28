/**************************************************************************/
/*  pixel_perfect_camera_2d.cpp                                           */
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

#include "pixel_perfect_camera_2d.h"

#include "camera_blend.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "scene/2d/camera_2d.h"
#include "scene/main/viewport.h"

Camera2D *PixelPerfectCamera2D::_get_camera() const {
	if (!camera_path.is_empty()) {
		return Object::cast_to<Camera2D>(get_node_or_null(camera_path));
	}
	return Object::cast_to<Camera2D>(get_parent());
}

void PixelPerfectCamera2D::set_reference_resolution(const Vector2i &p_size) {
	reference_resolution = Vector2i(MAX(p_size.x, 1), MAX(p_size.y, 1));
}

void PixelPerfectCamera2D::update() {
	Camera2D *cam = _get_camera();
	if (!enabled || !cam || !cam->is_inside_tree()) {
		return;
	}
	if (integer_zoom && cam->get_viewport()) {
		zoom_value = CameraBlendMath::integer_scale(cam->get_viewport()->get_visible_rect().size, reference_resolution);
		cam->set_zoom(Vector2(zoom_value, zoom_value));
	} else {
		zoom_value = cam->get_zoom().x;
	}
	if (snap_position) {
		const Vector2 current = cam->get_global_position();
		// Someone moved the camera since the last frame: that is the new unrounded position.
		if (!has_applied || !current.is_equal_approx(applied_position)) {
			raw_position = current;
		}
		applied_position = CameraBlendMath::snap_to_pixel(raw_position, zoom_value);
		cam->set_global_position(applied_position);
		has_applied = true;
	} else {
		has_applied = false;
	}
}

void PixelPerfectCamera2D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			set_process(!Engine::get_singleton()->is_editor_hint());
			set_process_priority(1100);
		} break;
		case NOTIFICATION_PROCESS: {
			update();
		} break;
	}
}

void PixelPerfectCamera2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_camera_path", "path"), &PixelPerfectCamera2D::set_camera_path);
	ClassDB::bind_method(D_METHOD("get_camera_path"), &PixelPerfectCamera2D::get_camera_path);
	ClassDB::bind_method(D_METHOD("set_reference_resolution", "size"), &PixelPerfectCamera2D::set_reference_resolution);
	ClassDB::bind_method(D_METHOD("get_reference_resolution"), &PixelPerfectCamera2D::get_reference_resolution);
	ClassDB::bind_method(D_METHOD("set_integer_zoom", "enable"), &PixelPerfectCamera2D::set_integer_zoom);
	ClassDB::bind_method(D_METHOD("is_integer_zoom"), &PixelPerfectCamera2D::is_integer_zoom);
	ClassDB::bind_method(D_METHOD("set_snap_position", "enable"), &PixelPerfectCamera2D::set_snap_position);
	ClassDB::bind_method(D_METHOD("is_snap_position"), &PixelPerfectCamera2D::is_snap_position);
	ClassDB::bind_method(D_METHOD("set_enabled", "enable"), &PixelPerfectCamera2D::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &PixelPerfectCamera2D::is_enabled);
	ClassDB::bind_method(D_METHOD("get_effective_zoom"), &PixelPerfectCamera2D::get_effective_zoom);
	ClassDB::bind_method(D_METHOD("update"), &PixelPerfectCamera2D::update);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "camera", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Camera2D"), "set_camera_path", "get_camera_path");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "reference_resolution", PROPERTY_HINT_NONE, "suffix:px"), "set_reference_resolution", "get_reference_resolution");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "integer_zoom"), "set_integer_zoom", "is_integer_zoom");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "snap_position"), "set_snap_position", "is_snap_position");
}
