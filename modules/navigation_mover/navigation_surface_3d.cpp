/**************************************************************************/
/*  navigation_surface_3d.cpp                                             */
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

#ifndef NAVIGATION_3D_DISABLED

#include "navigation_surface_3d.h"

#include "navigation_agent_types.h"
#include "navigation_areas.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/templates/hashfuncs.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/world_3d.h"
#include "scene/resources/navigation_mesh.h"

void NavigationSurface3D::_apply_map() {
	if (!is_inside_tree() || !is_inside_world()) {
		return;
	}
	// An empty or unknown type gives the default map of the world.
	set_navigation_map(NavigationAgentTypes::get_map(get_world_3d().ptr(), agent_type));
}

bool NavigationSurface3D::apply_agent_type_to_mesh() {
	Ref<NavigationMesh> mesh = get_navigation_mesh();
	NavigationAgentTypes::TypeSettings type;
	if (mesh.is_null() || !NavigationAgentTypes::find_type(agent_type, type)) {
		return false;
	}
	mesh->set_agent_radius(type.radius);
	mesh->set_agent_height(type.height);
	mesh->set_agent_max_climb(type.max_climb);
	mesh->set_agent_max_slope(type.max_slope);
	return true;
}

void NavigationSurface3D::set_agent_type(const String &p_type) {
	if (agent_type == p_type) {
		return;
	}
	agent_type = p_type;
	apply_agent_type_to_mesh();
	_apply_map();
	update_configuration_warnings();
}

String NavigationSurface3D::get_agent_type() const {
	return agent_type;
}

void NavigationSurface3D::set_area(int p_area) {
	ERR_FAIL_COND_MSG(p_area < 0 || p_area > NavigationAreas::AREA_COUNT, "Area number must be between 0 and 32 inclusive.");
	area = p_area;
	apply_area();
}

int NavigationSurface3D::get_area() const {
	return area;
}

void NavigationSurface3D::apply_area() {
	if (area == 0) {
		return;
	}
	set_navigation_layers(1u << (area - 1));
	set_travel_cost(NavigationAreas::get_area_cost(area));
}

void NavigationSurface3D::set_rebake_on_obstacle_change(bool p_enabled) {
	rebake_on_obstacle_change = p_enabled;
	_update_carving();
}

bool NavigationSurface3D::get_rebake_on_obstacle_change() const {
	return rebake_on_obstacle_change;
}

void NavigationSurface3D::set_rebake_delay(real_t p_seconds) {
	rebake_delay = MAX(p_seconds, (real_t)0.0);
}

real_t NavigationSurface3D::get_rebake_delay() const {
	return rebake_delay;
}

void NavigationSurface3D::request_rebake() {
	rebake_requested = true;
	_update_carving();
}

void NavigationSurface3D::_update_carving() {
	const bool active = (rebake_on_obstacle_change || rebake_requested) && is_inside_tree() && !Engine::get_singleton()->is_editor_hint();
	set_physics_process_internal(active);

	SceneTree *tree = get_tree();
	if (!tree) {
		return;
	}
	const Callable mark = callable_mp(this, &NavigationSurface3D::_mark_obstacles_dirty);
	const bool watching = rebake_on_obstacle_change && active;
	if (watching && !tree->is_connected(SNAME("node_added"), mark)) {
		tree->connect(SNAME("node_added"), mark);
		tree->connect(SNAME("node_removed"), mark);
		obstacles_dirty = true;
		obstacle_hash = _hash_obstacles();
	} else if (!watching && tree->is_connected(SNAME("node_added"), mark)) {
		tree->disconnect(SNAME("node_added"), mark);
		tree->disconnect(SNAME("node_removed"), mark);
	}
}

void NavigationSurface3D::_mark_obstacles_dirty(Node *p_node) {
	if (Object::cast_to<NavigationObstacle3D>(p_node)) {
		obstacles_dirty = true;
	}
}

void NavigationSurface3D::_collect_obstacles(Node *p_node, Vector<ObjectID> &r_obstacles) const {
	NavigationObstacle3D *obstacle = Object::cast_to<NavigationObstacle3D>(p_node);
	if (obstacle && obstacle->get_affect_navigation_mesh()) {
		r_obstacles.push_back(obstacle->get_instance_id());
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_obstacles(p_node->get_child(i), r_obstacles);
	}
}

uint32_t NavigationSurface3D::_hash_obstacles() {
	if (obstacles_dirty) {
		obstacles.clear();
		const Ref<NavigationMesh> mesh = get_navigation_mesh();
		const bool whole_tree = mesh.is_valid() && mesh->get_source_geometry_mode() != NavigationMesh::SOURCE_GEOMETRY_ROOT_NODE_CHILDREN;
		Node *start = whole_tree ? static_cast<Node *>(get_tree()->get_root()) : static_cast<Node *>(this);
		_collect_obstacles(start, obstacles);
		obstacles_dirty = false;
	}

	uint32_t hash = hash_murmur3_one_32(obstacles.size());
	for (const ObjectID &id : obstacles) {
		NavigationObstacle3D *obstacle = Object::cast_to<NavigationObstacle3D>(ObjectDB::get_instance(id));
		if (!obstacle || !obstacle->is_inside_tree()) {
			continue;
		}
		const Transform3D transform = obstacle->get_global_transform();
		for (int i = 0; i < 3; i++) {
			hash = hash_murmur3_one_real(transform.basis.rows[i].x, hash);
			hash = hash_murmur3_one_real(transform.basis.rows[i].y, hash);
			hash = hash_murmur3_one_real(transform.basis.rows[i].z, hash);
		}
		hash = hash_murmur3_one_real(transform.origin.x, hash);
		hash = hash_murmur3_one_real(transform.origin.y, hash);
		hash = hash_murmur3_one_real(transform.origin.z, hash);
		hash = hash_murmur3_one_real(obstacle->get_radius(), hash);
		hash = hash_murmur3_one_real(obstacle->get_height(), hash);
		hash = hash_murmur3_one_32(obstacle->get_carve_navigation_mesh() ? 1 : 0, hash);
		for (const Vector3 &vertex : obstacle->get_vertices()) {
			hash = hash_murmur3_one_real(vertex.x, hash);
			hash = hash_murmur3_one_real(vertex.y, hash);
			hash = hash_murmur3_one_real(vertex.z, hash);
		}
	}
	return hash;
}

void NavigationSurface3D::_carving_step(double p_delta) {
	time_since_bake += p_delta;
	if (is_baking() || get_navigation_mesh().is_null()) {
		return;
	}

	bool bake = false;
	if (rebake_on_obstacle_change) {
		const uint32_t hash = _hash_obstacles();
		if (hash != obstacle_hash && time_since_bake >= rebake_delay) {
			obstacle_hash = hash;
			bake = true;
		}
	}
	if (rebake_requested && time_since_bake >= rebake_delay) {
		bake = true;
	}

	if (bake) {
		rebake_requested = false;
		time_since_bake = 0.0;
		bake_navigation_mesh(true);
		_update_carving();
	}
}

void NavigationSurface3D::_validate_property(PropertyInfo &p_property) const {
	if (p_property.name == "agent_type") {
		// Suggest the types of the project settings, but do not forbid other names.
		p_property.hint = PROPERTY_HINT_ENUM_SUGGESTION;
		p_property.hint_string = String(",").join(NavigationAgentTypes::get_type_names());
	}
}

void NavigationSurface3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_POST_ENTER_TREE: {
			_apply_map();
			apply_area();
			_update_carving();
		} break;

		case NOTIFICATION_EXIT_TREE: {
			_update_carving();
		} break;

		case NOTIFICATION_INTERNAL_PHYSICS_PROCESS: {
			_carving_step(get_physics_process_delta_time());
		} break;
	}
}

void NavigationSurface3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_agent_type", "agent_type"), &NavigationSurface3D::set_agent_type);
	ClassDB::bind_method(D_METHOD("get_agent_type"), &NavigationSurface3D::get_agent_type);
	ClassDB::bind_method(D_METHOD("apply_agent_type_to_mesh"), &NavigationSurface3D::apply_agent_type_to_mesh);

	ClassDB::bind_method(D_METHOD("set_area", "area"), &NavigationSurface3D::set_area);
	ClassDB::bind_method(D_METHOD("get_area"), &NavigationSurface3D::get_area);
	ClassDB::bind_method(D_METHOD("apply_area"), &NavigationSurface3D::apply_area);
	ClassDB::bind_method(D_METHOD("set_rebake_on_obstacle_change", "enabled"), &NavigationSurface3D::set_rebake_on_obstacle_change);
	ClassDB::bind_method(D_METHOD("get_rebake_on_obstacle_change"), &NavigationSurface3D::get_rebake_on_obstacle_change);
	ClassDB::bind_method(D_METHOD("set_rebake_delay", "seconds"), &NavigationSurface3D::set_rebake_delay);
	ClassDB::bind_method(D_METHOD("get_rebake_delay"), &NavigationSurface3D::get_rebake_delay);
	ClassDB::bind_method(D_METHOD("request_rebake"), &NavigationSurface3D::request_rebake);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "agent_type", PROPERTY_HINT_ENUM_SUGGESTION, ""), "set_agent_type", "get_agent_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "area", PROPERTY_HINT_RANGE, "0,32,1"), "set_area", "get_area");
	ADD_GROUP("Carving", "rebake_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "rebake_on_obstacle_change"), "set_rebake_on_obstacle_change", "get_rebake_on_obstacle_change");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rebake_delay", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater,suffix:s"), "set_rebake_delay", "get_rebake_delay");
}

#endif // NAVIGATION_3D_DISABLED
