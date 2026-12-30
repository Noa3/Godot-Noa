/**************************************************************************/
/*  test_unity_physics.h                                                  */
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

#include "../unity_physics_converter.h"
#include "../unity_scene_converter.h"

#include "core/io/file_access.h"
#include "core/os/os.h"
#include "scene/2d/physics/area_2d.h"
#include "scene/2d/physics/collision_polygon_2d.h"
#include "scene/2d/physics/collision_shape_2d.h"
#include "scene/2d/physics/rigid_body_2d.h"
#include "scene/2d/physics/static_body_2d.h"
#include "scene/3d/physics/area_3d.h"
#include "scene/3d/physics/character_body_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/3d/physics/joints/hinge_joint_3d.h"
#include "scene/3d/physics/rigid_body_3d.h"
#include "scene/3d/physics/static_body_3d.h"
#include "scene/resources/2d/capsule_shape_2d.h"
#include "scene/resources/2d/rectangle_shape_2d.h"
#include "scene/resources/3d/box_shape_3d.h"
#include "tests/test_macros.h"

namespace TestUnityPhysics {

class TestHost : public UnityPhysicsConverter::Host {
public:
	Vector<String> warnings;
	void warn(const String &p_message) override { warnings.push_back(p_message); }
	Ref<Mesh> load_mesh(const Variant &) override { return Ref<Mesh>(); }
};

// Parses component documents (the text must not contain a GameObject).
static Vector<UnityYAML::Document> parse(const String &p_text) {
	Vector<UnityYAML::Document> docs;
	UnityYAML::parse_documents("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" + p_text, docs);
	return docs;
}

static Vector<const UnityYAML::Document *> pointers(const Vector<UnityYAML::Document> &p_docs) {
	Vector<const UnityYAML::Document *> out;
	for (int i = 0; i < p_docs.size(); i++) {
		out.push_back(&p_docs[i]);
	}
	return out;
}

static CollisionShape3D *first_shape_3d(Node *p_body) {
	for (int i = 0; i < p_body->get_child_count(); i++) {
		if (CollisionShape3D *s = Object::cast_to<CollisionShape3D>(p_body->get_child(i))) {
			return s;
		}
	}
	return nullptr;
}

TEST_CASE("[SceneTree][UnityPhysics] Rigidbody with a box collider") {
	Vector<UnityYAML::Document> docs = parse(
			"--- !u!54 &1\n"
			"Rigidbody:\n"
			"  m_Mass: 4\n"
			"  m_Drag: 0.5\n"
			"  m_AngularDrag: 0.25\n"
			"  m_UseGravity: 0\n"
			"  m_IsKinematic: 0\n"
			"  m_Constraints: 84\n" // FreezePositionY (4) + FreezeRotationX (16) + FreezeRotationZ (64).
			"  m_CollisionDetection: 2\n"
			"  m_Interpolate: 1\n"
			"--- !u!65 &2\n"
			"BoxCollider:\n"
			"  m_IsTrigger: 0\n"
			"  m_Enabled: 1\n"
			"  m_Size: {x: 2, y: 1, z: 4}\n"
			"  m_Center: {x: 1, y: 0, z: 3}\n");
	REQUIRE(docs.size() == 2);
	TestHost host;
	UnityPhysicsConverter conv(&host);
	UnityPhysicsConverter::Result3D r = conv.convert_3d(pointers(docs), "Crate", 8, false);
	REQUIRE(r.body != nullptr);
	RigidBody3D *rb = Object::cast_to<RigidBody3D>(r.body);
	REQUIRE(rb != nullptr);
	CHECK(rb->get_mass() == doctest::Approx(4.0));
	CHECK(rb->get_linear_damp() == doctest::Approx(0.5));
	CHECK(rb->get_angular_damp() == doctest::Approx(0.25));
	CHECK(rb->get_linear_damp_mode() == RigidBody3D::DAMP_MODE_REPLACE);
	CHECK(rb->get_gravity_scale() == doctest::Approx(0.0));
	CHECK(rb->get_axis_lock(PS3DE::BODY_AXIS_LINEAR_Y));
	CHECK_FALSE(rb->get_axis_lock(PS3DE::BODY_AXIS_LINEAR_X));
	CHECK(rb->get_axis_lock(PS3DE::BODY_AXIS_ANGULAR_X));
	CHECK_FALSE(rb->get_axis_lock(PS3DE::BODY_AXIS_ANGULAR_Y));
	CHECK(rb->get_axis_lock(PS3DE::BODY_AXIS_ANGULAR_Z));
	CHECK(rb->is_using_continuous_collision_detection());
	CHECK(rb->get_physics_interpolation_mode() == Node::PHYSICS_INTERPOLATION_MODE_ON);
	CHECK(rb->get_collision_layer() == (1u << 8));
	CHECK(rb->get_collision_mask() == 0xFFFFFFFFu);
	// Unity's default material, not Godot's.
	REQUIRE(rb->get_physics_material_override().is_valid());
	CHECK(rb->get_physics_material_override()->get_friction() == doctest::Approx(0.6));

	CollisionShape3D *shape = first_shape_3d(rb);
	REQUIRE(shape != nullptr);
	Ref<BoxShape3D> box = shape->get_shape();
	REQUIRE(box.is_valid());
	CHECK(box->get_size().is_equal_approx(Vector3(2, 1, 4)));
	// Unity's Z axis is mirrored.
	CHECK(shape->get_position().is_equal_approx(Vector3(1, 0, -3)));
	memdelete(rb);
}

TEST_CASE("[SceneTree][UnityPhysics] Triggers are decided per collider") {
	Vector<UnityYAML::Document> docs = parse(
			"--- !u!65 &1\n"
			"BoxCollider:\n"
			"  m_IsTrigger: 0\n"
			"  m_Size: {x: 1, y: 1, z: 1}\n"
			"  m_Center: {x: 0, y: 0, z: 0}\n"
			"--- !u!135 &2\n"
			"SphereCollider:\n"
			"  m_IsTrigger: 1\n"
			"  m_Radius: 3\n"
			"  m_Center: {x: 0, y: 0, z: 0}\n");
	TestHost host;
	UnityPhysicsConverter conv(&host);
	UnityPhysicsConverter::Result3D r = conv.convert_3d(pointers(docs), "Door", 0, false);
	REQUIRE(r.body != nullptr);
	CHECK(Object::cast_to<StaticBody3D>(r.body) != nullptr);
	// The sphere moved to an Area3D child.
	int areas = 0;
	for (int i = 0; i < r.body->get_child_count(); i++) {
		if (Area3D *a = Object::cast_to<Area3D>(r.body->get_child(i))) {
			areas++;
			CHECK(a->get_child_count() == 1);
		}
	}
	CHECK(areas == 1);
	memdelete(r.body);

	// Only triggers: the object is an Area3D.
	Vector<UnityYAML::Document> only = parse(
			"--- !u!65 &1\n"
			"BoxCollider:\n"
			"  m_IsTrigger: 1\n"
			"  m_Size: {x: 1, y: 1, z: 1}\n");
	UnityPhysicsConverter::Result3D t = conv.convert_3d(pointers(only), "Zone", 0, false);
	REQUIRE(t.body != nullptr);
	CHECK(Object::cast_to<Area3D>(t.body) != nullptr);
	memdelete(t.body);
}

TEST_CASE("[SceneTree][UnityPhysics] Colliders below a Rigidbody become loose shapes") {
	Vector<UnityYAML::Document> docs = parse(
			"--- !u!65 &1\n"
			"BoxCollider:\n"
			"  m_IsTrigger: 0\n"
			"  m_Size: {x: 1, y: 1, z: 1}\n");
	TestHost host;
	UnityPhysicsConverter conv(&host);
	UnityPhysicsConverter::Result3D r = conv.convert_3d(pointers(docs), "Wheel", 0, true);
	CHECK(r.body == nullptr);
	REQUIRE(r.loose_shapes.size() == 1);
	memdelete(r.loose_shapes[0]);
}

TEST_CASE("[SceneTree][UnityPhysics] CharacterController") {
	Vector<UnityYAML::Document> docs = parse(
			"--- !u!143 &1\n"
			"CharacterController:\n"
			"  m_Height: 1.8\n"
			"  m_Radius: 0.4\n"
			"  m_SlopeLimit: 30\n"
			"  m_StepOffset: 0.25\n"
			"  m_SkinWidth: 0.05\n"
			"  m_Center: {x: 0, y: 0.9, z: 0}\n");
	TestHost host;
	UnityPhysicsConverter conv(&host);
	UnityPhysicsConverter::Result3D r = conv.convert_3d(pointers(docs), "Player", 0, false);
	CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(r.body);
	REQUIRE(cb != nullptr);
	CHECK(cb->get_floor_max_angle() == doctest::Approx(Math::deg_to_rad(30.0)));
	CHECK(cb->get_floor_snap_length() == doctest::Approx(0.25));
	CHECK(first_shape_3d(cb) != nullptr);
	memdelete(cb);
}

TEST_CASE("[SceneTree][UnityPhysics] HingeJoint limits and axis") {
	Vector<UnityYAML::Document> docs = parse(
			"--- !u!59 &1\n"
			"HingeJoint:\n"
			"  m_ConnectedBody: {fileID: 77}\n"
			"  m_Anchor: {x: 0, y: 1, z: 2}\n"
			"  m_Axis: {x: 0, y: 1, z: 0}\n"
			"  m_UseLimits: 1\n"
			"  m_Limits:\n"
			"    min: -20\n"
			"    max: 90\n"
			"  m_UseMotor: 1\n"
			"  m_Motor:\n"
			"    targetVelocity: 180\n"
			"    force: 120\n"
			"  m_EnableCollision: 0\n");
	TestHost host;
	UnityPhysicsConverter conv(&host);
	int64_t connected = 0;
	Node3D *n = conv.convert_hinge_joint(docs[0], connected);
	HingeJoint3D *joint = Object::cast_to<HingeJoint3D>(n);
	REQUIRE(joint != nullptr);
	CHECK(connected == 77);
	CHECK(joint->get_position().is_equal_approx(Vector3(0, 1, -2)));
	// The joint's local Z axis points along Unity's hinge axis.
	CHECK(joint->get_transform().basis.get_column(2).is_equal_approx(Vector3(0, 1, 0)));
	CHECK(joint->get_flag(HingeJoint3D::FLAG_USE_LIMIT));
	// Mirroring flips the sense of rotation.
	CHECK(joint->get_param(HingeJoint3D::PARAM_LIMIT_LOWER) == doctest::Approx(Math::deg_to_rad(-90.0)));
	CHECK(joint->get_param(HingeJoint3D::PARAM_LIMIT_UPPER) == doctest::Approx(Math::deg_to_rad(20.0)));
	CHECK(joint->get_flag(HingeJoint3D::FLAG_ENABLE_MOTOR));
	CHECK(joint->get_param(HingeJoint3D::PARAM_MOTOR_TARGET_VELOCITY) == doctest::Approx(-Math::PI));
	CHECK(joint->get_exclude_nodes_from_collision());
	memdelete(joint);
}

TEST_CASE("[SceneTree][UnityPhysics] Scene with a compound collider and a hinge") {
	const String scene =
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
			"--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n  m_Layer: 0\n  m_Name: Car\n  m_IsActive: 1\n"
			"--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 1, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n  - {fileID: 201}\n  m_Father: {fileID: 0}\n"
			"--- !u!54 &102\nRigidbody:\n  m_GameObject: {fileID: 100}\n  m_Mass: 5\n"
			"--- !u!1 &200\nGameObject:\n  m_Component:\n  - component: {fileID: 201}\n  - component: {fileID: 202}\n  m_Layer: 0\n  m_Name: Wheel\n  m_IsActive: 1\n"
			"--- !u!4 &201\nTransform:\n  m_GameObject: {fileID: 200}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 1, y: 0, z: 2}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 101}\n"
			"--- !u!65 &202\nBoxCollider:\n  m_GameObject: {fileID: 200}\n  m_IsTrigger: 0\n  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n"
			"--- !u!1 &300\nGameObject:\n  m_Component:\n  - component: {fileID: 301}\n  - component: {fileID: 302}\n  - component: {fileID: 303}\n  m_Layer: 0\n  m_Name: Door\n  m_IsActive: 1\n"
			"--- !u!4 &301\nTransform:\n  m_GameObject: {fileID: 300}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 5, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
			"--- !u!54 &302\nRigidbody:\n  m_GameObject: {fileID: 300}\n  m_Mass: 1\n"
			"--- !u!59 &303\nHingeJoint:\n  m_GameObject: {fileID: 300}\n  m_ConnectedBody: {fileID: 102}\n  m_Axis: {x: 0, y: 1, z: 0}\n  m_Anchor: {x: 0, y: 0, z: 0}\n";
	const String path = OS::get_singleton()->get_cache_path().path_join("unity_physics_test_scene.unity");
	{
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string(scene);
	}
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file(path, warnings);
	REQUIRE(root != nullptr);

	Node *car = root->get_node_or_null(NodePath("Car"));
	REQUIRE(car != nullptr);
	CHECK(Object::cast_to<RigidBody3D>(car) != nullptr);
	// The wheel is a plain node and its box lives on the car, at the wheel's place relative to the car.
	Node *wheel = root->get_node_or_null(NodePath("Car/Wheel"));
	REQUIRE(wheel != nullptr);
	CHECK(Object::cast_to<StaticBody3D>(wheel) == nullptr);
	CollisionShape3D *box = nullptr;
	for (int i = 0; i < car->get_child_count(); i++) {
		box = Object::cast_to<CollisionShape3D>(car->get_child(i));
		if (box) {
			break;
		}
	}
	REQUIRE(box != nullptr);
	CHECK(box->get_position().is_equal_approx(Vector3(1, 0, -2)));

	HingeJoint3D *hinge = Object::cast_to<HingeJoint3D>(root->get_node_or_null(NodePath("Door/HingeJoint3D")));
	REQUIRE(hinge != nullptr);
	CHECK(hinge->get_node_a() == NodePath(".."));
	CHECK(hinge->get_node(hinge->get_node_b()) == car);
	for (const String &w : warnings) {
		CHECK_MESSAGE(w.find("not supported") < 0, w);
	}
	memdelete(root);
}

static CollisionShape2D *first_shape_2d(Node *p_body) {
	for (int i = 0; i < p_body->get_child_count(); i++) {
		if (CollisionShape2D *s = Object::cast_to<CollisionShape2D>(p_body->get_child(i))) {
			return s;
		}
	}
	return nullptr;
}

TEST_CASE("[SceneTree][UnityPhysics] Rigidbody2D bakes the scale into the shapes") {
	Vector<UnityYAML::Document> docs = parse(
			"--- !u!50 &1\n"
			"Rigidbody2D:\n"
			"  m_BodyType: 0\n"
			"  m_Mass: 2\n"
			"  m_LinearDrag: 0.3\n"
			"  m_GravityScale: 2\n"
			"  m_Constraints: 4\n"
			"  m_CollisionDetection: 1\n"
			"--- !u!61 &2\n"
			"BoxCollider2D:\n"
			"  m_IsTrigger: 0\n"
			"  m_Offset: {x: 0, y: 1}\n"
			"  m_Size: {x: 2, y: 1}\n");
	TestHost host;
	UnityPhysicsConverter conv(&host);
	UnityPhysicsConverter::Space2D space; // 100 pixels per unit, y flipped.
	UnityPhysicsConverter::Result2D r = conv.convert_2d(pointers(docs), "Box", 3, Vector2(2, 3), space, false);
	RigidBody2D *rb = Object::cast_to<RigidBody2D>(r.body);
	REQUIRE(rb != nullptr);
	CHECK(r.scale_baked);
	CHECK(rb->get_mass() == doctest::Approx(2.0));
	CHECK(rb->get_gravity_scale() == doctest::Approx(2.0));
	CHECK(rb->get_linear_damp() == doctest::Approx(0.3));
	CHECK(rb->is_lock_rotation_enabled());
	CHECK(rb->get_continuous_collision_detection_mode() == RigidBody2D::CCD_MODE_CAST_SHAPE);
	CHECK(rb->get_collision_layer() == (1u << 3));
	CollisionShape2D *cs = first_shape_2d(rb);
	REQUIRE(cs != nullptr);
	Ref<RectangleShape2D> rect = cs->get_shape();
	REQUIRE(rect.is_valid());
	CHECK(rect->get_size().is_equal_approx(Vector2(400, 300)));
	// Offset (0, 1) is scaled by (2, 3) and flipped: (0, -300).
	CHECK(cs->get_position().is_equal_approx(Vector2(0, -300)));
	memdelete(rb);
}

TEST_CASE("[SceneTree][UnityPhysics] Static 2D colliders keep the scale on the node") {
	Vector<UnityYAML::Document> docs = parse(
			"--- !u!61 &2\n"
			"BoxCollider2D:\n"
			"  m_IsTrigger: 0\n"
			"  m_Offset: {x: 0, y: 0}\n"
			"  m_Size: {x: 2, y: 1}\n"
			"--- !u!70 &3\n"
			"CapsuleCollider2D:\n"
			"  m_IsTrigger: 0\n"
			"  m_Offset: {x: 0, y: 0}\n"
			"  m_Size: {x: 3, y: 1}\n"
			"  m_Direction: 1\n");
	TestHost host;
	UnityPhysicsConverter conv(&host);
	UnityPhysicsConverter::Space2D space;
	UnityPhysicsConverter::Result2D r = conv.convert_2d(pointers(docs), "Floor", 0, Vector2(5, 5), space, false);
	REQUIRE(r.body != nullptr);
	CHECK(Object::cast_to<StaticBody2D>(r.body) != nullptr);
	CHECK_FALSE(r.scale_baked);
	CollisionShape2D *cs = first_shape_2d(r.body);
	REQUIRE(cs != nullptr);
	Ref<RectangleShape2D> rect = cs->get_shape();
	CHECK(rect->get_size().is_equal_approx(Vector2(200, 100)));
	// Horizontal capsule: radius from the height, total length from the width, turned by 90 degrees.
	CollisionShape2D *capsule_node = nullptr;
	for (int i = 0; i < r.body->get_child_count(); i++) {
		CollisionShape2D *s = Object::cast_to<CollisionShape2D>(r.body->get_child(i));
		if (s && Ref<CapsuleShape2D>(s->get_shape()).is_valid()) {
			capsule_node = s;
		}
	}
	REQUIRE(capsule_node != nullptr);
	Ref<CapsuleShape2D> capsule = capsule_node->get_shape();
	CHECK(capsule->get_radius() == doctest::Approx(50.0));
	CHECK(capsule->get_height() == doctest::Approx(300.0));
	CHECK(capsule_node->get_rotation() == doctest::Approx(Math::PI / 2));
	memdelete(r.body);
}

TEST_CASE("[SceneTree][UnityPhysics] CompositeCollider2D merges touching boxes") {
	Vector<UnityYAML::Document> docs = parse(
			"--- !u!66 &1\n"
			"CompositeCollider2D:\n"
			"  m_IsTrigger: 0\n"
			"  m_GeometryType: 1\n"
			"--- !u!61 &2\n"
			"BoxCollider2D:\n"
			"  m_UsedByComposite: 1\n"
			"  m_Offset: {x: 0, y: 0}\n"
			"  m_Size: {x: 1, y: 1}\n"
			"--- !u!61 &3\n"
			"BoxCollider2D:\n"
			"  m_UsedByComposite: 1\n"
			"  m_Offset: {x: 1, y: 0}\n"
			"  m_Size: {x: 1, y: 1}\n"
			"--- !u!61 &4\n"
			"BoxCollider2D:\n"
			"  m_UsedByComposite: 1\n"
			"  m_Offset: {x: 2, y: 0}\n"
			"  m_Size: {x: 1, y: 1}\n");
	TestHost host;
	UnityPhysicsConverter conv(&host);
	UnityPhysicsConverter::Space2D space;
	UnityPhysicsConverter::Result2D r = conv.convert_2d(pointers(docs), "Ground", 0, Vector2(1, 1), space, false);
	REQUIRE(r.body != nullptr);
	REQUIRE(r.body->get_child_count() == 1);
	CollisionPolygon2D *poly = Object::cast_to<CollisionPolygon2D>(r.body->get_child(0));
	REQUIRE(poly != nullptr);
	CHECK(poly->get_build_mode() == CollisionPolygon2D::BUILD_SOLIDS);
	Rect2 bounds;
	Vector<Vector2> pts = poly->get_polygon();
	REQUIRE(pts.size() == 4);
	bounds = Rect2(pts[0], Size2());
	for (const Vector2 &p : pts) {
		bounds.expand_to(p);
	}
	CHECK(bounds.size.is_equal_approx(Vector2(300, 100)));
	memdelete(r.body);
}

TEST_CASE("[SceneTree][UnityPhysics] Composite of an L shape stays one polygon") {
	Vector<Vector<Vector2>> pieces;
	Vector<Vector2> a;
	a.push_back(Vector2(0, 0));
	a.push_back(Vector2(20, 0));
	a.push_back(Vector2(20, 10));
	a.push_back(Vector2(0, 10));
	Vector<Vector2> b;
	b.push_back(Vector2(0, 10));
	b.push_back(Vector2(10, 10));
	b.push_back(Vector2(10, 20));
	b.push_back(Vector2(0, 20));
	pieces.push_back(a);
	pieces.push_back(b);
	Vector<Node2D *> nodes = UnityPhysicsConverter::build_composite_2d(pieces, false);
	CHECK(nodes.size() == 1);
	for (Node2D *n : nodes) {
		memdelete(n);
	}
}

static const char *WHEEL_YAML =
		"--- !u!146 &1\n"
		"WheelCollider:\n"
		"  m_Enabled: 1\n"
		"  m_Center: {x: 0.5, y: -0.1, z: 1.25}\n"
		"  m_Radius: 0.35\n"
		"  m_SuspensionSpring:\n"
		"    spring: 50000\n"
		"    damper: 3000\n"
		"    targetPosition: 0.4\n"
		"  m_SuspensionDistance: 0.25\n"
		"  m_ForceAppPointDistance: 0.1\n"
		"  m_Mass: 18\n"
		"  m_WheelDampingRate: 0.5\n"
		"  m_ForwardFriction:\n"
		"    m_ExtremumSlip: 0.3\n"
		"    m_ExtremumValue: 1.5\n"
		"    m_AsymptoteSlip: 0.9\n"
		"    m_AsymptoteValue: 0.6\n"
		"    m_Stiffness: 2\n"
		"  m_SidewaysFriction:\n"
		"    m_ExtremumSlip: 0.25\n"
		"    m_ExtremumValue: 1.1\n"
		"    m_AsymptoteSlip: 0.55\n"
		"    m_AsymptoteValue: 0.8\n"
		"    m_Stiffness: 1.5\n";

TEST_CASE("[SceneTree][UnityPhysics] WheelCollider without the Vehicle Kit keeps its values") {
	Vector<UnityYAML::Document> docs = parse(WHEEL_YAML);
	REQUIRE(docs.size() == 1);
	TestHost host;
	UnityPhysicsConverter conv(&host);
	const String old_wheel = UnityPhysicsConverter::wheel_collider_script;
	UnityPhysicsConverter::wheel_collider_script = "user://missing_vehicle_kit/wheel_collider_3d.gd";
	Node3D *wheel = conv.convert_wheel_collider(docs[0], "FrontLeft", true);
	UnityPhysicsConverter::wheel_collider_script = old_wheel;
	REQUIRE(wheel != nullptr);
	CHECK(wheel->get_script().is_null());
	CHECK(wheel->get_position().is_equal_approx(Vector3(0.5, -0.1, -1.25)));
	REQUIRE(wheel->has_meta("unity_wheel_collider"));
	Dictionary values = wheel->get_meta("unity_wheel_collider");
	CHECK((double)values["radius"] == doctest::Approx(0.35));
	CHECK((double)values["suspension_spring"] == doctest::Approx(50000.0));
	Dictionary forward = values["forward_friction"];
	CHECK((double)forward["extremum_value"] == doctest::Approx(1.5));
	CHECK((double)forward["stiffness"] == doctest::Approx(2.0));
	bool says_missing = false;
	for (const String &w : host.warnings) {
		if (w.contains("vehicle_kit") && w.contains("not installed")) {
			says_missing = true;
		}
	}
	CHECK(says_missing);
	memdelete(wheel);
}

TEST_CASE("[SceneTree][UnityPhysics] Handled class lists") {
	CHECK(UnityPhysicsConverter::is_handled_3d_class(54));
	CHECK(UnityPhysicsConverter::is_handled_3d_class(59));
	CHECK(UnityPhysicsConverter::is_handled_3d_class(143));
	CHECK(UnityPhysicsConverter::is_handled_3d_class(146)); // WheelCollider.
	CHECK_FALSE(UnityPhysicsConverter::is_handled_3d_class(153)); // ConfigurableJoint.
	CHECK(UnityPhysicsConverter::is_handled_2d_class(50));
	CHECK(UnityPhysicsConverter::is_handled_2d_class(66));
	CHECK_FALSE(UnityPhysicsConverter::is_handled_2d_class(65));
}

} // namespace TestUnityPhysics
