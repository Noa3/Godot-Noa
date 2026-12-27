/**************************************************************************/
/*  portal_3d.cpp                                                         */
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

#include "portal_3d.h"

#include "room_culling_3d.h"

#include "core/object/class_db.h"

void Portal3D::_changed() {
	update_gizmos();
	RoomCulling3D::mark_all_dirty(this);
}

void Portal3D::set_size(const Vector2 &p_size) {
	size = p_size.maxf(0.001f);
	_changed();
}

void Portal3D::set_open(bool p_open) {
	if (open == p_open) {
		return;
	}
	open = p_open;
	// Opening or closing a door does not change the rooms, only what can be seen through them.
	RoomCulling3D::mark_portal_state_changed(this);
	update_gizmos();
}

void Portal3D::set_room_a(const NodePath &p_path) {
	room_a_path = p_path;
	_changed();
}

void Portal3D::set_room_b(const NodePath &p_path) {
	room_b_path = p_path;
	_changed();
}

void Portal3D::set_link_margin(real_t p_margin) {
	link_margin = MAX(p_margin, 0.01);
	_changed();
}

void Portal3D::get_global_corners(Vector3 *r_corners) const {
	const Transform3D xform = get_global_transform();
	const Vector2 h = size * 0.5f;
	r_corners[0] = xform.xform(Vector3(-h.x, -h.y, 0));
	r_corners[1] = xform.xform(Vector3(h.x, -h.y, 0));
	r_corners[2] = xform.xform(Vector3(h.x, h.y, 0));
	r_corners[3] = xform.xform(Vector3(-h.x, h.y, 0));
}

Vector3 Portal3D::get_global_normal() const {
	return get_global_transform().basis.get_column(2).normalized();
}

void Portal3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			add_to_group(SNAME("_room_culling_portals"));
			set_notify_transform(true);
			RoomCulling3D::mark_all_dirty(this);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			remove_from_group(SNAME("_room_culling_portals"));
			RoomCulling3D::mark_all_dirty(this);
		} break;
		case NOTIFICATION_TRANSFORM_CHANGED: {
			RoomCulling3D::mark_all_dirty(this);
		} break;
	}
}

void Portal3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_size", "size"), &Portal3D::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &Portal3D::get_size);
	ClassDB::bind_method(D_METHOD("set_open", "open"), &Portal3D::set_open);
	ClassDB::bind_method(D_METHOD("is_open"), &Portal3D::is_open);
	ClassDB::bind_method(D_METHOD("set_room_a", "path"), &Portal3D::set_room_a);
	ClassDB::bind_method(D_METHOD("get_room_a"), &Portal3D::get_room_a);
	ClassDB::bind_method(D_METHOD("set_room_b", "path"), &Portal3D::set_room_b);
	ClassDB::bind_method(D_METHOD("get_room_b"), &Portal3D::get_room_b);
	ClassDB::bind_method(D_METHOD("set_link_margin", "margin"), &Portal3D::set_link_margin);
	ClassDB::bind_method(D_METHOD("get_link_margin"), &Portal3D::get_link_margin);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "size", PROPERTY_HINT_RANGE, "0.01,50,0.01,or_greater,suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "open"), "set_open", "is_open");
	ADD_GROUP("Linked Rooms", "");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "room_a", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Room3D"), "set_room_a", "get_room_a");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "room_b", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Room3D"), "set_room_b", "get_room_b");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "link_margin", PROPERTY_HINT_RANGE, "0.01,5,0.01,or_greater,suffix:m"), "set_link_margin", "get_link_margin");
}

Portal3D::Portal3D() {
}
