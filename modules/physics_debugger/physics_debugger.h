/**************************************************************************/
/*  physics_debugger.h                                                    */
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

#pragma once

#ifdef DEBUG_ENABLED

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "scene/2d/node_2d.h"
#include "scene/main/node.h"
#include "scene/resources/3d/shape_3d.h"
#include "scene/resources/material.h"

class CanvasLayer;
class CollisionObject2D;
class CollisionObject3D;
class ImmediateMesh;
class InputEvent;
class Label;
class MeshInstance3D;
class PhysicsDebugger;

// Draws into the 2D world; the debugger owns the logic, this node only is the canvas.
class PhysicsDebuggerCanvas2D : public Node2D {
	GDCLASS(PhysicsDebuggerCanvas2D, Node2D);

	PhysicsDebugger *debugger = nullptr;

protected:
	void _notification(int p_what);

public:
	void set_debugger(PhysicsDebugger *p_debugger) { debugger = p_debugger; }
};

// Debug view of the physics world, for debug builds only (it is not part of release templates).
// Colors the collision shapes by what the body is doing (static, kinematic, awake, sleeping, character,
// trigger), draws velocity lines, shows body counts of both physics servers and warns about setups that
// usually go wrong, like fast bodies without continuous collision detection.
class PhysicsDebugger : public Node {
	GDCLASS(PhysicsDebugger, Node);

public:
	enum Category {
		CATEGORY_STATIC,
		CATEGORY_KINEMATIC,
		CATEGORY_AWAKE,
		CATEGORY_SLEEPING,
		CATEGORY_CHARACTER,
		CATEGORY_TRIGGER,
		CATEGORY_MAX,
	};

private:
	struct ShapeInstance3D {
		RID instance;
		ObjectID body;
		ObjectID shape_id; // The Shape3D resource, to notice when it is replaced.
		Ref<ArrayMesh> mesh;
		int category = -1;
	};

	bool enabled = true;
	bool show_overlay = true;
	bool show_shapes = true;
	bool show_velocities = true;
	real_t velocity_scale = 0.25;
	int toggle_key = 0;

	bool tracking = false;
	HashSet<ObjectID> bodies_3d;
	HashSet<ObjectID> bodies_2d;
	HashMap<ObjectID, ShapeInstance3D> instances_3d; // Keyed by the CollisionShape3D node.

	Ref<StandardMaterial3D> materials[CATEGORY_MAX];
	Ref<ImmediateMesh> velocity_mesh;
	MeshInstance3D *velocity_instance = nullptr;
	PhysicsDebuggerCanvas2D *canvas_2d = nullptr;
	CanvasLayer *hud_layer = nullptr;
	Label *hud = nullptr;

	double warning_timer = 0;
	Vector<String> warnings;

	static Color _category_color(int p_category);
	static String _category_name(int p_category);

	void _on_node_added(Node *p_node);
	void _on_node_removed(Node *p_node);
	void _track_subtree(Node *p_node);
	void _start();
	void _stop();

	int _category_3d(const CollisionObject3D *p_body) const;
	int _category_2d(const CollisionObject2D *p_body) const;
	void _update_3d();
	void _free_instance(const ObjectID &p_id);
	void _update_hud();
	void _update_warnings();
	Dictionary _statistics_for(bool p_3d) const;

	String _engine_name(bool p_3d) const;

protected:
	void _notification(int p_what);
	static void _bind_methods();
	virtual void input(const Ref<InputEvent> &p_event) override;

public:
	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }
	void set_show_overlay(bool p_show);
	bool is_overlay_shown() const { return show_overlay; }
	void set_show_shapes(bool p_show);
	bool are_shapes_shown() const { return show_shapes; }
	void set_show_velocities(bool p_show);
	bool are_velocities_shown() const { return show_velocities; }
	void set_velocity_scale(real_t p_scale);
	real_t get_velocity_scale() const { return velocity_scale; }
	void set_toggle_key(int p_key);
	int get_toggle_key() const { return toggle_key; }

	// {"static", "kinematic", "awake", "sleeping", "character", "trigger", "bodies"} counts of the
	// 3D (or 2D) physics objects in the tree. Empty while the debugger is disabled.
	Dictionary get_statistics_3d() const { return _statistics_for(true); }
	Dictionary get_statistics_2d() const { return _statistics_for(false); }
	// The current warnings as text. Updated twice a second while the debugger is enabled.
	Vector<String> get_warnings() const { return warnings; }

	// Called by the canvas node while it draws.
	void draw_2d(PhysicsDebuggerCanvas2D *p_canvas);

	// Adds a debugger to the tree if the project settings ask for it. Used at start-up.
	static void install_from_settings();
	static void register_settings();

	PhysicsDebugger();
};

#endif // DEBUG_ENABLED
