/**************************************************************************/
/*  world_anchor_3d.cpp                                                   */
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

#include "world_anchor_3d.h"

#include "floating_origin.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "scene/3d/node_3d.h"
#include "scene/main/scene_tree.h"

WorldAnchor3D::WorldAnchor3D() {
	set_physics_process_priority(1000);
}

void WorldAnchor3D::set_mode(Mode p_mode) {
	mode = p_mode;
}

FloatingOrigin *WorldAnchor3D::_find_origin() {
	FloatingOrigin *o = origin_id.is_valid() ? Object::cast_to<FloatingOrigin>(ObjectDB::get_instance(origin_id)) : nullptr;
	if (o && o->is_inside_tree()) {
		return o;
	}
	origin_id = ObjectID();
	if (!origin_path.is_empty()) {
		o = Object::cast_to<FloatingOrigin>(get_node_or_null(origin_path));
	} else if (is_inside_tree()) {
		o = Object::cast_to<FloatingOrigin>(get_tree()->get_first_node_in_group(SNAME("floating_origin")));
	}
	if (o) {
		origin_id = o->get_instance_id();
	}
	return o;
}

Node3D *WorldAnchor3D::_get_object() const {
	return Object::cast_to<Node3D>(get_parent());
}

bool WorldAnchor3D::_is_sending() const {
	if (mode == MODE_SEND) {
		return true;
	}
	if (mode == MODE_RECEIVE) {
		return false;
	}
	return is_multiplayer_authority();
}

void WorldAnchor3D::set_world_position(const Ref<WorldPosition> &p_position) {
	ERR_FAIL_COND(p_position.is_null());
	space_id = p_position->get_space_id();
	cell = p_position->get_cell();
	offset = p_position->get_offset();
}

Ref<WorldPosition> WorldAnchor3D::get_world_position() const {
	return WorldPosition::create(cell, offset, space_id);
}

void WorldAnchor3D::update_from_object() {
	Node3D *obj = _get_object();
	FloatingOrigin *o = _find_origin();
	ERR_FAIL_NULL_MSG(obj, "WorldAnchor3D must be a child of a Node3D.");
	ERR_FAIL_NULL_MSG(o, "WorldAnchor3D found no FloatingOrigin. Add one to the world, or set origin.");
	set_world_position(o->to_world_position(obj->get_global_position()));
}

void WorldAnchor3D::apply_to_object() {
	Node3D *obj = _get_object();
	FloatingOrigin *o = _find_origin();
	ERR_FAIL_NULL_MSG(obj, "WorldAnchor3D must be a child of a Node3D.");
	ERR_FAIL_NULL_MSG(o, "WorldAnchor3D found no FloatingOrigin. Add one to the world, or set origin.");
	if (space_id != o->get_space_id()) {
		// The object is in another space than the one this origin shows. A later stage handles the change of space.
		return;
	}
	obj->set_global_position(o->to_local(get_world_position()));
}

void WorldAnchor3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_physics_process_internal(true);
			}
		} break;
		case NOTIFICATION_INTERNAL_PHYSICS_PROCESS: {
			if (_is_sending()) {
				update_from_object();
			} else {
				apply_to_object();
			}
		} break;
	}
}

void WorldAnchor3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_mode", "mode"), &WorldAnchor3D::set_mode);
	ClassDB::bind_method(D_METHOD("get_mode"), &WorldAnchor3D::get_mode);
	ClassDB::bind_method(D_METHOD("set_origin", "path"), &WorldAnchor3D::set_origin);
	ClassDB::bind_method(D_METHOD("get_origin"), &WorldAnchor3D::get_origin);
	ClassDB::bind_method(D_METHOD("set_space_id", "space_id"), &WorldAnchor3D::set_space_id);
	ClassDB::bind_method(D_METHOD("get_space_id"), &WorldAnchor3D::get_space_id);
	ClassDB::bind_method(D_METHOD("set_cell", "cell"), &WorldAnchor3D::set_cell);
	ClassDB::bind_method(D_METHOD("get_cell"), &WorldAnchor3D::get_cell);
	ClassDB::bind_method(D_METHOD("set_offset", "offset"), &WorldAnchor3D::set_offset);
	ClassDB::bind_method(D_METHOD("get_offset"), &WorldAnchor3D::get_offset);
	ClassDB::bind_method(D_METHOD("set_world_position", "position"), &WorldAnchor3D::set_world_position);
	ClassDB::bind_method(D_METHOD("get_world_position"), &WorldAnchor3D::get_world_position);
	ClassDB::bind_method(D_METHOD("update_from_object"), &WorldAnchor3D::update_from_object);
	ClassDB::bind_method(D_METHOD("apply_to_object"), &WorldAnchor3D::apply_to_object);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "mode", PROPERTY_HINT_ENUM, "Auto,Send,Receive"), "set_mode", "get_mode");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "origin", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "FloatingOrigin"), "set_origin", "get_origin");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "space_id"), "set_space_id", "get_space_id");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3I, "cell"), "set_cell", "get_cell");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "offset"), "set_offset", "get_offset");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "world_position", PROPERTY_HINT_RESOURCE_TYPE, "WorldPosition", PROPERTY_USAGE_NONE), "set_world_position", "get_world_position");

	BIND_ENUM_CONSTANT(MODE_AUTO);
	BIND_ENUM_CONSTANT(MODE_SEND);
	BIND_ENUM_CONSTANT(MODE_RECEIVE);
}
