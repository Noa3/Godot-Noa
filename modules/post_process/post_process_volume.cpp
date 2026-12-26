/**************************************************************************/
/*  post_process_volume.cpp                                               */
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

#include "post_process_volume.h"

#include "post_process.h"

#include "core/object/class_db.h"

void PostProcessVolume3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_global", "global"), &PostProcessVolume3D::set_global);
	ClassDB::bind_method(D_METHOD("is_global"), &PostProcessVolume3D::is_global);
	ClassDB::bind_method(D_METHOD("set_size", "size"), &PostProcessVolume3D::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &PostProcessVolume3D::get_size);
	ClassDB::bind_method(D_METHOD("set_blend_distance", "distance"), &PostProcessVolume3D::set_blend_distance);
	ClassDB::bind_method(D_METHOD("get_blend_distance"), &PostProcessVolume3D::get_blend_distance);
	ClassDB::bind_method(D_METHOD("set_priority", "priority"), &PostProcessVolume3D::set_priority);
	ClassDB::bind_method(D_METHOD("get_priority"), &PostProcessVolume3D::get_priority);
	ClassDB::bind_method(D_METHOD("set_weight", "weight"), &PostProcessVolume3D::set_weight);
	ClassDB::bind_method(D_METHOD("get_weight"), &PostProcessVolume3D::get_weight);
	ClassDB::bind_method(D_METHOD("set_profile", "profile"), &PostProcessVolume3D::set_profile);
	ClassDB::bind_method(D_METHOD("get_profile"), &PostProcessVolume3D::get_profile);
	ClassDB::bind_method(D_METHOD("get_influence_at", "point"), &PostProcessVolume3D::get_influence_at);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "global"), "set_global", "is_global");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blend_distance", PROPERTY_HINT_RANGE, "0,100,0.01,or_greater,suffix:m"), "set_blend_distance", "get_blend_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "priority", PROPERTY_HINT_RANGE, "-100,100,0.1,or_less,or_greater"), "set_priority", "get_priority");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "weight", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_weight", "get_weight");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "profile", PROPERTY_HINT_RESOURCE_TYPE, "PostProcessProfile"), "set_profile", "get_profile");
}

void PostProcessVolume3D::_validate_property(PropertyInfo &p_property) const {
	if (global && (p_property.name == "size" || p_property.name == "blend_distance")) {
		p_property.usage = PROPERTY_USAGE_STORAGE;
	}
}

void PostProcessVolume3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			PostProcess::register_volume(this);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			PostProcess::unregister_volume(this);
		} break;
	}
}

void PostProcessVolume3D::set_global(bool p_global) {
	global = p_global;
	notify_property_list_changed();
	update_gizmos();
}

bool PostProcessVolume3D::is_global() const {
	return global;
}

void PostProcessVolume3D::set_size(const Vector3 &p_size) {
	size = p_size.max(Vector3());
	update_gizmos();
}

Vector3 PostProcessVolume3D::get_size() const {
	return size;
}

void PostProcessVolume3D::set_blend_distance(float p_distance) {
	blend_distance = MAX(p_distance, 0.0f);
	update_gizmos();
}

float PostProcessVolume3D::get_blend_distance() const {
	return blend_distance;
}

void PostProcessVolume3D::set_priority(float p_priority) {
	priority = p_priority;
}

float PostProcessVolume3D::get_priority() const {
	return priority;
}

void PostProcessVolume3D::set_weight(float p_weight) {
	weight = CLAMP(p_weight, 0.0f, 1.0f);
}

float PostProcessVolume3D::get_weight() const {
	return weight;
}

void PostProcessVolume3D::set_profile(const Ref<PostProcessProfile> &p_profile) {
	profile = p_profile;
}

Ref<PostProcessProfile> PostProcessVolume3D::get_profile() const {
	return profile;
}

float PostProcessVolume3D::get_influence_at(const Vector3 &p_point) const {
	if (global) {
		return weight;
	}
	ERR_FAIL_COND_V(!is_inside_tree(), 0.0f);

	// The volume is a box in its own space. Its scale is ignored: size and blend distance are in meters.
	Transform3D xform = get_global_transform();
	xform.orthonormalize();
	const Vector3 local = xform.affine_inverse().xform(p_point);
	const Vector3 outside = local.abs() - size * 0.5f;
	const float distance = outside.max(Vector3()).length();
	if (distance <= 0.0f) {
		return weight;
	}
	if (blend_distance <= 0.0f) {
		return 0.0f;
	}
	return weight * CLAMP(1.0f - distance / blend_distance, 0.0f, 1.0f);
}
