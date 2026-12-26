/**************************************************************************/
/*  world_space_3d.cpp                                                    */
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

#include "world_space_3d.h"

#include "core/object/class_db.h"

HashMap<int, WorldSpace3D::SpaceInfo> WorldSpace3D::registry;

WorldSpace3D::WorldSpace3D() {
	origin_in_parent.instantiate();
}

void WorldSpace3D::set_space_id(int p_id) {
	ERR_FAIL_COND_MSG(p_id == 0, "Space 0 is the main world and cannot be given to a WorldSpace3D.");
	if (is_inside_tree()) {
		_unregister();
	}
	space_id = p_id;
	if (is_inside_tree()) {
		_register();
	}
}

void WorldSpace3D::set_parent_space_id(int p_id) {
	parent_space_id = p_id;
	if (origin_in_parent.is_valid()) {
		origin_in_parent->set_space_id(p_id);
	}
	if (is_inside_tree()) {
		_register();
	}
}

void WorldSpace3D::set_origin_in_parent(const Ref<WorldPosition> &p_origin) {
	origin_in_parent = p_origin.is_valid() ? p_origin : Ref<WorldPosition>(memnew(WorldPosition));
	origin_in_parent->set_space_id(parent_space_id);
	if (is_inside_tree()) {
		_register();
	}
}

void WorldSpace3D::set_unit_scale(double p_scale) {
	ERR_FAIL_COND_MSG(!(p_scale > 0.0), "unit_scale must be greater than 0.");
	unit_scale = p_scale;
	if (is_inside_tree()) {
		_register();
	}
}

void WorldSpace3D::_register() {
	SpaceInfo info;
	info.parent_id = parent_space_id;
	origin_in_parent->get_doubles(info.origin_abs);
	info.scale = unit_scale;
	info.node = get_instance_id();
	registry[space_id] = info;
}

void WorldSpace3D::_unregister() {
	HashMap<int, SpaceInfo>::Iterator it = registry.find(space_id);
	if (it && it->value.node == get_instance_id()) {
		registry.remove(it);
	}
}

void WorldSpace3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			ERR_FAIL_COND_MSG(registry.has(space_id) && registry[space_id].node != get_instance_id() && ObjectDB::get_instance(registry[space_id].node), vformat("Space id %d is already used by another WorldSpace3D.", space_id));
			_register();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			_unregister();
		} break;
	}
}

bool WorldSpace3D::has_space(int p_id) {
	return p_id == 0 || registry.has(p_id);
}

double WorldSpace3D::get_scale_to_parent(int p_id) {
	HashMap<int, SpaceInfo>::ConstIterator it = registry.find(p_id);
	return it ? it->value.scale : 1.0;
}

int WorldSpace3D::get_parent_of(int p_id) {
	HashMap<int, SpaceInfo>::ConstIterator it = registry.find(p_id);
	return it ? it->value.parent_id : 0;
}

void WorldSpace3D::clear_registry() {
	registry.clear();
}

Ref<WorldPosition> WorldSpace3D::convert_position(const Ref<WorldPosition> &p_position, int p_to_space) {
	ERR_FAIL_COND_V(p_position.is_null(), Ref<WorldPosition>());
	const int from = p_position->get_space_id();
	if (from == p_to_space) {
		return p_position->duplicate();
	}
	// Chain of ancestors of both spaces up to the main world (0).
	Vector<int> chain_from;
	Vector<int> chain_to;
	for (int s = from, guard = 0; guard < 64; guard++) {
		chain_from.push_back(s);
		if (s == 0) {
			break;
		}
		ERR_FAIL_COND_V_MSG(!registry.has(s), Ref<WorldPosition>(), vformat("Space %d is not known (no WorldSpace3D in the tree).", s));
		s = registry[s].parent_id;
	}
	for (int s = p_to_space, guard = 0; guard < 64; guard++) {
		chain_to.push_back(s);
		if (s == 0) {
			break;
		}
		ERR_FAIL_COND_V_MSG(!registry.has(s), Ref<WorldPosition>(), vformat("Space %d is not known (no WorldSpace3D in the tree).", s));
		s = registry[s].parent_id;
	}
	double v[3];
	p_position->get_doubles(v);
	// Go up from the source space until the common ancestor: v_parent = origin + v * scale.
	int common = -1;
	int up_to = 0;
	for (int i = 0; i < chain_from.size() && common < 0; i++) {
		for (int j = 0; j < chain_to.size(); j++) {
			if (chain_from[i] == chain_to[j]) {
				common = chain_from[i];
				up_to = i;
				break;
			}
		}
	}
	ERR_FAIL_COND_V(common < 0, Ref<WorldPosition>());
	for (int i = 0; i < up_to; i++) {
		const SpaceInfo &info = registry[chain_from[i]];
		for (int a = 0; a < 3; a++) {
			v[a] = info.origin_abs[a] + v[a] * info.scale;
		}
	}
	// Go down to the target: v_child = (v - origin) / scale.
	int down_from = 0;
	for (int j = 0; j < chain_to.size(); j++) {
		if (chain_to[j] == common) {
			down_from = j;
			break;
		}
	}
	for (int j = down_from - 1; j >= 0; j--) {
		const SpaceInfo &info = registry[chain_to[j]];
		for (int a = 0; a < 3; a++) {
			v[a] = (v[a] - info.origin_abs[a]) / info.scale;
		}
	}
	return WorldPosition::from_doubles(v[0], v[1], v[2], p_to_space);
}

double WorldSpace3D::get_relative_scale(int p_from_space, int p_to_space) {
	// Scale of from relative to the main world, divided by the same for to.
	auto to_main = [](int p_id) {
		double s = 1.0;
		for (int guard = 0; p_id != 0 && guard < 64; guard++) {
			HashMap<int, SpaceInfo>::ConstIterator it = registry.find(p_id);
			ERR_FAIL_COND_V_MSG(!it, 1.0, vformat("Space %d is not known (no WorldSpace3D in the tree).", p_id));
			s *= it->value.scale;
			p_id = it->value.parent_id;
		}
		return s;
	};
	return to_main(p_from_space) / to_main(p_to_space);
}

Vector3 WorldSpace3D::convert_vector(const Vector3 &p_vector, int p_from_space, int p_to_space) {
	return p_vector * (real_t)get_relative_scale(p_from_space, p_to_space);
}

void WorldSpace3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_space_id", "space_id"), &WorldSpace3D::set_space_id);
	ClassDB::bind_method(D_METHOD("get_space_id"), &WorldSpace3D::get_space_id);
	ClassDB::bind_method(D_METHOD("set_parent_space_id", "space_id"), &WorldSpace3D::set_parent_space_id);
	ClassDB::bind_method(D_METHOD("get_parent_space_id"), &WorldSpace3D::get_parent_space_id);
	ClassDB::bind_method(D_METHOD("set_origin_in_parent", "origin"), &WorldSpace3D::set_origin_in_parent);
	ClassDB::bind_method(D_METHOD("get_origin_in_parent"), &WorldSpace3D::get_origin_in_parent);
	ClassDB::bind_method(D_METHOD("set_unit_scale", "scale"), &WorldSpace3D::set_unit_scale);
	ClassDB::bind_method(D_METHOD("get_unit_scale"), &WorldSpace3D::get_unit_scale);

	ClassDB::bind_static_method("WorldSpace3D", D_METHOD("has_space", "space_id"), &WorldSpace3D::has_space);
	ClassDB::bind_static_method("WorldSpace3D", D_METHOD("get_parent_of", "space_id"), &WorldSpace3D::get_parent_of);
	ClassDB::bind_static_method("WorldSpace3D", D_METHOD("get_scale_to_parent", "space_id"), &WorldSpace3D::get_scale_to_parent);
	ClassDB::bind_static_method("WorldSpace3D", D_METHOD("get_relative_scale", "from_space", "to_space"), &WorldSpace3D::get_relative_scale);
	ClassDB::bind_static_method("WorldSpace3D", D_METHOD("convert_position", "position", "to_space"), &WorldSpace3D::convert_position);
	ClassDB::bind_static_method("WorldSpace3D", D_METHOD("convert_vector", "vector", "from_space", "to_space"), &WorldSpace3D::convert_vector);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "space_id", PROPERTY_HINT_RANGE, "1,1000000,1,or_greater"), "set_space_id", "get_space_id");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "parent_space_id", PROPERTY_HINT_RANGE, "0,1000000,1,or_greater"), "set_parent_space_id", "get_parent_space_id");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "origin_in_parent", PROPERTY_HINT_NONE, "WorldPosition", PROPERTY_USAGE_NONE), "set_origin_in_parent", "get_origin_in_parent");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "unit_scale", PROPERTY_HINT_RANGE, "0.000001,1000000000,0.000001,or_greater,exp"), "set_unit_scale", "get_unit_scale");
}
