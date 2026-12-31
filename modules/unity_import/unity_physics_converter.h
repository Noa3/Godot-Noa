/**************************************************************************/
/*  unity_physics_converter.h                                             */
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

#include "unity_yaml.h"

#include "core/templates/hash_map.h"
#include "core/templates/vector.h"
#include "scene/2d/node_2d.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/mesh.h"
#include "scene/resources/physics_material.h"

// Converts the physics components of one Unity GameObject (Rigidbody, colliders, CharacterController,
// HingeJoint and their 2D counterparts) into Godot physics nodes.
//
// The class works on the serialized component documents only. The scene converters decide where the
// resulting nodes go: the returned body becomes (or joins) the GameObject's node, "loose shapes" are
// collision shapes that belong to a body further up the hierarchy (Unity attaches the colliders of
// child objects to the nearest parent Rigidbody).
class UnityPhysicsConverter {
public:
	class Host {
	public:
		virtual ~Host() {}
		virtual void warn(const String &p_message) = 0;
		virtual Ref<Mesh> load_mesh(const Variant &p_ref) = 0;
	};

	enum ClassId {
		CLASS_RIGIDBODY_2D = 50,
		CLASS_RIGIDBODY = 54,
		CLASS_CIRCLE_COLLIDER_2D = 58,
		CLASS_HINGE_JOINT = 59,
		CLASS_POLYGON_COLLIDER_2D = 60,
		CLASS_BOX_COLLIDER_2D = 61,
		CLASS_MESH_COLLIDER = 64,
		CLASS_BOX_COLLIDER = 65,
		CLASS_COMPOSITE_COLLIDER_2D = 66,
		CLASS_EDGE_COLLIDER_2D = 68,
		CLASS_CAPSULE_COLLIDER_2D = 70,
		CLASS_SPHERE_COLLIDER = 135,
		CLASS_CAPSULE_COLLIDER = 136,
		CLASS_CHARACTER_CONTROLLER = 143,
		CLASS_WHEEL_COLLIDER = 146,
	};

	// Classes that convert_3d() / convert_hinge_joint() handle.
	static bool is_handled_3d_class(int p_class_id);
	// Classes that convert_2d() handles.
	static bool is_handled_2d_class(int p_class_id);
	static bool is_rigidbody_class(int p_class_id) { return p_class_id == CLASS_RIGIDBODY || p_class_id == CLASS_RIGIDBODY_2D; }

	struct Result3D {
		Node3D *body = nullptr; // RigidBody3D, CharacterBody3D, StaticBody3D or Area3D (with its CollisionShape3D children), or null.
		const char *body_suffix = "Body"; // Name for the node when it is not the GameObject's primary node.
		// Compound mode: solid shapes of a child object. They are in the object's own space and
		// must be added to the parent Rigidbody's node by the caller.
		Vector<Node3D *> loose_shapes;
		// The collision layer and mask of the object the loose shapes came from (Unity layers are per collider object).
		uint32_t loose_layer = 0;
		uint32_t loose_mask = 0;
	};

	struct Space2D {
		real_t pixels_per_unit = 100.0; // Godot 2D units (pixels) per Unity unit (meter).
		bool flip_y = true; // Unity's y axis points up, Godot's points down.
	};

	struct Result2D {
		Node2D *body = nullptr; // RigidBody2D, StaticBody2D or Area2D, or null.
		const char *body_suffix = "Body";
		Vector<Node2D *> loose_shapes;
		uint32_t loose_layer = 0;
		uint32_t loose_mask = 0;
		// RigidBody2D ignores its node's scale, so the scale was baked into the shapes.
		// The caller has to set the node's scale to 1 in that case.
		bool scale_baked = false;
	};

private:
	Host *host = nullptr;
	HashMap<String, Ref<PhysicsMaterial>> material_cache;
	Ref<PhysicsMaterial> default_material_3d;
	Ref<PhysicsMaterial> default_material_2d;

	Ref<PhysicsMaterial> _material(const Variant &p_ref, bool p_2d);
	void _warn(const String &p_message) {
		if (host) {
			host->warn(p_message);
		}
	}

public:
	explicit UnityPhysicsConverter(Host *p_host) :
			host(p_host) {}

	// p_layer is the GameObject's Unity layer. p_compound_child: an ancestor has a Rigidbody, so the
	// solid colliders of this object are returned as loose shapes (unless the object has its own body).
	Result3D convert_3d(const Vector<const UnityYAML::Document *> &p_components, const String &p_name, int p_layer, bool p_compound_child);

	// Returns a HingeJoint3D that is meant to be a child of the object's RigidBody3D (node_a is "..").
	// r_connected_body is the file id of the connected Rigidbody component, or 0 for "connected to the world".
	Node3D *convert_hinge_joint(const UnityYAML::Document &p_joint, int64_t &r_connected_body);

	// Converts a WheelCollider to a WheelCollider3D of the optional Vehicle Kit package (vehicle_kit). The returned
	// node is meant to be a child of the object's node. Without the package it is a plain Node3D: the values are
	// kept in the meta "unity_wheel_collider" and a warning says that the package is missing. p_has_body: a
	// Rigidbody was found on this object or above it.
	Node3D *convert_wheel_collider(const UnityYAML::Document &p_wheel, const String &p_name, bool p_has_body);

	// Script paths of the Vehicle Kit package (the tests point them at their own scripts).
	static String wheel_collider_script;
	static String wheel_friction_script;

	// p_scale is the GameObject's scale (Unity colliders are scaled with the object).
	Result2D convert_2d(const Vector<const UnityYAML::Document *> &p_components, const String &p_name, int p_layer, const Vector2 &p_scale, const Space2D &p_space, bool p_compound_child);

	// 2D joints (HingeJoint2D, FixedJoint2D, SpringJoint2D, DistanceJoint2D, SliderJoint2D) become PinJoint2D,
	// DampedSpringJoint2D and GrooveJoint2D nodes that are children of the object's body. The nodes carry the Unity
	// type name as node name (the C# layer finds them by it). Geometry that needs the other body is finished by
	// finish_joint_2d() once the whole tree exists.
	struct Joint2DInfo {
		enum Kind { KIND_PIN,
			KIND_SPRING,
			KIND_SLIDER };
		Kind kind = KIND_PIN;
		Vector<Node2D *> nodes;
		int64_t connected_body = 0; // File id of the connected Rigidbody2D component, 0 = the world.
		Vector2 connected_anchor; // Unity units.
		real_t rest_px = 0; // Spring rest length.
		real_t lower_px = 0; // Slider limits.
		real_t upper_px = 0;
		bool use_limits = false;
		real_t angle_deg = 0;
		real_t frequency = 0;
		real_t damping_ratio = 0;
		bool max_only = false;
		real_t ppu = 100.0;
	};
	static bool is_joint_2d(const String &p_type_name);
	// p_anchor_scale: the object's scale when the node itself has scale 1 (baked), otherwise (1, 1).
	bool convert_joint_2d(const UnityYAML::Document &p_joint, const Vector2 &p_anchor_scale, const Space2D &p_space, Joint2DInfo &r_info);
	// p_connected is null for the world. The global transforms are the ones of the owner's and the connected body's nodes.
	void finish_joint_2d(const Joint2DInfo &p_info, Node2D *p_owner, Node2D *p_connected, const Transform2D &p_owner_global, const Transform2D &p_connected_global);

	// Merges convex pieces (e.g. one rectangle per tile) into outlines and returns shape nodes for a
	// body, the way Unity's CompositeCollider2D does. p_polygons are in Godot 2D units already.
	static Vector<Node2D *> build_composite_2d(const Vector<Vector<Vector2>> &p_polygons, bool p_outlines, String *r_warning = nullptr);

	// Unity collision flags to Godot values.
	static uint32_t layer_bit(int p_layer) { return p_layer >= 0 && p_layer < 32 ? (1u << p_layer) : 1u; }
	// Layers a layer collides with, from the project's collision matrix (all layers when none was loaded).
	static String project_dir_of(const String &p_scene_path);
	static void load_layer_matrices(const String &p_scene_path, bool p_report);
	static void reset_layer_matrices();
	// The 32 rows of a project's collision matrix file (false when it has none); the run-time layer changes use them.
	static bool read_layer_matrix(const String &p_file, uint32_t *r_rows);
	static uint32_t collision_mask(int p_layer, bool p_2d);
};
