/**************************************************************************/
/*  physics_debugger.cpp                                                  */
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

#include "physics_debugger.h"

#ifdef DEBUG_ENABLED

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "main/performance.h"
#include "scene/2d/physics/area_2d.h"
#include "scene/2d/physics/character_body_2d.h"
#include "scene/2d/physics/collision_object_2d.h"
#include "scene/2d/physics/collision_shape_2d.h"
#include "scene/2d/physics/rigid_body_2d.h"
#include "scene/2d/physics/static_body_2d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/physics/area_3d.h"
#include "scene/3d/physics/character_body_3d.h"
#include "scene/3d/physics/collision_object_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/3d/physics/rigid_body_3d.h"
#include "scene/3d/physics/static_body_3d.h"
#include "scene/gui/label.h"
#include "scene/main/canvas_layer.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "scene/resources/2d/shape_2d.h"
#include "scene/resources/3d/world_3d.h"
#include "scene/resources/immediate_mesh.h"
#include "scene/resources/material.h"
#include "servers/rendering/rendering_server.h"

namespace {

constexpr int MAX_VELOCITY_LINES = 4000;
// A body moving farther than this fraction of its smallest shape extent in one physics step can tunnel.
constexpr real_t TUNNEL_FRACTION = 0.5;
// Beyond this distance from the origin single precision floats get visibly coarse.
constexpr real_t FAR_DISTANCE = 8192.0;
constexpr int MAX_LISTED = 4;

String _describe_node(const Node *p_node) {
	return p_node->is_inside_tree() ? String(p_node->get_path()) : String(p_node->get_name());
}

} //namespace

Color PhysicsDebugger::_category_color(int p_category) {
	switch (p_category) {
		case CATEGORY_STATIC:
			return Color(0.25, 0.5, 1.0);
		case CATEGORY_KINEMATIC:
			return Color(0.2, 0.9, 0.9);
		case CATEGORY_AWAKE:
			return Color(0.3, 1.0, 0.3);
		case CATEGORY_SLEEPING:
			return Color(0.6, 0.6, 0.6);
		case CATEGORY_CHARACTER:
			return Color(1.0, 0.4, 0.9);
		case CATEGORY_TRIGGER:
			return Color(1.0, 0.85, 0.2);
		default:
			return Color(1, 1, 1);
	}
}

String PhysicsDebugger::_category_name(int p_category) {
	switch (p_category) {
		case CATEGORY_STATIC:
			return "static";
		case CATEGORY_KINEMATIC:
			return "kinematic";
		case CATEGORY_AWAKE:
			return "awake";
		case CATEGORY_SLEEPING:
			return "sleeping";
		case CATEGORY_CHARACTER:
			return "character";
		case CATEGORY_TRIGGER:
			return "trigger";
		default:
			return String();
	}
}

int PhysicsDebugger::_category_3d(const CollisionObject3D *p_body) const {
	if (Object::cast_to<Area3D>(p_body)) {
		return CATEGORY_TRIGGER;
	}
	if (Object::cast_to<CharacterBody3D>(p_body)) {
		return CATEGORY_CHARACTER;
	}
	if (const RigidBody3D *rigid = Object::cast_to<RigidBody3D>(p_body)) {
		if (rigid->is_freeze_enabled()) {
			return CATEGORY_KINEMATIC;
		}
		return rigid->is_sleeping() ? CATEGORY_SLEEPING : CATEGORY_AWAKE;
	}
	if (Object::cast_to<StaticBody3D>(p_body)) {
		// An AnimatableBody3D is a StaticBody3D that moves.
		return p_body->get_class() == "StaticBody3D" ? CATEGORY_STATIC : CATEGORY_KINEMATIC;
	}
	return CATEGORY_AWAKE;
}

int PhysicsDebugger::_category_2d(const CollisionObject2D *p_body) const {
	if (Object::cast_to<Area2D>(p_body)) {
		return CATEGORY_TRIGGER;
	}
	if (Object::cast_to<CharacterBody2D>(p_body)) {
		return CATEGORY_CHARACTER;
	}
	if (const RigidBody2D *rigid = Object::cast_to<RigidBody2D>(p_body)) {
		if (rigid->is_freeze_enabled()) {
			return CATEGORY_KINEMATIC;
		}
		return rigid->is_sleeping() ? CATEGORY_SLEEPING : CATEGORY_AWAKE;
	}
	if (Object::cast_to<StaticBody2D>(p_body)) {
		return p_body->get_class() == "StaticBody2D" ? CATEGORY_STATIC : CATEGORY_KINEMATIC;
	}
	return CATEGORY_AWAKE;
}

void PhysicsDebugger::_track_subtree(Node *p_node) {
	_on_node_added(p_node);
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_track_subtree(p_node->get_child(i));
	}
}

void PhysicsDebugger::_on_node_added(Node *p_node) {
	if (Object::cast_to<CollisionObject3D>(p_node)) {
		bodies_3d.insert(p_node->get_instance_id());
	} else if (Object::cast_to<CollisionObject2D>(p_node)) {
		bodies_2d.insert(p_node->get_instance_id());
	}
}

void PhysicsDebugger::_on_node_removed(Node *p_node) {
	bodies_3d.erase(p_node->get_instance_id());
	bodies_2d.erase(p_node->get_instance_id());
}

void PhysicsDebugger::_start() {
	if (tracking || !is_inside_tree()) {
		return;
	}
	tracking = true;
	SceneTree *tree = get_tree();
	tree->connect("node_added", callable_mp(this, &PhysicsDebugger::_on_node_added));
	tree->connect("node_removed", callable_mp(this, &PhysicsDebugger::_on_node_removed));
	_track_subtree(tree->get_root());

	for (int i = 0; i < CATEGORY_MAX; i++) {
		Color color = _category_color(i);
		color.a = i == CATEGORY_TRIGGER ? 0.3 : 0.5;
		Ref<StandardMaterial3D> material;
		material.instantiate();
		material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
		material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
		material->set_flag(BaseMaterial3D::FLAG_DISABLE_DEPTH_TEST, true);
		material->set_albedo(color);
		materials[i] = material;
	}

	velocity_mesh.instantiate();
	velocity_instance = memnew(MeshInstance3D);
	velocity_instance->set_mesh(velocity_mesh);
	velocity_instance->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	Ref<StandardMaterial3D> line_material;
	line_material.instantiate();
	line_material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	line_material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	line_material->set_flag(BaseMaterial3D::FLAG_DISABLE_DEPTH_TEST, true);
	velocity_instance->set_material_override(line_material);
	velocity_instance->set_extra_cull_margin(16384);
	add_child(velocity_instance, false, INTERNAL_MODE_FRONT);

	canvas_2d = memnew(PhysicsDebuggerCanvas2D);
	canvas_2d->set_debugger(this);
	canvas_2d->set_z_index(RSE::CANVAS_ITEM_Z_MAX);
	add_child(canvas_2d, false, INTERNAL_MODE_FRONT);

	hud_layer = memnew(CanvasLayer);
	hud_layer->set_layer(128);
	hud = memnew(Label);
	hud->set_position(Point2(8, 8));
	hud->add_theme_color_override("font_color", Color(1, 1, 1));
	hud->add_theme_color_override("font_outline_color", Color(0, 0, 0));
	hud->add_theme_constant_override("outline_size", 4);
	hud_layer->add_child(hud);
	add_child(hud_layer, false, INTERNAL_MODE_FRONT);
	warning_timer = 1.0; // Compute the warnings at the first update.
}

void PhysicsDebugger::_stop() {
	if (!tracking) {
		return;
	}
	tracking = false;
	if (is_inside_tree()) {
		SceneTree *tree = get_tree();
		tree->disconnect("node_added", callable_mp(this, &PhysicsDebugger::_on_node_added));
		tree->disconnect("node_removed", callable_mp(this, &PhysicsDebugger::_on_node_removed));
	}
	bodies_3d.clear();
	bodies_2d.clear();
	Vector<ObjectID> ids;
	for (const KeyValue<ObjectID, ShapeInstance3D> &kv : instances_3d) {
		ids.push_back(kv.key);
	}
	for (const ObjectID &id : ids) {
		_free_instance(id);
	}
	warnings.clear();
	for (Node *node : { (Node *)velocity_instance, (Node *)canvas_2d, (Node *)hud_layer }) {
		if (node) {
			remove_child(node);
			memdelete(node);
		}
	}
	velocity_instance = nullptr;
	canvas_2d = nullptr;
	hud_layer = nullptr;
	hud = nullptr;
	velocity_mesh.unref();
	for (int i = 0; i < CATEGORY_MAX; i++) {
		materials[i].unref();
	}
}

void PhysicsDebugger::_free_instance(const ObjectID &p_id) {
	HashMap<ObjectID, ShapeInstance3D>::Iterator it = instances_3d.find(p_id);
	if (it == instances_3d.end()) {
		return;
	}
	if (it->value.instance.is_valid()) {
		RenderingServer::get_singleton()->free_rid(it->value.instance);
	}
	instances_3d.remove(it);
}

void PhysicsDebugger::_update_3d() {
	RenderingServer *rs = RenderingServer::get_singleton();
	RID scenario;
	if (Viewport *viewport = get_viewport()) {
		Ref<World3D> world = viewport->find_world_3d();
		if (world.is_valid()) {
			scenario = world->get_scenario();
		}
	}

	HashSet<ObjectID> alive;
	int lines = 0;
	if (show_velocities) {
		velocity_mesh->clear_surfaces();
		velocity_mesh->surface_begin(Mesh::PRIMITIVE_LINES);
	}

	for (const ObjectID &body_id : bodies_3d) {
		CollisionObject3D *body = ObjectDB::get_instance<CollisionObject3D>(body_id);
		if (!body || !body->is_inside_tree()) {
			continue;
		}
		const int category = _category_3d(body);

		if (show_shapes && scenario.is_valid()) {
			List<uint32_t> owners;
			body->get_shape_owners(&owners);
			for (const uint32_t owner_id : owners) {
				CollisionShape3D *shape_node = Object::cast_to<CollisionShape3D>(body->shape_owner_get_owner(owner_id));
				if (!shape_node) {
					continue;
				}
				Ref<Shape3D> shape = shape_node->get_shape();
				if (shape.is_null() || shape_node->is_disabled()) {
					continue;
				}
				const ObjectID node_id = shape_node->get_instance_id();
				alive.insert(node_id);
				HashMap<ObjectID, ShapeInstance3D>::Iterator it = instances_3d.find(node_id);
				if (it != instances_3d.end() && it->value.shape_id != shape->get_instance_id()) {
					_free_instance(node_id);
					it = instances_3d.end();
				}
				if (it == instances_3d.end()) {
					ShapeInstance3D entry;
					entry.mesh = shape->get_debug_mesh();
					if (entry.mesh.is_null()) {
						continue;
					}
					entry.instance = rs->instance_create2(entry.mesh->get_rid(), scenario);
					entry.body = body_id;
					entry.shape_id = shape->get_instance_id();
					it = instances_3d.insert(node_id, entry);
				}
				if (it->value.category != category) {
					it->value.category = category;
					rs->instance_geometry_set_material_override(it->value.instance, materials[category]->get_rid());
				}
				rs->instance_set_transform(it->value.instance, shape_node->get_global_transform());
			}
		}

		if (show_velocities && category == CATEGORY_AWAKE && lines < MAX_VELOCITY_LINES) {
			if (const RigidBody3D *rigid = Object::cast_to<RigidBody3D>(body)) {
				const Vector3 from = rigid->get_global_position();
				const Vector3 to = from + rigid->get_linear_velocity() * velocity_scale;
				const Color color = _category_color(CATEGORY_AWAKE).lerp(Color(1, 1, 1), 0.4);
				velocity_mesh->surface_set_color(color);
				velocity_mesh->surface_add_vertex(from);
				velocity_mesh->surface_set_color(color);
				velocity_mesh->surface_add_vertex(to);
				lines++;
			}
		}
	}

	if (show_velocities) {
		if (lines == 0) {
			// A surface without vertices is an error; draw a degenerate line.
			velocity_mesh->surface_add_vertex(Vector3());
			velocity_mesh->surface_add_vertex(Vector3());
		}
		velocity_mesh->surface_end();
	} else {
		velocity_mesh->clear_surfaces();
	}

	// Free the instances of shapes that are gone, disabled or no longer shown.
	Vector<ObjectID> stale;
	for (const KeyValue<ObjectID, ShapeInstance3D> &kv : instances_3d) {
		if (!alive.has(kv.key)) {
			stale.push_back(kv.key);
		}
	}
	for (const ObjectID &id : stale) {
		_free_instance(id);
	}
}

void PhysicsDebugger::draw_2d(PhysicsDebuggerCanvas2D *p_canvas) {
	if (!tracking) {
		return;
	}
	int lines = 0;
	for (const ObjectID &body_id : bodies_2d) {
		CollisionObject2D *body = ObjectDB::get_instance<CollisionObject2D>(body_id);
		if (!body || !body->is_inside_tree()) {
			continue;
		}
		const int category = _category_2d(body);
		Color color = _category_color(category);

		if (show_shapes) {
			color.a = category == CATEGORY_TRIGGER ? 0.25 : 0.4;
			List<uint32_t> owners;
			body->get_shape_owners(&owners);
			for (const uint32_t owner_id : owners) {
				CollisionShape2D *shape_node = Object::cast_to<CollisionShape2D>(body->shape_owner_get_owner(owner_id));
				if (!shape_node || shape_node->is_disabled()) {
					continue;
				}
				Ref<Shape2D> shape = shape_node->get_shape();
				if (shape.is_null()) {
					continue;
				}
				p_canvas->draw_set_transform_matrix(shape_node->get_global_transform());
				shape->draw(p_canvas->get_canvas_item(), color);
			}
		}

		if (show_velocities && category == CATEGORY_AWAKE && lines < MAX_VELOCITY_LINES) {
			if (const RigidBody2D *rigid = Object::cast_to<RigidBody2D>(body)) {
				p_canvas->draw_set_transform_matrix(Transform2D());
				const Vector2 from = rigid->get_global_position();
				p_canvas->draw_line(from, from + rigid->get_linear_velocity() * velocity_scale, _category_color(CATEGORY_AWAKE).lerp(Color(1, 1, 1), 0.4), 2.0);
				lines++;
			}
		}
	}
}

Dictionary PhysicsDebugger::_statistics_for(bool p_3d) const {
	Dictionary stats;
	if (!tracking) {
		return stats;
	}
	int counts[CATEGORY_MAX] = {};
	int total = 0;
	if (p_3d) {
		for (const ObjectID &id : bodies_3d) {
			const CollisionObject3D *body = ObjectDB::get_instance<CollisionObject3D>(id);
			if (body && body->is_inside_tree()) {
				counts[_category_3d(body)]++;
				total++;
			}
		}
	} else {
		for (const ObjectID &id : bodies_2d) {
			const CollisionObject2D *body = ObjectDB::get_instance<CollisionObject2D>(id);
			if (body && body->is_inside_tree()) {
				counts[_category_2d(body)]++;
				total++;
			}
		}
	}
	for (int i = 0; i < CATEGORY_MAX; i++) {
		stats[_category_name(i)] = counts[i];
	}
	stats["bodies"] = total;
	return stats;
}

String PhysicsDebugger::_engine_name(bool p_3d) const {
	return GLOBAL_GET(p_3d ? "physics/3d/physics_engine" : "physics/2d/physics_engine");
}

void PhysicsDebugger::_update_warnings() {
	warnings.clear();

	// Fast bodies without continuous collision detection can pass through thin shapes.
	const real_t step = 1.0 / Engine::get_singleton()->get_physics_ticks_per_second();
	Vector<String> fast;
	int fast_count = 0;
	for (const ObjectID &id : bodies_3d) {
		const RigidBody3D *rigid = ObjectDB::get_instance<RigidBody3D>(id);
		if (!rigid || !rigid->is_inside_tree() || rigid->is_freeze_enabled() || rigid->is_sleeping() || rigid->is_using_continuous_collision_detection()) {
			continue;
		}
		real_t smallest = Math::INF;
		List<uint32_t> owners;
		const_cast<RigidBody3D *>(rigid)->get_shape_owners(&owners);
		for (const uint32_t owner_id : owners) {
			const CollisionShape3D *shape_node = Object::cast_to<CollisionShape3D>(rigid->shape_owner_get_owner(owner_id));
			if (!shape_node || shape_node->is_disabled() || shape_node->get_shape().is_null()) {
				continue;
			}
			Ref<ArrayMesh> mesh = shape_node->get_shape()->get_debug_mesh();
			if (mesh.is_valid()) {
				const Vector3 size = mesh->get_aabb().size * shape_node->get_global_transform().basis.get_scale().abs();
				smallest = MIN(smallest, MIN(size.x, MIN(size.y, size.z)));
			}
		}
		const real_t travel = rigid->get_linear_velocity().length() * step;
		if (smallest > CMP_EPSILON && smallest < Math::INF && travel > smallest * TUNNEL_FRACTION) {
			fast_count++;
			if (fast.size() < MAX_LISTED) {
				fast.push_back(vformat("%s (%.1f m/s, thinnest shape %.2f m)", _describe_node(rigid), rigid->get_linear_velocity().length(), smallest));
			}
		}
	}
	for (const ObjectID &id : bodies_2d) {
		const RigidBody2D *rigid = ObjectDB::get_instance<RigidBody2D>(id);
		if (!rigid || !rigid->is_inside_tree() || rigid->is_freeze_enabled() || rigid->is_sleeping() || rigid->get_continuous_collision_detection_mode() != RigidBody2D::CCD_MODE_DISABLED) {
			continue;
		}
		real_t smallest = Math::INF;
		List<uint32_t> owners;
		const_cast<RigidBody2D *>(rigid)->get_shape_owners(&owners);
		for (const uint32_t owner_id : owners) {
			const CollisionShape2D *shape_node = Object::cast_to<CollisionShape2D>(rigid->shape_owner_get_owner(owner_id));
			if (!shape_node || shape_node->is_disabled() || shape_node->get_shape().is_null()) {
				continue;
			}
			const Vector2 size = shape_node->get_shape()->get_rect().size * shape_node->get_global_transform().get_scale().abs();
			smallest = MIN(smallest, MIN(size.x, size.y));
		}
		const real_t travel = rigid->get_linear_velocity().length() * step;
		if (smallest > CMP_EPSILON && smallest < Math::INF && travel > smallest * TUNNEL_FRACTION) {
			fast_count++;
			if (fast.size() < MAX_LISTED) {
				fast.push_back(vformat("%s (%.0f px/s, thinnest shape %.1f px)", _describe_node(rigid), rigid->get_linear_velocity().length(), smallest));
			}
		}
	}
	if (fast_count > 0) {
		String text = vformat(fast_count == 1 ? "%d fast body without continuous collision detection can tunnel through thin shapes: " : "%d fast bodies without continuous collision detection can tunnel through thin shapes: ", fast_count);
		text += String(", ").join(fast);
		if (fast_count > fast.size()) {
			text += ", ...";
		}
		warnings.push_back(text);
	}

	// Jolt stops simulating bodies beyond its configured limit.
	if (_engine_name(true) == "JoltPhysics3D" || _engine_name(true) == "Jolt Physics" || _engine_name(true) == "DEFAULT") {
		const int max_bodies = GLOBAL_GET("physics/jolt_physics_3d/limits/max_bodies");
		const int count = bodies_3d.size();
		if (max_bodies > 0 && count > max_bodies * 9 / 10) {
			warnings.push_back(vformat("%d of %d physics bodies allowed by 'physics/jolt_physics_3d/limits/max_bodies'. Bodies above the limit are not simulated.", count, max_bodies));
		}
	}

	// Bodies far from the origin lose precision with single precision floats.
#ifndef REAL_T_IS_DOUBLE
	int far_count = 0;
	String far_example;
	for (const ObjectID &id : bodies_3d) {
		const CollisionObject3D *body = ObjectDB::get_instance<CollisionObject3D>(id);
		if (body && body->is_inside_tree() && body->get_global_position().length() > FAR_DISTANCE) {
			if (far_count == 0) {
				far_example = _describe_node(body);
			}
			far_count++;
		}
	}
	if (far_count > 0) {
		warnings.push_back(vformat("%d physics bodies are more than %d m from the origin (for example %s). Physics gets jittery there; use a FloatingOrigin or a double precision build.", far_count, (int)FAR_DISTANCE, far_example));
	}
#endif
}

void PhysicsDebugger::_update_hud() {
	if (!hud) {
		return;
	}
	hud->set_visible(show_overlay);
	if (!show_overlay) {
		return;
	}
	Performance *perf = Performance::get_singleton();
	String text = "Physics debugger";
	if (toggle_key != 0) {
		text += vformat(" (%s to hide)", keycode_get_string((Key)toggle_key));
	}
	text += "\n";

	const Dictionary s3 = _statistics_for(true);
	if ((int)s3["bodies"] > 0) {
		text += vformat("3D (%s): %d objects: %d static, %d kinematic, %d awake, %d sleeping, %d character, %d trigger | active %d, pairs %d, islands %d\n",
				_engine_name(true), (int)s3["bodies"], (int)s3["static"], (int)s3["kinematic"], (int)s3["awake"], (int)s3["sleeping"], (int)s3["character"], (int)s3["trigger"],
				(int)perf->get_monitor(Performance::PHYSICS_3D_ACTIVE_OBJECTS), (int)perf->get_monitor(Performance::PHYSICS_3D_COLLISION_PAIRS), (int)perf->get_monitor(Performance::PHYSICS_3D_ISLAND_COUNT));
	}
	const Dictionary s2 = _statistics_for(false);
	if ((int)s2["bodies"] > 0) {
		text += vformat("2D (%s): %d objects: %d static, %d kinematic, %d awake, %d sleeping, %d character, %d trigger | active %d, pairs %d, islands %d\n",
				_engine_name(false), (int)s2["bodies"], (int)s2["static"], (int)s2["kinematic"], (int)s2["awake"], (int)s2["sleeping"], (int)s2["character"], (int)s2["trigger"],
				(int)perf->get_monitor(Performance::PHYSICS_2D_ACTIVE_OBJECTS), (int)perf->get_monitor(Performance::PHYSICS_2D_COLLISION_PAIRS), (int)perf->get_monitor(Performance::PHYSICS_2D_ISLAND_COUNT));
	}
	text += vformat("Physics step: %.2f ms\n", perf->get_monitor(Performance::TIME_PHYSICS_PROCESS) * 1000.0);
	for (const String &warning : warnings) {
		text += "! " + warning + "\n";
	}
	hud->set_text(text.strip_edges());
	hud->add_theme_color_override("font_color", warnings.is_empty() ? Color(1, 1, 1) : Color(1.0, 0.8, 0.4));
}

void PhysicsDebugger::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			set_process_input(toggle_key != 0);
			if (enabled) {
				_start();
			}
			set_process_internal(true);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			_stop();
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			if (!tracking) {
				break;
			}
			_update_3d();
			canvas_2d->queue_redraw();
			warning_timer += get_process_delta_time();
			if (warning_timer >= 0.5) {
				warning_timer = 0;
				_update_warnings();
			}
			_update_hud();
		} break;
	}
}

void PhysicsDebugger::input(const Ref<InputEvent> &p_event) {
	Ref<InputEventKey> key = p_event;
	if (key.is_valid() && key->is_pressed() && !key->is_echo() && toggle_key != 0 && (int)key->get_keycode() == toggle_key) {
		set_enabled(!enabled);
		get_viewport()->set_input_as_handled();
	}
}

void PhysicsDebugger::set_enabled(bool p_enabled) {
	if (enabled == p_enabled) {
		return;
	}
	enabled = p_enabled;
	if (!is_inside_tree()) {
		return;
	}
	if (enabled) {
		_start();
	} else {
		_stop();
	}
}

void PhysicsDebugger::set_show_overlay(bool p_show) {
	show_overlay = p_show;
}

void PhysicsDebugger::set_show_shapes(bool p_show) {
	show_shapes = p_show;
}

void PhysicsDebugger::set_show_velocities(bool p_show) {
	show_velocities = p_show;
}

void PhysicsDebugger::set_velocity_scale(real_t p_scale) {
	velocity_scale = p_scale;
}

void PhysicsDebugger::set_toggle_key(int p_key) {
	toggle_key = p_key;
	if (is_inside_tree()) {
		set_process_input(toggle_key != 0);
	}
}

void PhysicsDebugger::register_settings() {
	GLOBAL_DEF("debug/physics/debugger/enabled", false);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "debug/physics/debugger/toggle_key", PROPERTY_HINT_RANGE, "0,16777215,1"), 0);
}

void PhysicsDebugger::install_from_settings() {
	static bool done = false;
	SceneTree *tree = SceneTree::get_singleton();
	if (done || !tree || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	done = true;
	const bool start_enabled = GLOBAL_GET("debug/physics/debugger/enabled");
	const int key = GLOBAL_GET("debug/physics/debugger/toggle_key");
	if (!start_enabled && key == 0) {
		return;
	}
	PhysicsDebugger *debugger = memnew(PhysicsDebugger);
	debugger->set_name("PhysicsDebugger");
	debugger->set_enabled(start_enabled);
	debugger->set_toggle_key(key);
	tree->get_root()->add_child(debugger);
}

void PhysicsDebugger::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &PhysicsDebugger::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &PhysicsDebugger::is_enabled);
	ClassDB::bind_method(D_METHOD("set_show_overlay", "show"), &PhysicsDebugger::set_show_overlay);
	ClassDB::bind_method(D_METHOD("is_overlay_shown"), &PhysicsDebugger::is_overlay_shown);
	ClassDB::bind_method(D_METHOD("set_show_shapes", "show"), &PhysicsDebugger::set_show_shapes);
	ClassDB::bind_method(D_METHOD("are_shapes_shown"), &PhysicsDebugger::are_shapes_shown);
	ClassDB::bind_method(D_METHOD("set_show_velocities", "show"), &PhysicsDebugger::set_show_velocities);
	ClassDB::bind_method(D_METHOD("are_velocities_shown"), &PhysicsDebugger::are_velocities_shown);
	ClassDB::bind_method(D_METHOD("set_velocity_scale", "scale"), &PhysicsDebugger::set_velocity_scale);
	ClassDB::bind_method(D_METHOD("get_velocity_scale"), &PhysicsDebugger::get_velocity_scale);
	ClassDB::bind_method(D_METHOD("set_toggle_key", "key"), &PhysicsDebugger::set_toggle_key);
	ClassDB::bind_method(D_METHOD("get_toggle_key"), &PhysicsDebugger::get_toggle_key);
	ClassDB::bind_method(D_METHOD("get_statistics_3d"), &PhysicsDebugger::get_statistics_3d);
	ClassDB::bind_method(D_METHOD("get_statistics_2d"), &PhysicsDebugger::get_statistics_2d);
	ClassDB::bind_method(D_METHOD("get_warnings"), &PhysicsDebugger::get_warnings);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_overlay"), "set_show_overlay", "is_overlay_shown");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_shapes"), "set_show_shapes", "are_shapes_shown");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_velocities"), "set_show_velocities", "are_velocities_shown");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "velocity_scale", PROPERTY_HINT_RANGE, "0.01,5,0.01,or_greater,suffix:s"), "set_velocity_scale", "get_velocity_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "toggle_key", PROPERTY_HINT_RANGE, "0,16777215,1"), "set_toggle_key", "get_toggle_key");
}

PhysicsDebugger::PhysicsDebugger() {
}

void PhysicsDebuggerCanvas2D::_notification(int p_what) {
	if (p_what == NOTIFICATION_DRAW && debugger) {
		debugger->draw_2d(this);
	}
}

#endif // DEBUG_ENABLED
