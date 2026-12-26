/**************************************************************************/
/*  sdf_shadow_proxy_3d.cpp                                               */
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

#include "sdf_shadow_proxy_3d.h"

#include "core/config/project_settings.h"
#include "core/object/class_db.h"

void SDFShadowProxy3D::get_world_shape(Transform3D &r_transform, SDFProxyRegistry::Shape &r_shape, Vector3 &r_size) const {
	Transform3D world = get_global_transform();
	const Vector3 scale = world.basis.get_scale().abs();
	world.basis.orthonormalize();
	r_transform = world;

	// Round shapes cannot be stretched, so they use the mean scale.
	const float uniform_scale = (scale.x + scale.y + scale.z) / 3.0f;
	switch (shape) {
		case SHAPE_BOX: {
			r_shape = SDFProxyRegistry::SHAPE_BOX;
			r_size = box_size * scale * 0.5f;
		} break;
		case SHAPE_SPHERE: {
			r_shape = SDFProxyRegistry::SHAPE_SPHERE;
			r_size = Vector3(radius * uniform_scale, 0, 0);
		} break;
		case SHAPE_CAPSULE: {
			r_shape = SDFProxyRegistry::SHAPE_CAPSULE;
			const float r = radius * uniform_scale;
			r_size = Vector3(r, MAX(height * uniform_scale * 0.5f - r, 0.0f), 0);
		} break;
	}
}

void SDFShadowProxy3D::_register() {
	if (registered) {
		return;
	}
	handle = SDFProxyRegistry::get_singleton()->create_proxy();
	registered = true;
	_update();
}

void SDFShadowProxy3D::_unregister() {
	if (!registered) {
		return;
	}
	SDFProxyRegistry::get_singleton()->free_proxy(handle);
	registered = false;
}

void SDFShadowProxy3D::_update() {
	if (!registered) {
		return;
	}
	Transform3D transform;
	SDFProxyRegistry::Shape registry_shape;
	Vector3 size;
	get_world_shape(transform, registry_shape, size);
	SDFProxyRegistry::get_singleton()->update_proxy(handle, transform, registry_shape, size);
}

void SDFShadowProxy3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			set_notify_transform(true);
			if (enabled && is_visible_in_tree()) {
				_register();
			}
		} break;

		case NOTIFICATION_EXIT_TREE: {
			_unregister();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_inside_tree()) {
				break;
			}
			if (enabled && is_visible_in_tree()) {
				_register();
			} else {
				_unregister();
			}
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			_update();
		} break;
	}
}

void SDFShadowProxy3D::set_shape(Shape p_shape) {
	ERR_FAIL_INDEX(p_shape, 3);
	shape = p_shape;
	_update();
	notify_property_list_changed();
	update_configuration_warnings();
}

void SDFShadowProxy3D::set_box_size(const Vector3 &p_size) {
	box_size = p_size.max(Vector3(0.01f, 0.01f, 0.01f));
	_update();
}

void SDFShadowProxy3D::set_radius(float p_radius) {
	radius = MAX(p_radius, 0.01f);
	_update();
}

void SDFShadowProxy3D::set_height(float p_height) {
	height = MAX(p_height, 0.02f);
	_update();
}

void SDFShadowProxy3D::set_enabled(bool p_enabled) {
	enabled = p_enabled;
	if (!is_inside_tree()) {
		return;
	}
	if (enabled && is_visible_in_tree()) {
		_register();
	} else {
		_unregister();
	}
}

void SDFShadowProxy3D::_validate_property(PropertyInfo &p_property) const {
	if (p_property.name == "box_size" && shape != SHAPE_BOX) {
		p_property.usage = PROPERTY_USAGE_NO_EDITOR;
	} else if (p_property.name == "radius" && shape == SHAPE_BOX) {
		p_property.usage = PROPERTY_USAGE_NO_EDITOR;
	} else if (p_property.name == "height" && shape != SHAPE_CAPSULE) {
		p_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

PackedStringArray SDFShadowProxy3D::get_configuration_warnings() const {
	PackedStringArray warnings = Node3D::get_configuration_warnings();
	if (shape == SHAPE_CAPSULE && height < radius * 2.0f) {
		warnings.push_back(RTR("The height of a capsule is at least twice its radius. A shorter capsule is drawn as a sphere."));
	}
	return warnings;
}

void SDFShadowProxy3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_shape", "shape"), &SDFShadowProxy3D::set_shape);
	ClassDB::bind_method(D_METHOD("get_shape"), &SDFShadowProxy3D::get_shape);
	ClassDB::bind_method(D_METHOD("set_box_size", "size"), &SDFShadowProxy3D::set_box_size);
	ClassDB::bind_method(D_METHOD("get_box_size"), &SDFShadowProxy3D::get_box_size);
	ClassDB::bind_method(D_METHOD("set_radius", "radius"), &SDFShadowProxy3D::set_radius);
	ClassDB::bind_method(D_METHOD("get_radius"), &SDFShadowProxy3D::get_radius);
	ClassDB::bind_method(D_METHOD("set_height", "height"), &SDFShadowProxy3D::set_height);
	ClassDB::bind_method(D_METHOD("get_height"), &SDFShadowProxy3D::get_height);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &SDFShadowProxy3D::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &SDFShadowProxy3D::is_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "shape", PROPERTY_HINT_ENUM, "Box,Sphere,Capsule"), "set_shape", "get_shape");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "box_size", PROPERTY_HINT_NONE, "suffix:m"), "set_box_size", "get_box_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.01,100,0.01,or_greater,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0.02,100,0.01,or_greater,suffix:m"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");

	BIND_ENUM_CONSTANT(SHAPE_BOX);
	BIND_ENUM_CONSTANT(SHAPE_SPHERE);
	BIND_ENUM_CONSTANT(SHAPE_CAPSULE);
}
