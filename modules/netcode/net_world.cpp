/**************************************************************************/
/*  net_world.cpp                                                         */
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

#include "net_world.h"

#include "net_predictor.h"

#include "core/object/class_db.h"
#include "scene/main/node.h"
#include "scene/main/scene_tree.h"

namespace NetWorld {

static Variant _call(const Variant &p_object, const StringName &p_method, const Variant &p_arg, bool p_has_arg) {
	Variant obj = p_object;
	Callable::CallError ce;
	const Variant *args[1] = { &p_arg };
	Variant ret;
	obj.callp(p_method, p_has_arg ? args : nullptr, p_has_arg ? 1 : 0, ret, ce);
	return ce.error == Callable::CallError::CALL_OK ? ret : Variant();
}

bool is_world_position(const Variant &p_value) {
	if (p_value.get_type() != Variant::OBJECT) {
		return false;
	}
	Object *obj = p_value;
	return obj && obj->has_method(SNAME("relative_to")) && obj->has_method(SNAME("moved_by"));
}

Node *find_origin(Node *p_from) {
	if (!p_from || !p_from->is_inside_tree() || !ClassDB::class_exists(SNAME("FloatingOrigin"))) {
		return nullptr;
	}
	Node *o = p_from->get_tree()->get_first_node_in_group(SNAME("floating_origin"));
	return o && o->has_method(SNAME("to_world_position")) && o->has_method(SNAME("to_local")) ? o : nullptr;
}

Variant to_world(Node *p_origin, const Vector3 &p_local) {
	if (p_origin) {
		return _call(p_origin, SNAME("to_world_position"), p_local, true);
	}
	if (!ClassDB::class_exists(SNAME("WorldPosition"))) {
		return Variant();
	}
	Variant wp = ClassDB::instantiate(SNAME("WorldPosition"));
	Object *obj = wp;
	if (obj) {
		obj->set(SNAME("offset"), p_local);
	}
	return wp;
}

bool to_local(Node *p_origin, const Variant &p_world, Vector3 &r_local) {
	if (!is_world_position(p_world)) {
		return false;
	}
	if (!p_origin) {
		// No origin: the zero point is the middle of the cell (0, 0, 0).
		return relative_to(p_world, to_world(nullptr, Vector3()), r_local);
	}
	// The origin refuses a position from another space with an error; look first.
	if (p_origin->get(SNAME("space_id")) != Object::cast_to<Object>(p_world)->get(SNAME("space_id"))) {
		return false;
	}
	const Variant v = _call(p_origin, SNAME("to_local"), p_world, true);
	if (v.get_type() != Variant::VECTOR3) {
		return false;
	}
	r_local = v;
	return true;
}

bool relative_to(const Variant &p_a, const Variant &p_b, Vector3 &r_delta) {
	if (!is_world_position(p_a) || !is_world_position(p_b)) {
		return false;
	}
	if (Object::cast_to<Object>(p_a)->get(SNAME("space_id")) != Object::cast_to<Object>(p_b)->get(SNAME("space_id"))) {
		return false;
	}
	const Variant v = _call(p_a, SNAME("relative_to"), p_b, true);
	if (v.get_type() != Variant::VECTOR3) {
		return false;
	}
	r_delta = v;
	return true;
}

Variant moved_by(const Variant &p_world, const Vector3 &p_delta) {
	return is_world_position(p_world) ? _call(p_world, SNAME("moved_by"), p_delta, true) : Variant();
}

Variant duplicate(const Variant &p_world) {
	return is_world_position(p_world) ? _call(p_world, SNAME("duplicate"), Variant(), false) : Variant();
}

Variant cell_center(const Variant &p_world) {
	Variant copy = duplicate(p_world);
	Object *obj = copy;
	if (obj) {
		obj->set(SNAME("offset"), Vector3());
	}
	return copy;
}

Variant exact_position(Node *p_node, const String &p_property) {
	if (!p_node) {
		return Variant();
	}
	for (int i = 0; i < p_node->get_child_count(false); i++) {
		NetPredictor *predictor = Object::cast_to<NetPredictor>(p_node->get_child(i, false));
		if (predictor && predictor->get_target() == p_node) {
			const Variant exact = predictor->get_world_position();
			if (is_world_position(exact)) {
				return exact;
			}
		}
	}
	if (p_property.is_empty()) {
		return Variant();
	}
	bool valid = false;
	const Variant v = p_node->get_indexed(NodePath(String(":") + p_property).get_as_property_path().get_subnames(), &valid);
	if (!valid) {
		return Variant();
	}
	if (is_world_position(v)) {
		return duplicate(v);
	}
	if (v.get_type() == Variant::VECTOR3) {
		return to_world(find_origin(p_node), v);
	}
	return Variant();
}

Variant value_for_property(Node *p_node, const Variant &p_current, const Variant &p_value) {
	if (p_current.get_type() == Variant::VECTOR3 && is_world_position(p_value)) {
		Vector3 local;
		if (to_local(find_origin(p_node), p_value, local)) {
			return local;
		}
		return p_current; // No origin to show it in: leave the node where it is.
	}
	return p_value;
}

} // namespace NetWorld
