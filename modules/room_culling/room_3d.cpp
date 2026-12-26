/**************************************************************************/
/*  room_3d.cpp                                                           */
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

#include "room_3d.h"

#include "room_culling_3d.h"

#include "core/object/class_db.h"
#include "servers/rendering/rendering_server.h"

void Room3D::_changed() {
	update_gizmos();
	RoomCulling3D::mark_all_dirty(this);
}

void Room3D::set_size(const Vector3 &p_size) {
	size = p_size.maxf(0.001f);
	_changed();
}

void Room3D::set_hide_lights(bool p_hide) {
	hide_lights = p_hide;
}

void Room3D::set_cast_shadows_when_hidden(bool p_cast) {
	if (cast_shadows_when_hidden == p_cast) {
		return;
	}
	cast_shadows_when_hidden = p_cast;
	if (culling_hidden) {
		for (const KeyValue<ObjectID, RID> &E : members) {
			RS::get_singleton()->instance_set_cull_hidden(E.value, true, cast_shadows_when_hidden);
		}
	}
}

void Room3D::set_pause_when_hidden(bool p_pause) {
	pause_when_hidden = p_pause;
}

void Room3D::set_never_show_rooms(const TypedArray<NodePath> &p_rooms) {
	never_show_rooms = p_rooms;
	_changed();
}

void Room3D::set_always_show_rooms(const TypedArray<NodePath> &p_rooms) {
	always_show_rooms = p_rooms;
	_changed();
}

bool Room3D::contains_point(const Vector3 &p_global_point) const {
	if (!is_inside_tree()) {
		return false;
	}
	// The box is oriented with the node, scale included.
	const Vector3 local = get_global_transform().affine_inverse().xform(p_global_point);
	const Vector3 half = size * 0.5f;
	return Math::abs(local.x) <= half.x && Math::abs(local.y) <= half.y && Math::abs(local.z) <= half.z;
}

real_t Room3D::get_volume() const {
	const Vector3 scale = get_global_transform().basis.get_scale().abs();
	return size.x * size.y * size.z * scale.x * scale.y * scale.z;
}

void Room3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			add_to_group(SNAME("_room_culling_rooms"));
			set_notify_transform(true);
			RoomCulling3D::mark_all_dirty(this);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			remove_from_group(SNAME("_room_culling_rooms"));
			RoomCulling3D::mark_all_dirty(this);
		} break;
		case NOTIFICATION_TRANSFORM_CHANGED: {
			RoomCulling3D::mark_all_dirty(this);
		} break;
	}
}

void Room3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_size", "size"), &Room3D::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &Room3D::get_size);
	ClassDB::bind_method(D_METHOD("set_hide_lights", "hide"), &Room3D::set_hide_lights);
	ClassDB::bind_method(D_METHOD("get_hide_lights"), &Room3D::get_hide_lights);
	ClassDB::bind_method(D_METHOD("set_cast_shadows_when_hidden", "cast"), &Room3D::set_cast_shadows_when_hidden);
	ClassDB::bind_method(D_METHOD("get_cast_shadows_when_hidden"), &Room3D::get_cast_shadows_when_hidden);
	ClassDB::bind_method(D_METHOD("set_pause_when_hidden", "pause"), &Room3D::set_pause_when_hidden);
	ClassDB::bind_method(D_METHOD("get_pause_when_hidden"), &Room3D::get_pause_when_hidden);
	ClassDB::bind_method(D_METHOD("set_never_show_rooms", "rooms"), &Room3D::set_never_show_rooms);
	ClassDB::bind_method(D_METHOD("get_never_show_rooms"), &Room3D::get_never_show_rooms);
	ClassDB::bind_method(D_METHOD("set_always_show_rooms", "rooms"), &Room3D::set_always_show_rooms);
	ClassDB::bind_method(D_METHOD("get_always_show_rooms"), &Room3D::get_always_show_rooms);

	ClassDB::bind_method(D_METHOD("contains_point", "global_point"), &Room3D::contains_point);
	ClassDB::bind_method(D_METHOD("is_culling_visible"), &Room3D::is_culling_visible);
	ClassDB::bind_method(D_METHOD("get_member_count"), &Room3D::get_member_count);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_RANGE, "0.01,100,0.01,or_greater,suffix:m"), "set_size", "get_size");
	ADD_GROUP("Culling", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hide_lights"), "set_hide_lights", "get_hide_lights");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cast_shadows_when_hidden"), "set_cast_shadows_when_hidden", "get_cast_shadows_when_hidden");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pause_when_hidden"), "set_pause_when_hidden", "get_pause_when_hidden");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "never_show_rooms", PROPERTY_HINT_TYPE_STRING, vformat("%d/%d:%s", Variant::NODE_PATH, PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Room3D")), "set_never_show_rooms", "get_never_show_rooms");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "always_show_rooms", PROPERTY_HINT_TYPE_STRING, vformat("%d/%d:%s", Variant::NODE_PATH, PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Room3D")), "set_always_show_rooms", "get_always_show_rooms");

	ADD_SIGNAL(MethodInfo("culling_visibility_changed", PropertyInfo(Variant::BOOL, "visible")));
}

Room3D::Room3D() {
}
