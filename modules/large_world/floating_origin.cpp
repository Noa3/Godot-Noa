/**************************************************************************/
/*  floating_origin.cpp                                                   */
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

#include "floating_origin.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/cpu_particles_3d.h"
#include "scene/3d/gpu_particles_3d.h"
#include "scene/3d/node_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "servers/rendering/rendering_server.h"

FloatingOrigin::FloatingOrigin() {
	// Run after the nodes that move the player, so the check sees where the player ended up this tick.
	set_physics_process_priority(1000);
	shift_threshold = WorldPosition::get_cell_size();
}

void FloatingOrigin::set_enabled(bool p_enabled) {
	enabled = p_enabled;
	if (is_inside_tree() && !Engine::get_singleton()->is_editor_hint()) {
		set_physics_process_internal(enabled);
	}
}

void FloatingOrigin::set_shift_threshold(double p_threshold) {
	// Below half a cell the world would be moved back and forth.
	shift_threshold = MAX(p_threshold, WorldPosition::get_cell_size() * 0.5);
}

void FloatingOrigin::set_shader_parameter(const StringName &p_name) {
	shader_parameter = p_name;
	_update_shader_parameter();
}

void FloatingOrigin::set_shader_wrap_size(double p_size) {
	shader_wrap_size = MAX(p_size, 1.0);
	_update_shader_parameter();
}

void FloatingOrigin::set_origin_cell(const Vector3i &p_cell) {
	origin_cell = p_cell;
	_update_shader_parameter();
}

Ref<WorldPosition> FloatingOrigin::get_origin_position() const {
	return WorldPosition::create(origin_cell, Vector3(), space_id);
}

Ref<WorldPosition> FloatingOrigin::to_world_position(const Vector3 &p_local) const {
	return WorldPosition::from_local(p_local, origin_cell, space_id);
}

Vector3 FloatingOrigin::to_local(const Ref<WorldPosition> &p_position) const {
	ERR_FAIL_COND_V(p_position.is_null(), Vector3());
	ERR_FAIL_COND_V_MSG(p_position->get_space_id() != space_id, Vector3(), vformat("The position is in space %d, this origin is in space %d.", p_position->get_space_id(), space_id));
	return p_position->to_local(origin_cell);
}

Vector3 FloatingOrigin::get_shift_for_cells(const Vector3i &p_cells) const {
	const real_t cs = (real_t)WorldPosition::get_cell_size();
	return Vector3(p_cells) * cs;
}

Node *FloatingOrigin::_get_world_root() const {
	if (!world_root_path.is_empty()) {
		return get_node_or_null(world_root_path);
	}
	return get_parent();
}

Node3D *FloatingOrigin::_get_target() const {
	if (!target_path.is_empty()) {
		return Object::cast_to<Node3D>(get_node_or_null(target_path));
	}
	Viewport *vp = get_viewport();
	return vp ? Object::cast_to<Node3D>(vp->get_camera_3d()) : nullptr;
}

void FloatingOrigin::_collect_roots(Node *p_node, bool p_under_root, LocalVector<Node3D *> &r_roots) const {
	Node3D *n3 = Object::cast_to<Node3D>(p_node);
	bool under = p_under_root;
	if (n3) {
		if (ignore_group != StringName() && n3->is_in_group(ignore_group)) {
			return; // The whole subtree stays where it is.
		}
		// A node that is not top level moves with its parent. A top level node does not, so it needs its own shift.
		if (!under || n3->is_set_as_top_level()) {
			r_roots.push_back(n3);
		}
		under = true;
	}
	for (int i = 0; i < p_node->get_child_count(false); i++) {
		Node *c = p_node->get_child(i, false);
		if (c == this) {
			continue;
		}
		_collect_roots(c, under, r_roots);
	}
}

void FloatingOrigin::_fix_after_shift(Node *p_node, const Vector3 &p_shift) const {
	// Nodes that keep a world position of their own have to be told, the rest moved with their parents.
	if (GPUParticles3D *gp = Object::cast_to<GPUParticles3D>(p_node)) {
		gp->apply_world_shift(-p_shift);
	} else if (CPUParticles3D *cp = Object::cast_to<CPUParticles3D>(p_node)) {
		cp->apply_world_shift(-p_shift);
	} else if (p_node->is_class("NavigationAgent3D")) {
		if (!bool(p_node->call("is_navigation_finished"))) {
			p_node->set("target_position", Vector3(p_node->get("target_position")) - p_shift);
		}
	} else if (!SceneTree::is_fti_enabled() && (p_node->is_class("Camera3D") || p_node->is_class("AudioStreamPlayer3D"))) {
		// The jump must not count as speed for the Doppler effect.
		p_node->notification(Node::NOTIFICATION_RESET_PHYSICS_INTERPOLATION);
	}
	for (int i = 0; i < p_node->get_child_count(false); i++) {
		_fix_after_shift(p_node->get_child(i, false), p_shift);
	}
}

void FloatingOrigin::shift_by_cells(const Vector3i &p_cells) {
	if (p_cells == Vector3i()) {
		return;
	}
	Node *root = _get_world_root();
	ERR_FAIL_NULL_MSG(root, "FloatingOrigin has no world root: put it below the node that holds the world, or set world_root.");

	const Vector3 shift = get_shift_for_cells(p_cells);
	// The root itself stays where it is, so nodes in the ignore group below it really stay.
	LocalVector<Node3D *> roots;
	for (int i = 0; i < root->get_child_count(false); i++) {
		Node *c = root->get_child(i, false);
		if (c != this) {
			_collect_roots(c, false, roots);
		}
	}
	for (Node3D *n : roots) {
		Transform3D t = n->get_global_transform();
		t.origin -= shift;
		n->set_global_transform(t);
	}
	origin_cell += p_cells;
	for (Node3D *n : roots) {
		if (SceneTree::is_fti_enabled()) {
			n->reset_physics_interpolation();
		}
		_fix_after_shift(n, shift);
	}
	_update_shader_parameter();
	// Nodes that remember world positions (trails, tracks, scripts) join this group and get the same vector
	// as the signal, wherever they are in the tree (the ignore group included).
	if (is_inside_tree()) {
		get_tree()->call_group(SNAME("floating_origin_listener"), SNAME("apply_world_shift"), -shift);
	}
	emit_signal(SNAME("origin_shifted"), -shift, p_cells);
}

bool FloatingOrigin::recenter() {
	Node3D *target = _get_target();
	if (!target || !target->is_inside_tree()) {
		return false;
	}
	Node *root = _get_world_root();
	if (!root || !(root == target || root->is_ancestor_of(target))) {
		WARN_PRINT_ONCE("FloatingOrigin: the target is not below the world root, so moving the world would not bring it closer to the origin. The origin is not shifted.");
		return false;
	}
	const Vector3 p = target->get_global_position();
	const double cs = WorldPosition::get_cell_size();
	Vector3i cells;
	for (int i = 0; i < 3; i++) {
		if (i == 1 && !shift_vertical) {
			continue;
		}
		if (Math::abs((double)p[i]) > shift_threshold) {
			cells[i] = (int32_t)Math::round((double)p[i] / cs);
		}
	}
	if (cells == Vector3i()) {
		return false;
	}
	shift_by_cells(cells);
	return true;
}

void FloatingOrigin::_update_shader_parameter() {
	if (shader_parameter == StringName() || !RenderingServer::get_singleton()) {
		return;
	}
	const double cs = WorldPosition::get_cell_size();
	Vector3 v;
	for (int i = 0; i < 3; i++) {
		v[i] = (real_t)Math::fposmod((double)origin_cell[i] * cs, shader_wrap_size);
	}
	RenderingServer *rs = RenderingServer::get_singleton();
	// The parameter is either declared in the project's shader globals or created here, once. (The type lookup of the
	// rendering server is for the editor only and must not be used while the game runs.)
	static HashSet<StringName> created;
	const bool declared = ProjectSettings::get_singleton()->has_setting("shader_globals/" + String(shader_parameter));
	if (declared || created.has(shader_parameter)) {
		rs->global_shader_parameter_set(shader_parameter, v);
	} else {
		rs->global_shader_parameter_add(shader_parameter, RSE::GLOBAL_VAR_TYPE_VEC3, v);
		created.insert(shader_parameter);
	}
}

void FloatingOrigin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			_update_shader_parameter();
		} break;
		case NOTIFICATION_ENTER_TREE: {
			add_to_group(SNAME("floating_origin")); // So that a WorldAnchor3D finds it.
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_physics_process_internal(enabled);
			}
		} break;
		case NOTIFICATION_INTERNAL_PHYSICS_PROCESS: {
			recenter();
		} break;
	}
}

void FloatingOrigin::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &FloatingOrigin::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &FloatingOrigin::is_enabled);
	ClassDB::bind_method(D_METHOD("set_target", "path"), &FloatingOrigin::set_target);
	ClassDB::bind_method(D_METHOD("get_target"), &FloatingOrigin::get_target);
	ClassDB::bind_method(D_METHOD("set_world_root", "path"), &FloatingOrigin::set_world_root);
	ClassDB::bind_method(D_METHOD("get_world_root"), &FloatingOrigin::get_world_root);
	ClassDB::bind_method(D_METHOD("set_shift_threshold", "threshold"), &FloatingOrigin::set_shift_threshold);
	ClassDB::bind_method(D_METHOD("get_shift_threshold"), &FloatingOrigin::get_shift_threshold);
	ClassDB::bind_method(D_METHOD("set_shift_vertical", "enabled"), &FloatingOrigin::set_shift_vertical);
	ClassDB::bind_method(D_METHOD("is_shift_vertical"), &FloatingOrigin::is_shift_vertical);
	ClassDB::bind_method(D_METHOD("set_ignore_group", "group"), &FloatingOrigin::set_ignore_group);
	ClassDB::bind_method(D_METHOD("get_ignore_group"), &FloatingOrigin::get_ignore_group);
	ClassDB::bind_method(D_METHOD("set_shader_parameter", "name"), &FloatingOrigin::set_shader_parameter);
	ClassDB::bind_method(D_METHOD("get_shader_parameter"), &FloatingOrigin::get_shader_parameter);
	ClassDB::bind_method(D_METHOD("set_shader_wrap_size", "size"), &FloatingOrigin::set_shader_wrap_size);
	ClassDB::bind_method(D_METHOD("get_shader_wrap_size"), &FloatingOrigin::get_shader_wrap_size);
	ClassDB::bind_method(D_METHOD("set_space_id", "space_id"), &FloatingOrigin::set_space_id);
	ClassDB::bind_method(D_METHOD("get_space_id"), &FloatingOrigin::get_space_id);
	ClassDB::bind_method(D_METHOD("set_origin_cell", "cell"), &FloatingOrigin::set_origin_cell);
	ClassDB::bind_method(D_METHOD("get_origin_cell"), &FloatingOrigin::get_origin_cell);

	ClassDB::bind_method(D_METHOD("get_origin_position"), &FloatingOrigin::get_origin_position);
	ClassDB::bind_method(D_METHOD("to_world_position", "local"), &FloatingOrigin::to_world_position);
	ClassDB::bind_method(D_METHOD("to_local", "position"), &FloatingOrigin::to_local);
	ClassDB::bind_method(D_METHOD("shift_by_cells", "cells"), &FloatingOrigin::shift_by_cells);
	ClassDB::bind_method(D_METHOD("recenter"), &FloatingOrigin::recenter);
	ClassDB::bind_method(D_METHOD("get_shift_for_cells", "cells"), &FloatingOrigin::get_shift_for_cells);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "target", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node3D"), "set_target", "get_target");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "world_root", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_world_root", "get_world_root");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shift_threshold", PROPERTY_HINT_RANGE, "1,1000000,1,or_greater,suffix:m"), "set_shift_threshold", "get_shift_threshold");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "shift_vertical"), "set_shift_vertical", "is_shift_vertical");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "ignore_group"), "set_ignore_group", "get_ignore_group");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "shader_parameter"), "set_shader_parameter", "get_shader_parameter");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shader_wrap_size", PROPERTY_HINT_RANGE, "1,1000000,1,or_greater,suffix:m"), "set_shader_wrap_size", "get_shader_wrap_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "space_id"), "set_space_id", "get_space_id");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3I, "origin_cell"), "set_origin_cell", "get_origin_cell");

	ADD_SIGNAL(MethodInfo("origin_shifted", PropertyInfo(Variant::VECTOR3, "shift"), PropertyInfo(Variant::VECTOR3I, "cells")));
}
