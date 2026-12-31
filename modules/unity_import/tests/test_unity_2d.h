/**************************************************************************/
/*  test_unity_2d.h                                                       */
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

#include "../unity_2d_converter.h"
#include "../unity_import_report.h"
#include "../unity_meta_settings.h"
#include "../unity_project.h"
#include "../unity_scene_converter.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/2d/camera_2d.h"
#include "scene/2d/canvas_modulate.h"
#include "scene/2d/light_2d.h"
#include "scene/2d/light_occluder_2d.h"
#include "scene/2d/physics/animatable_body_2d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/2d/physics/collision_shape_2d.h"
#include "scene/2d/physics/joints/damped_spring_joint_2d.h"
#include "scene/2d/physics/joints/groove_joint_2d.h"
#include "scene/2d/physics/joints/pin_joint_2d.h"
#include "scene/2d/physics/rigid_body_2d.h"
#include "scene/2d/remote_transform_2d.h"
#include "scene/2d/sprite_2d.h"
#include "scene/3d/camera_3d.h"
#include "scene/gui/color_rect.h"
#include "scene/gui/nine_patch_rect.h"
#include "scene/main/canvas_layer.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/canvas_item_material.h"
#include "scene/resources/gradient_texture.h"
#include "scene/resources/image_texture.h"
#include "tests/test_macros.h"

namespace TestUnity2D {

static const char *TEX_PATH = "user://unity2d_test/hero.png";

inline void write_text(const String &p_path, const String &p_text) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string(p_text);
}

// Sprite sheet of 64x32 pixels with one sprite (second half of the bottom row), 32 pixels per unit.
inline void prepare_sprite_sheet() {
	UnityImportReport::reset_for_tests(); // No report file next to the engine.
	DirAccess::make_dir_recursive_absolute("user://unity2d_test");
	Ref<Image> img = Image::create_empty(64, 32, false, Image::FORMAT_RGBA8);
	Ref<ImageTexture> tex = ImageTexture::create_from_image(img);
	Unity2DConverter::test_textures[TEX_PATH] = tex;
	Unity2DConverter::test_guid_paths["aaaa"] = TEX_PATH;
	Unity2DConverter::test_sorting_layers.clear();
	Unity2DConverter::test_sorting_layers[5] = "Foreground";
	write_text(String(TEX_PATH) + ".meta",
			"fileFormatVersion: 2\nguid: aaaa\nTextureImporter:\n  spriteMode: 2\n  spritePixelsToUnits: 32\n  spriteSheet:\n    sprites:\n"
			"    - serializedVersion: 2\n      name: hero_1\n      rect:\n        serializedVersion: 2\n        x: 32\n        y: 0\n        width: 32\n        height: 16\n"
			"      alignment: 9\n      pivot: {x: 0.25, y: 0.75}\n      border: {x: 1, y: 2, z: 3, w: 4}\n      internalID: 100\n");
}

inline String transform_doc(int64_t p_id, int64_t p_go, const String &p_pos, const String &p_rot, const String &p_scale, int64_t p_father, const String &p_children) {
	return vformat("--- !u!4 &%d\nTransform:\n  m_GameObject: {fileID: %d}\n  m_LocalRotation: %s\n  m_LocalPosition: %s\n  m_LocalScale: %s\n  m_Father: {fileID: %d}\n  m_Children: %s\n", p_id, p_go, p_rot, p_pos, p_scale, p_father, p_children);
}

inline String go_doc(int64_t p_id, const String &p_name, const String &p_components) {
	return vformat("--- !u!1 &%d\nGameObject:\n  m_Component:\n%s  m_Layer: 3\n  m_Name: %s\n", p_id, p_components, p_name);
}

TEST_CASE("[Unity2D] Sprite rects follow a texture shrunk by Maximum Texture Size") {
	prepare_sprite_sheet();
	// The source image is twice as big as the imported texture (64x32); Unity's rects are in source pixels.
	Ref<Image> source = Image::create_empty(128, 64, false, Image::FORMAT_RGBA8);
	const String shrunk_path = "user://unity2d_test/shrunk.png";
	source->save_png(ProjectSettings::get_singleton()->globalize_path(shrunk_path));
	Unity2DConverter::test_textures[shrunk_path] = Unity2DConverter::test_textures[TEX_PATH];
	Unity2DConverter::test_guid_paths["aaab"] = shrunk_path;
	write_text(shrunk_path + ".meta",
			"fileFormatVersion: 2\nguid: aaab\nTextureImporter:\n  spriteMode: 2\n  spritePixelsToUnits: 32\n  maxTextureSize: 4096\n  platformSettings:\n"
			"  - serializedVersion: 3\n    buildTarget: DefaultTexturePlatform\n    maxTextureSize: 4096\n    overridden: 0\n"
			"  - serializedVersion: 3\n    buildTarget: Standalone\n    maxTextureSize: 64\n    overridden: 1\n"
			"  spriteSheet:\n    sprites:\n"
			"    - serializedVersion: 2\n      name: hero_1\n      rect:\n        serializedVersion: 2\n        x: 32\n        y: 0\n        width: 32\n        height: 16\n"
			"      alignment: 9\n      pivot: {x: 0.25, y: 0.75}\n      border: {x: 1, y: 2, z: 3, w: 4}\n      internalID: 100\n");
	Variant ref = UnityYAML::parse_inline("{fileID: 100, guid: aaab, type: 3}");
	Unity2DConverter::SpriteInfo si = Unity2DConverter::resolve_sprite(ref, nullptr);
	REQUIRE(si.found);
	CHECK(si.rect == Rect2i(16, 24, 16, 8));
	CHECK(si.pixels_per_unit == doctest::Approx(16.0));
	CHECK(si.border == Vector4i(1, 1, 2, 2));
	CHECK(UnityMetaSettings::effective_max_texture_size(UnityYAML::parse_map("maxTextureSize: 2048\nplatformSettings:\n- buildTarget: Standalone\n  maxTextureSize: 512\n  overridden: 1\n")) == 512);
	CHECK(UnityMetaSettings::effective_max_texture_size(UnityYAML::parse_map("maxTextureSize: 2048\nplatformSettings:\n- buildTarget: Standalone\n  maxTextureSize: 512\n  overridden: 0\n")) == 2048);
	Unity2DConverter::test_textures.clear();
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[Unity2D] Sprite sheet entries from the .meta file") {
	prepare_sprite_sheet();
	Variant ref = UnityYAML::parse_inline("{fileID: 100, guid: aaaa, type: 3}");
	Unity2DConverter::SpriteInfo si = Unity2DConverter::resolve_sprite(ref, nullptr);
	REQUIRE(si.found);
	CHECK(si.name == "hero_1");
	// Unity's rect origin is bottom-left, Godot's is top-left: y = 32 - (0 + 16).
	CHECK(si.rect == Rect2i(32, 16, 32, 16));
	CHECK(si.pivot.is_equal_approx(Vector2(0.25, 0.75)));
	CHECK(si.border == Vector4i(1, 2, 3, 4));
	CHECK(si.pixels_per_unit == doctest::Approx(32.0));
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D] Sprites, rigidbody, camera and sorting in a 2D scene") {
	prepare_sprite_sheet();
	write_text("user://unity2d_test/Level.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Player", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n  - component: {fileID: 14}\n") +
					// Position (2, 3), rotated 90 degrees about z, scale (2, 1).
					transform_doc(11, 10, "{x: 2, y: 3, z: 0}", "{x: 0, y: 0, z: 0.70710678, w: 0.70710678}", "{x: 2, y: 1, z: 1}", 0, "\n  - {fileID: 21}") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Color: {r: 1, g: 0.5, b: 0.5, a: 1}\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n  m_FlipX: 1\n  m_SortingLayerID: 5\n  m_SortingOrder: 3\n"
					"--- !u!50 &13\nRigidbody2D:\n  m_GameObject: {fileID: 10}\n  m_BodyType: 0\n  m_Mass: 2\n"
					"--- !u!61 &14\nBoxCollider2D:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_IsTrigger: 0\n  m_Size: {x: 1, y: 2}\n  m_Offset: {x: 0, y: 0}\n" +
					go_doc(20, "Hand", "  - component: {fileID: 21}\n") +
					transform_doc(21, 20, "{x: 1, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]") +
					go_doc(30, "Main Camera", "  - component: {fileID: 31}\n  - component: {fileID: 32}\n") +
					transform_doc(31, 30, "{x: 0, y: 0, z: -10}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!20 &32\nCamera:\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  orthographic: 1\n  orthographic size: 5\n  near clip plane: 0.3\n  far clip plane: 1000\n");

	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Level.unity", warnings);
	REQUIRE(root != nullptr);
	CHECK(Object::cast_to<Node2D>(root) != nullptr);
	CHECK(root->find_child("WorldEnvironment", true, false) == nullptr);

	// The Rigidbody2D is the GameObject's node, with the pixel position and a negated rotation.
	RigidBody2D *body = Object::cast_to<RigidBody2D>(root->find_child("Player", true, false));
	REQUIRE(body != nullptr);
	CHECK(body->get_position().is_equal_approx(Vector2(200, -300)));
	CHECK(bool(body->get_meta("unity_go", false))); // Marks GameObject nodes for the C# layer.
	CHECK(body->get_rotation() == doctest::Approx(-Math::PI / 2).epsilon(0.001));
	CHECK(body->get_mass() == doctest::Approx(2.0));
	CHECK(body->get_collision_layer() == (1u << 3));
	// RigidBody2D ignores scale, so it was baked into the shape: (1 x 2) units x (2 x 1) scale = (200 x 200) pixels.
	CHECK(body->get_scale().is_equal_approx(Vector2(1, 1)));
	CollisionShape2D *shape = nullptr;
	for (int i = 0; i < body->get_child_count(); i++) {
		if (!shape) {
			shape = Object::cast_to<CollisionShape2D>(body->get_child(i));
		}
	}
	REQUIRE(shape != nullptr);

	Sprite2D *sprite = Object::cast_to<Sprite2D>(body->find_child("Sprite", false, false));
	REQUIRE(sprite != nullptr);
	Ref<AtlasTexture> at = sprite->get_texture();
	REQUIRE(at.is_valid());
	CHECK(at->get_region() == Rect2(32, 16, 32, 16));
	CHECK(sprite->get_offset().is_equal_approx(Vector2(8, 4))); // Pivot (0.25, 0.75) of a 32 x 16 sprite.
	CHECK(sprite->get_scale().is_equal_approx(Vector2(3.125, 3.125))); // 100 / 32 pixels per unit.
	CHECK(sprite->is_flipped_h());
	CHECK(sprite->get_modulate().is_equal_approx(Color(1, 0.5, 0.5, 1)));
	CHECK(sprite->get_sorting_layer() == StringName("Foreground"));
	CHECK(sprite->get_order_in_layer() == 3);

	// Child objects keep their place in the hierarchy (the body bakes the parent scale into the child's transform).
	Node2D *hand = Object::cast_to<Node2D>(body->find_child("Hand", false, false));
	REQUIRE(hand != nullptr);
	CHECK(hand->get_position().is_equal_approx(Vector2(200, 0)));

	// Orthographic size 5 (10 units = 1000 px) on a 648 px high viewport.
	Camera2D *cam = Object::cast_to<Camera2D>(root->find_child("Main Camera", true, false));
	REQUIRE(cam != nullptr);
	const real_t view_h = GLOBAL_GET("display/window/size/viewport_height");
	CHECK(cam->get_zoom().x == doctest::Approx(view_h / 1000.0));
	memdelete(root);
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D] A child collider on another layer keeps its own layer and mask") {
	prepare_sprite_sheet();
	write_text("user://unity2d_test/ChildLayer.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Parent", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n  - component: {fileID: 14}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 21}") +
					"--- !u!50 &13\nRigidbody2D:\n  m_GameObject: {fileID: 10}\n  m_BodyType: 0\n  m_Mass: 1\n"
					"--- !u!61 &14\nBoxCollider2D:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_IsTrigger: 0\n  m_Size: {x: 1, y: 1}\n  m_Offset: {x: 0, y: 0}\n"
					"--- !u!1 &20\nGameObject:\n  m_Component:\n  - component: {fileID: 21}\n  - component: {fileID: 22}\n  m_Layer: 13\n  m_Name: Tiny\n" +
					transform_doc(21, 20, "{x: 0, y: 0.9, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]") +
					"--- !u!58 &22\nCircleCollider2D:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_IsTrigger: 0\n  m_Radius: 0.005\n  m_Offset: {x: 0, y: 0}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/ChildLayer.unity", warnings);
	REQUIRE(root != nullptr);
	RigidBody2D *body = Object::cast_to<RigidBody2D>(root->find_child("Parent", true, false));
	REQUIRE(body != nullptr);
	AnimatableBody2D *own = Object::cast_to<AnimatableBody2D>(body->find_child("Tiny Collider", false, false));
	REQUIRE(own != nullptr);
	CHECK(own->get_collision_layer() == (1u << 13));
	CHECK(own->get_collision_layer() != body->get_collision_layer());
	CollisionShape2D *tiny = nullptr;
	for (int i = 0; i < own->get_child_count(); i++) {
		if (!tiny) {
			tiny = Object::cast_to<CollisionShape2D>(own->get_child(i));
		}
	}
	REQUIRE(tiny != nullptr);
	CHECK(tiny->get_position().y == doctest::Approx(-90.0));
	// Contacts within one Rigidbody do not exist in Unity: the kinematic child body and the Rigidbody ignore each other once they are in the tree.
	CHECK(own->has_node(NodePath("UnityCollisionIgnore")));
	SceneTree::get_singleton()->get_root()->add_child(root);
	// (The test runs with the dummy physics server, which keeps no exception list: the node reports that it applied them.)
	CHECK(bool(own->get_node(NodePath("UnityCollisionIgnore"))->get_meta("applied", false)));
	SceneTree::get_singleton()->get_root()->remove_child(root);
	memdelete(root);
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D] Joints become pin, spring and groove joints") {
	prepare_sprite_sheet();
	write_text("user://unity2d_test/Joints.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "A", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n  - component: {fileID: 15}\n  - component: {fileID: 16}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!50 &13\nRigidbody2D:\n  m_GameObject: {fileID: 10}\n  m_BodyType: 0\n  m_Mass: 1\n"
					"--- !u!76 &15\nHingeJoint2D:\n  m_GameObject: {fileID: 10}\n  m_ConnectedRigidBody: {fileID: 23}\n  m_EnableCollision: 0\n  m_Anchor: {x: 1, y: 0}\n  m_ConnectedAnchor: {x: -2, y: 0}\n"
					"  m_UseMotor: 1\n  m_Motor:\n    m_MotorSpeed: 90\n    m_MaximumMotorForce: 10000\n  m_UseLimits: 1\n  m_AngleLimits:\n    m_LowerAngle: -30\n    m_UpperAngle: 45\n"
					"--- !u!78 &16\nSliderJoint2D:\n  m_GameObject: {fileID: 10}\n  m_Anchor: {x: 0, y: 0}\n  m_Angle: 0\n  m_UseLimits: 1\n  m_TranslationLimits:\n    m_LowerTranslation: -1\n    m_UpperTranslation: 3\n" +
					go_doc(20, "B", "  - component: {fileID: 21}\n  - component: {fileID: 23}\n  - component: {fileID: 25}\n") +
					transform_doc(21, 20, "{x: 3, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!50 &23\nRigidbody2D:\n  m_GameObject: {fileID: 20}\n  m_BodyType: 0\n  m_Mass: 1\n"
					"--- !u!73 &25\nSpringJoint2D:\n  m_GameObject: {fileID: 20}\n  m_ConnectedRigidBody: {fileID: 13}\n  m_Anchor: {x: 0, y: 0}\n  m_ConnectedAnchor: {x: 0, y: 0}\n  m_Distance: 2\n  m_Frequency: 2\n  m_DampingRatio: 0.5\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Joints.unity", warnings);
	REQUIRE(root != nullptr);
	RigidBody2D *a = Object::cast_to<RigidBody2D>(root->find_child("A", true, false));
	RigidBody2D *b = Object::cast_to<RigidBody2D>(root->find_child("B", true, false));
	REQUIRE(a != nullptr);
	REQUIRE(b != nullptr);

	PinJoint2D *hinge = Object::cast_to<PinJoint2D>(a->find_child("HingeJoint2D", false, false));
	REQUIRE(hinge != nullptr);
	CHECK(hinge->get_position().is_equal_approx(Vector2(100, 0)));
	CHECK(hinge->get_node(hinge->get_node_a()) == a);
	CHECK(hinge->get_node(hinge->get_node_b()) == b);
	CHECK(hinge->get_exclude_nodes_from_collision());
	// Unity turns counter-clockwise, Godot clockwise: the limits swap and change sign.
	CHECK(hinge->is_angular_limit_enabled());
	CHECK(hinge->get_angular_limit_lower() == doctest::Approx(-Math::deg_to_rad(45.0)));
	CHECK(hinge->get_angular_limit_upper() == doctest::Approx(Math::deg_to_rad(30.0)));
	CHECK(hinge->is_motor_enabled());
	CHECK(hinge->get_motor_target_velocity() == doctest::Approx(-Math::PI / 2));

	DampedSpringJoint2D *spring = Object::cast_to<DampedSpringJoint2D>(b->find_child("SpringJoint2D", false, false));
	REQUIRE(spring != nullptr);
	CHECK(spring->get_node(spring->get_node_b()) == a);
	CHECK(spring->get_length() == doctest::Approx(300.0)); // The bodies are 3 units apart.
	CHECK(spring->get_rest_length() == doctest::Approx(200.0)); // Unity's distance.
	const double omega = Math::TAU * 2.0;
	CHECK(spring->get_stiffness() == doctest::Approx(0.5 * omega * omega)); // Reduced mass of two 1 kg bodies.
	CHECK(spring->get_damping() == doctest::Approx(2.0 * 0.5 * 0.5 * omega));
	// The spring's y axis points from anchor A (body B) to anchor B (body A): to the left, -x.
	CHECK(Vector2(0, 1).rotated(spring->get_rotation()).is_equal_approx(Vector2(-1, 0)));

	GrooveJoint2D *groove = Object::cast_to<GrooveJoint2D>(a->find_child("SliderJoint2D", false, false));
	REQUIRE(groove != nullptr);
	CHECK(groove->get_length() == doctest::Approx(400.0));
	CHECK(groove->get_initial_offset() == doctest::Approx(100.0));
	CHECK(groove->get_node(groove->get_node_b()) == a);
	CHECK(Vector2(0, 1).rotated(groove->get_rotation()).is_equal_approx(Vector2(1, 0)));
	// The groove starts one unit left of the anchor.
	CHECK(groove->get_position().is_equal_approx(Vector2(-100, 0)));
	memdelete(root);
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D] Negative sorting layer ids match the TagManager's unsigned ones, a Sorting Group sets layer and order of its sprites") {
	prepare_sprite_sheet();
	Unity2DConverter::test_sorting_layers[2639279857LL] = "Foreground"; // -1655687439 as unsigned 32 bit.
	write_text("user://unity2d_test/Sorting.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Roof", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n  m_SortingLayerID: -1655687439\n  m_SortingOrder: -1\n" +
					go_doc(20, "Actor", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 31}\n  - {fileID: 41}") +
					"--- !u!210 &22\nSortingGroup:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_SortingLayerID: -1655687439\n  m_SortingOrder: 2\n" +
					go_doc(30, "Body", "  - component: {fileID: 31}\n  - component: {fileID: 32}\n") +
					transform_doc(31, 30, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 21, "[]") +
					"--- !u!212 &32\nSpriteRenderer:\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n  m_SortingLayerID: 5\n  m_SortingOrder: 9\n" +
					go_doc(40, "Shadow", "  - component: {fileID: 41}\n  - component: {fileID: 42}\n") +
					transform_doc(41, 40, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 21, "[]") +
					"--- !u!212 &42\nSpriteRenderer:\n  m_GameObject: {fileID: 40}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n  m_SortingLayerID: 5\n  m_SortingOrder: 3\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Sorting.unity", warnings);
	REQUIRE(root != nullptr);
	Node *roof = root->find_child("Roof", true, false);
	REQUIRE(roof != nullptr);
	Node *roof_sprite = roof->find_child("Sprite", false, false);
	REQUIRE(roof_sprite != nullptr);
	CHECK(String(roof_sprite->get("sorting_layer")) == "Foreground");
	CHECK(int(roof_sprite->get("order_in_layer")) == -1);
	Node *body = root->find_child("Body", true, false);
	REQUIRE(body != nullptr);
	Node *body_sprite = body->find_child("Sprite", false, false);
	REQUIRE(body_sprite != nullptr);
	// The group is one unit: its node carries layer and order, the member sorts inside it by its own order (relative Z).
	Node *actor = root->find_child("Actor", true, false);
	REQUIRE(actor != nullptr);
	CHECK(String(actor->get("sorting_layer")) == "Foreground");
	CHECK(int(actor->get("order_in_layer")) == 2);
	CHECK(String(body_sprite->get("sorting_layer")) == "");
	// Members sort by layer then order: the shadow (order 3) is rank 0, the body (order 9) rank 1.
	CHECK(int(body_sprite->get("z_index")) == 1);
	Node *shadow = root->find_child("Shadow", true, false);
	REQUIRE(shadow != nullptr);
	Node *shadow_sprite = shadow->find_child("Sprite", false, false);
	REQUIRE(shadow_sprite != nullptr);
	CHECK(int(shadow_sprite->get("z_index")) == 0);
	CHECK(bool(body_sprite->get("z_as_relative")));
	memdelete(root);
	Unity2DConverter::test_textures.clear();
	Unity2DConverter::test_sorting_layers.clear();
}

TEST_CASE("[SceneTree][Unity2D] Tilemap becomes a TileMapLayer") {
	if (!ClassDB::can_instantiate("TileMapLayer")) {
		return;
	}
	prepare_sprite_sheet();
	write_text("user://unity2d_test/Tiles.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Grid", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 21}") +
					"--- !u!156049354 &12\nGrid:\n  m_GameObject: {fileID: 10}\n  m_CellSize: {x: 1, y: 1, z: 0}\n" +
					go_doc(20, "Ground", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n  - component: {fileID: 23}\n  - component: {fileID: 24}\n") +
					transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]") +
					"--- !u!1839735485 &22\nTilemap:\n  m_GameObject: {fileID: 20}\n  m_Tiles:\n"
					"  - first: {x: 2, y: 3, z: 0}\n    second:\n      m_TileIndex: 0\n      m_TileSpriteIndex: 0\n      m_TileMatrixIndex: 0\n      m_TileColorIndex: 0\n"
					"  - first: {x: 0, y: -1, z: 0}\n    second:\n      m_TileIndex: 0\n      m_TileSpriteIndex: 0\n      m_TileMatrixIndex: 1\n      m_TileColorIndex: 0\n"
					"  - first: {x: 5, y: 5, z: 0}\n    second:\n      m_TileIndex: 0\n      m_TileSpriteIndex: 0\n      m_TileMatrixIndex: 2\n      m_TileColorIndex: 0\n"
					"  - first: {x: 7, y: 0, z: 0}\n    second:\n      m_TileIndex: 0\n      m_TileSpriteIndex: 0\n      m_TileMatrixIndex: 0\n      m_TileColorIndex: 0\n"
					"  m_AnimatedTiles:\n  - first: {x: 7, y: 0, z: 0}\n    second:\n      m_AnimatedSprites:\n      - {fileID: 100, guid: aaaa, type: 3}\n      - {fileID: 100, guid: aaaa, type: 3}\n      m_AnimationSpeed: 4\n"
					"  m_TileAssetArray:\n  - m_RefCount: 2\n    m_Data: {fileID: 0}\n"
					"  m_TileSpriteArray:\n  - m_RefCount: 2\n    m_Data: {fileID: 100, guid: aaaa, type: 3}\n"
					"  m_TileMatrixArray:\n  - m_RefCount: 1\n    m_Data: {e00: 1, e01: 0, e02: 0, e03: 0, e10: 0, e11: 1, e12: 0, e13: 0, e20: 0, e21: 0, e22: 1, e23: 0, e30: 0, e31: 0, e32: 0, e33: 1}\n"
					"  - m_RefCount: 1\n    m_Data: {e00: -1, e01: 0, e02: 0, e03: 0, e10: 0, e11: 1, e12: 0, e13: 0, e20: 0, e21: 0, e22: 1, e23: 0, e30: 0, e31: 0, e32: 0, e33: 1}\n"
					"  - m_RefCount: 1\n    m_Data: {e00: 0, e01: -1, e02: 0, e03: 0, e10: 1, e11: 0, e12: 0, e13: 0, e20: 0, e21: 0, e22: 1, e23: 0, e30: 0, e31: 0, e32: 0, e33: 1}\n"
					"  m_TileColorArray:\n  - {r: 1, g: 1, b: 1, a: 1}\n"
					"--- !u!483693784 &23\nTilemapRenderer:\n  m_GameObject: {fileID: 20}\n  m_SortingLayerID: 5\n  m_SortingOrder: 1\n"
					"--- !u!19719 &24\nTilemapCollider2D:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Tiles.unity", warnings);
	REQUIRE(root != nullptr);
	Node2D *layer = Object::cast_to<Node2D>(root->find_child("Tilemap", true, false));
	REQUIRE(layer != nullptr);
	// Sprite pixels per unit 32, so one cell is 32 pixels and the layer is scaled by 100 / 32.
	CHECK(layer->get_scale().is_equal_approx(Vector2(3.125, 3.125)));
	Object *tile_set = layer->get("tile_set");
	REQUIRE(tile_set != nullptr);
	CHECK(Vector2i(tile_set->get("tile_size")) == Vector2i(32, 32));
	CHECK(int(tile_set->call("get_physics_layers_count")) == 1);
	// Unity cell (x, y) is Godot cell (x, -y - 1).
	CHECK(int(layer->call("get_cell_source_id", Vector2i(2, -4))) >= 0);
	CHECK(int(layer->call("get_cell_source_id", Vector2i(0, 0))) >= 0);
	CHECK(int(layer->call("get_cell_source_id", Vector2i(1, 1))) == -1);
	Object *flipped = layer->call("get_cell_tile_data", Vector2i(0, 0));
	REQUIRE(flipped != nullptr);
	CHECK(bool(flipped->get("flip_h")));
	CHECK(int(flipped->call("get_collision_polygons_count", 0)) == 1);
	CHECK(layer->get_sorting_layer() == StringName("Foreground"));

	// A 90 degree rotation becomes transpose + flip_v (Godot applies the transpose first).
	Object *rotated = layer->call("get_cell_tile_data", Vector2i(5, -6));
	REQUIRE(rotated != nullptr);
	CHECK(bool(rotated->get("transpose")));
	CHECK(bool(rotated->get("flip_v")));
	CHECK_FALSE(bool(rotated->get("flip_h")));

	// An animated cell gets its own source with the frames in a strip.
	const int animated_source = layer->call("get_cell_source_id", Vector2i(7, -1));
	REQUIRE(animated_source >= 0);
	Object *source = tile_set->call("get_source", animated_source);
	REQUIRE(source != nullptr);
	CHECK(int(source->call("get_tile_animation_frames_count", Vector2i(0, 0))) == 2);
	CHECK(double(source->call("get_tile_animation_speed", Vector2i(0, 0))) == doctest::Approx(4.0));
	CHECK(bool(layer->get("collision_enabled")));
	memdelete(root);

	// A TilemapCollider2D that is disabled in Unity keeps its shapes but the layer does not collide.
	const String text = FileAccess::get_file_as_string("user://unity2d_test/Tiles.unity").replace("TilemapCollider2D:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1", "TilemapCollider2D:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 0");
	write_text("user://unity2d_test/TilesOff.unity", text);
	Node *off_root = UnitySceneConverter::convert_file("user://unity2d_test/TilesOff.unity", warnings);
	REQUIRE(off_root != nullptr);
	Node2D *off_layer = Object::cast_to<Node2D>(off_root->find_child("Tilemap", true, false));
	REQUIRE(off_layer != nullptr);
	CHECK_FALSE(bool(off_layer->get("collision_enabled")));
	Object *off_data = off_layer->call("get_cell_tile_data", Vector2i(0, 0));
	REQUIRE(off_data != nullptr);
	CHECK(int(off_data->call("get_collision_polygons_count", 0)) == 1);
	memdelete(off_root);

	// A Tile Anchor of (0, 0) puts the sprite pivot into the lower left corner of the cell (half a cell to the lower left), and
	// the Individual render mode sorts every tile on its own.
	String anchored = FileAccess::get_file_as_string("user://unity2d_test/Tiles.unity");
	anchored = anchored.replace("Tilemap:\n  m_GameObject: {fileID: 20}\n", "Tilemap:\n  m_GameObject: {fileID: 20}\n  m_TileAnchor: {x: 0, y: 0, z: 0}\n");
	anchored = anchored.replace("m_SortingLayerID: 5\n", "m_SortingLayerID: 5\n  m_Mode: 1\n");
	write_text("user://unity2d_test/TilesAnchor.unity", anchored);
	Node *anchor_root = UnitySceneConverter::convert_file("user://unity2d_test/TilesAnchor.unity", warnings);
	REQUIRE(anchor_root != nullptr);
	Node2D *anchor_layer = Object::cast_to<Node2D>(anchor_root->find_child("Tilemap", true, false));
	REQUIRE(anchor_layer != nullptr);
	CHECK(anchor_layer->get_position().is_equal_approx(Vector2(-50, 50)));
	CHECK(anchor_layer->is_y_sort_enabled());
	memdelete(anchor_root);
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D] Tiles set as overrides of a prefab instance end up in the Tilemap") {
	if (!ClassDB::can_instantiate("TileMapLayer")) {
		return;
	}
	prepare_sprite_sheet();
	UnityProject::test_paths["pppp"] = "user://unity2d_test/Tm.prefab";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	write_text("user://unity2d_test/Tm.prefab",
			header + go_doc(20, "Ground", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!1839735485 &22\nTilemap:\n  m_GameObject: {fileID: 20}\n  m_Tiles: {}\n  m_TileAssetArray: []\n  m_TileSpriteArray: []\n  m_TileMatrixArray: []\n  m_TileColorArray: []\n");
	auto mod = [](const String &p_path, const String &p_value, const String &p_ref = "{fileID: 0}") {
		return String("    - target: {fileID: 22, guid: pppp, type: 3}\n      propertyPath: ") + p_path + "\n      value: " + p_value + "\n      objectReference: " + p_ref + "\n";
	};
	String mods = "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n";
	mods += mod("m_Tiles.Array.size", "1");
	mods += mod("m_Tiles.Array.data[0].first.x", "3");
	mods += mod("m_Tiles.Array.data[7].first.x", "9"); // After the size: a leftover that must not grow the list.
	mods += mod("m_Tiles.Array.data[0].first.y", "2");
	mods += mod("m_Tiles.Array.data[0].second.m_TileIndex", "0");
	mods += mod("m_Tiles.Array.data[0].second.m_TileSpriteIndex", "0");
	mods += mod("m_Tiles.Array.data[0].second.m_TileMatrixIndex", "0");
	mods += mod("m_Tiles.Array.data[0].second.m_TileColorIndex", "0");
	mods += mod("m_TileSpriteArray.Array.size", "1");
	mods += mod("m_TileSpriteArray.Array.data[0].m_Data", "", "{fileID: 100, guid: aaaa, type: 3}");
	mods += mod("m_TileMatrixArray.Array.size", "1");
	mods += mod("m_TileMatrixArray.Array.data[0].m_Data.e00", "1");
	mods += mod("m_TileMatrixArray.Array.data[0].m_Data.e11", "1");
	mods += mod("m_TileColorArray.Array.size", "1");
	mods += mod("m_TileColorArray.Array.data[0].r", "1");
	mods += mod("m_TileColorArray.Array.data[0].g", "1");
	mods += mod("m_TileColorArray.Array.data[0].b", "1");
	mods += mod("m_TileColorArray.Array.data[0].a", "1");
	mods += "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n";
	write_text("user://unity2d_test/TmScene.unity", header + mods);
	UnityImportReport::reset_for_tests();
	UnityImportReport::begin_file("res://TmScene.unity");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/TmScene.unity", warnings);
	UnityImportReport::end_file();
	REQUIRE(root != nullptr);
	const String report = UnityImportReport::build_markdown(false);
	CHECK(report.contains("prefab overrides applied in Tm.prefab"));
	CHECK(report.contains("entry beyond the size of its list"));
	Node2D *layer = Object::cast_to<Node2D>(root->find_child("Tilemap", true, false));
	REQUIRE(layer != nullptr);
	CHECK(int(layer->call("get_cell_source_id", Vector2i(3, -3))) >= 0);
	CHECK(int(layer->call("get_cell_source_id", Vector2i(9, 0))) == -1);
	memdelete(root);
	UnityProject::test_paths.clear();
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D] Sliced sprite becomes a NinePatchRect") {
	prepare_sprite_sheet();
	write_text("user://unity2d_test/Sliced.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Panel", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n  m_DrawMode: 1\n  m_Size: {x: 4, y: 2}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Sliced.unity", warnings);
	REQUIRE(root != nullptr);
	NinePatchRect *np = Object::cast_to<NinePatchRect>(root->find_child("Sprite", true, false));
	REQUIRE(np != nullptr);
	CHECK(np->get_region_rect() == Rect2(32, 16, 32, 16));
	// Border (left 1, bottom 2, right 3, top 4) from the sheet entry.
	CHECK(np->get_patch_margin(SIDE_LEFT) == 1);
	CHECK(np->get_patch_margin(SIDE_BOTTOM) == 2);
	CHECK(np->get_patch_margin(SIDE_RIGHT) == 3);
	CHECK(np->get_patch_margin(SIDE_TOP) == 4);
	// 4 x 2 units at 32 pixels per unit, scaled to 100 pixels per unit; the pivot (0.25, 0.75) stays at the origin.
	CHECK(np->get_size().is_equal_approx(Vector2(128, 64)));
	CHECK(np->get_scale().is_equal_approx(Vector2(3.125, 3.125)));
	CHECK(np->get_position().is_equal_approx(Vector2(-100, -50)));
	memdelete(root);
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D] Point filter mode becomes texture_filter Nearest") {
	prepare_sprite_sheet();
	const String crisp = "user://unity2d_test/crisp.png";
	Ref<Image> img = Image::create_empty(16, 16, false, Image::FORMAT_RGBA8);
	Unity2DConverter::test_textures[crisp] = ImageTexture::create_from_image(img);
	Unity2DConverter::test_guid_paths["cccc"] = crisp;
	write_text(crisp + ".meta",
			"fileFormatVersion: 2\nguid: cccc\nTextureImporter:\n  textureSettings:\n    filterMode: 0\n  spriteMode: 1\n  spritePixelsToUnits: 100\n");
	write_text("user://unity2d_test/Point.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Crisp", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 21300000, guid: cccc, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Point.unity", warnings);
	REQUIRE(root != nullptr);
	Sprite2D *sp = Object::cast_to<Sprite2D>(root->find_child("Sprite", true, false));
	REQUIRE(sp != nullptr);
	CHECK(sp->get_texture_filter() == CanvasItem::TEXTURE_FILTER_NEAREST);
	memdelete(root);
	Unity2DConverter::test_textures.clear();
	Unity2DConverter::test_guid_paths.erase("cccc");
}

TEST_CASE("[SceneTree][Unity2D] URP Light2D and ShadowCaster2D become a point light and an occluder") {
	prepare_sprite_sheet();
	const String l2d = "073797afb82c5a1438f328866b10b3f0";
	const String caster = "7db70e0ea77f5ac47a8f4565a9406397";
	write_text("user://unity2d_test/Lit.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Lamp", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n  - component: {fileID: 14}\n") +
					transform_doc(11, 10, "{x: 2, y: 1, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n"
					"--- !u!114 &13\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " +
					l2d + ", type: 3}\n  m_LightType: 3\n  m_Color: {r: 1, g: 0.5, b: 0.25, a: 1}\n  m_Intensity: 1.5\n  m_PointLightInnerRadius: 1\n  m_PointLightOuterRadius: 4\n"
						  "--- !u!114 &14\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " +
					caster + ", type: 3}\n  m_ShapePath:\n  - {x: -1, y: -1, z: 0}\n  - {x: 1, y: -1, z: 0}\n  - {x: 1, y: 1, z: 0}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Lit.unity", warnings);
	REQUIRE(root != nullptr);
	PointLight2D *light = Object::cast_to<PointLight2D>(root->find_child("Light2D", true, false));
	REQUIRE(light != nullptr);
	CHECK(light->get_energy() == doctest::Approx(1.5));
	CHECK(light->get_color().is_equal_approx(Color(1, 0.5, 0.25)));
	// Outer radius 4 units = 400 pixels; the texture is 256 wide, so its radius of 128 pixels is scaled by 3.125.
	CHECK(light->get_texture_scale() == doctest::Approx(3.125));
	LightOccluder2D *occ = Object::cast_to<LightOccluder2D>(root->find_child("ShadowCaster2D", true, false));
	REQUIRE(occ != nullptr);
	REQUIRE(occ->get_occluder_polygon().is_valid());
	CHECK(occ->get_occluder_polygon()->get_polygon().size() == 3);
	CHECK(occ->get_occluder_polygon()->get_polygon()[0].is_equal_approx(Vector2(-100, 100)));
	memdelete(root);
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D] Light2D falloff strength, shadow softness and parametric radius") {
	prepare_sprite_sheet();
	const String l2d = "073797afb82c5a1438f328866b10b3f0";
	write_text("user://unity2d_test/Lit2.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Lamp", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n"
					"--- !u!114 &13\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " +
					l2d + ", type: 3}\n  m_LightType: 0\n  m_Color: {r: 1, g: 1, b: 1, a: 1}\n  m_Intensity: 1\n  m_ShapeLightParametricRadius: 3\n  m_ShapeLightFalloffSize: 1\n"
						  "  m_FalloffIntensity: 1\n  m_ShadowIntensity: 0.8\n  m_ShadowsEnabled: 1\n  m_ShadowSoftness: 0.9\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Lit2.unity", warnings);
	REQUIRE(root != nullptr);
	PointLight2D *light = Object::cast_to<PointLight2D>(root->find_child("Light2D", true, false));
	REQUIRE(light != nullptr);
	// Radius 3 + falloff 1 = 4 units, like the point light above.
	CHECK(light->get_texture_scale() == doctest::Approx(3.125));
	CHECK(light->get_shadow_filter() == Light2D::SHADOW_FILTER_PCF13);
	Ref<GradientTexture2D> tex = light->get_texture();
	REQUIRE(tex.is_valid());
	// A strong falloff leaves less light halfway to the outer radius than a straight ramp (0.5).
	CHECK(tex->get_gradient()->get_color_at_offset(0.5).r < 0.45);
	memdelete(root);
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D] A Global light becomes the base brightness (CanvasModulate), unlit sprites stay unshaded") {
	prepare_sprite_sheet();
	const String l2d = "073797afb82c5a1438f328866b10b3f0";
	const String body = String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
			go_doc(10, "Sun", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n") +
			transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
			"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Materials:\n  - {fileID: 10754, guid: 0000000000000000f000000000000000, type: 0}\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n"
			"--- !u!114 &13\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " +
			l2d + ", type: 3}\n  m_LightType: 4\n  m_Color: {r: 1, g: 0.5, b: 1, a: 1}\n  m_Intensity: 0.3\n";
	write_text("user://unity2d_test/Global.unity", body);
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Global.unity", warnings);
	REQUIRE(root != nullptr);
	CanvasModulate *cm = Object::cast_to<CanvasModulate>(root->find_child("GlobalLight2D", true, false));
	REQUIRE(cm != nullptr);
	// Gamma project: the factor is used as it is (white 1.0 x 0.3, green 0.5 x 0.3).
	CHECK(cm->get_color().r == doctest::Approx(0.3));
	CHECK(cm->get_color().g == doctest::Approx(0.15));
	Sprite2D *sp = Object::cast_to<Sprite2D>(root->find_child("Sprite", true, false));
	REQUIRE(sp != nullptr);
	Ref<CanvasItemMaterial> mat = sp->get_material();
	REQUIRE(mat.is_valid());
	CHECK(mat->get_light_mode() == CanvasItemMaterial::LIGHT_MODE_UNSHADED);
	memdelete(root);

	Unity2DConverter::test_linear_color_space = true;
	root = UnitySceneConverter::convert_file("user://unity2d_test/Global.unity", warnings);
	REQUIRE(root != nullptr);
	cm = Object::cast_to<CanvasModulate>(root->find_child("GlobalLight2D", true, false));
	REQUIRE(cm != nullptr);
	// Linear project: 0.3 in linear light is 0.3^(1/2.2) on sRGB values.
	CHECK(cm->get_color().r == doctest::Approx(Math::pow(0.3, 1.0 / 2.2)).epsilon(0.001));
	Unity2DConverter::test_linear_color_space = false;
	memdelete(root);
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D] The black lighting base only goes into scenes with a camera, never into prefabs") {
	prepare_sprite_sheet();
	const String l2d = "073797afb82c5a1438f328866b10b3f0";
	auto light_doc = [&](int p_type, const String &p_extra) {
		return String("--- !u!114 &13\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ") + l2d +
				", type: 3}\n  m_LightType: " + itos(p_type) + "\n  m_Color: {r: 1, g: 1, b: 1, a: 1}\n  m_Intensity: 1\n  m_PointLightOuterRadius: 2\n" + p_extra;
	};
	const String head = String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
			go_doc(10, "Lamp", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n") +
			transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
			"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n";
	Vector<String> warnings;
	// Scene without a camera: no base.
	write_text("user://unity2d_test/NoCam.unity", head + light_doc(3, ""));
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/NoCam.unity", warnings);
	REQUIRE(root != nullptr);
	CHECK(root->find_child("GlobalLight2D", true, false) == nullptr);
	memdelete(root);
	// Scene with a camera: black base.
	write_text("user://unity2d_test/Cam.unity", head + "--- !u!1 &20\nGameObject:\n  m_Component:\n  - component: {fileID: 21}\n  - component: {fileID: 22}\n  m_Name: Cam\n"
													   "--- !u!4 &21\nTransform:\n  m_GameObject: {fileID: 20}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Father: {fileID: 0}\n  m_Children: []\n"
													   "--- !u!20 &22\nCamera:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  orthographic: 1\n  orthographic size: 5\n" +
					light_doc(3, ""));
	root = UnitySceneConverter::convert_file("user://unity2d_test/Cam.unity", warnings);
	REQUIRE(root != nullptr);
	CanvasModulate *cm = Object::cast_to<CanvasModulate>(root->find_child("GlobalLight2D", true, false));
	REQUIRE(cm != nullptr);
	CHECK(cm->get_color().is_equal_approx(Color(0, 0, 0, 1)));
	memdelete(root);
	// Prefab with a Global light: no CanvasModulate.
	write_text("user://unity2d_test/Glob.prefab", head + light_doc(4, ""));
	root = UnitySceneConverter::convert_file("user://unity2d_test/Glob.prefab", warnings);
	REQUIRE(root != nullptr);
	CHECK(root->find_child("GlobalLight2D", true, false) == nullptr);
	memdelete(root);
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D] The live Cinemachine camera sets the scene camera and its follow target") {
	prepare_sprite_sheet();
	UnityImportReport::reset_for_tests();
	const String vcam_guid = "45e653bab7fb20e499bda25e1b646fea";
	auto vcam = [&](int p_go, int p_priority, const String &p_size, int p_follow) {
		return String("--- !u!114 &") + itos(p_go + 2) + "\nMonoBehaviour:\n  m_GameObject: {fileID: " + itos(p_go) + "}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " + vcam_guid +
				", type: 3}\n  m_Priority: " + itos(p_priority) + "\n  m_Follow: {fileID: " + itos(p_follow) + "}\n  m_Lens:\n    FieldOfView: 60\n    OrthographicSize: " + p_size + "\n    NearClipPlane: 0.3\n    FarClipPlane: 100\n";
	};
	const String body = String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
			go_doc(10, "Player", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
			transform_doc(11, 10, "{x: 3, y: 2, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
			"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n" +
			go_doc(20, "Main Camera", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
			transform_doc(21, 20, "{x: 0, y: 0, z: -10}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
			"--- !u!20 &22\nCamera:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  orthographic: 1\n  orthographic size: 5\n" +
			go_doc(30, "Live", "  - component: {fileID: 31}\n  - component: {fileID: 32}\n") +
			transform_doc(31, 30, "{x: 5, y: 1, z: -10}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
			vcam(30, 20, "3", 11) +
			go_doc(40, "Backup", "  - component: {fileID: 41}\n  - component: {fileID: 42}\n") +
			transform_doc(41, 40, "{x: -9, y: -9, z: -10}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
			vcam(40, 5, "8", 0);
	write_text("user://unity2d_test/Cine.unity", body);
	UnityImportReport::begin_file("res://Cine.unity");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Cine.unity", warnings);
	UnityImportReport::end_file();
	REQUIRE(root != nullptr);
	Camera2D *cam = Object::cast_to<Camera2D>(root->find_child("Main Camera", true, false));
	REQUIRE(cam != nullptr);
	// The higher priority camera wins: position (5, 1) units = (500, -100) pixels, orthographic size 3.
	CHECK(cam->get_position().is_equal_approx(Vector2(500, -100)));
	const real_t view_h = GLOBAL_GET("display/window/size/viewport_height");
	CHECK(cam->get_zoom().x == doctest::Approx(view_h / 600.0)); // Zoom follows the size 3, not 5 or 8.
	Node *player = root->find_child("Player", true, false);
	REQUIRE(player != nullptr);
	RemoteTransform2D *rt = Object::cast_to<RemoteTransform2D>(player->find_child("CameraFollow", false, false));
	REQUIRE(rt != nullptr);
	CHECK(rt->get_node(rt->get_remote_node()) == cam);
	CHECK(UnityImportReport::build_markdown(true).contains("Cinemachine live virtual camera"));
	// The virtual camera is also a class of the compatibility layer, with its follow target as a field, so that scripts and the
	// run-time follow find it.
	Node *live = root->find_child("Live", true, false);
	REQUIRE(live != nullptr);
	Array infos = live->get_meta("unity_components", Array());
	REQUIRE(infos.size() == 1);
	CHECK(String(Dictionary(infos[0])["script"]) == "CinemachineVirtualCamera.cs");
	Dictionary fields = Dictionary(infos[0])["fields"];
	CHECK(fields.has("m_Follow"));
	CHECK(String(Dictionary(fields["m_Follow"])["__ref"]) == "scene");
	memdelete(root);
	Unity2DConverter::test_textures.clear();
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][Unity2D] The base camera gives the background, overlay and render texture cameras are not the view") {
	prepare_sprite_sheet();
	UnityImportReport::reset_for_tests();
	const String urp_guid = "a79441f348de89743a2939f4d699eac1";
	auto camera = [&](int p_go, const String &p_name, int p_flags, const String &p_color, int p_depth, const String &p_extra) {
		return go_doc(p_go, p_name, "  - component: {fileID: " + itos(p_go + 1) + "}\n  - component: {fileID: " + itos(p_go + 2) + "}\n" + (p_go == 40 ? "  - component: {fileID: 99}\n" : "")) +
				transform_doc(p_go + 1, p_go, "{x: 0, y: 0, z: -10}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
				"--- !u!20 &" + itos(p_go + 2) + "\nCamera:\n  m_GameObject: {fileID: " + itos(p_go) + "}\n  m_Enabled: 1\n  m_ClearFlags: " + itos(p_flags) +
				"\n  m_BackGroundColor: " + p_color + "\n  m_Depth: " + itos(p_depth) + "\n  orthographic: 1\n  orthographic size: 5\n" + p_extra;
	};
	const String overlay_data = String("--- !u!114 &99\nMonoBehaviour:\n  m_GameObject: {fileID: 40}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ") + urp_guid + ", type: 3}\n  m_CameraType: 1\n";
	const String body = String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
			go_doc(10, "Sprite", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
			transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
			"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n" +
			camera(20, "Overlay First", 3, "{r: 1, g: 1, b: 1, a: 0}", -5, "") + // Different object ids below; this one is made an overlay by 99.
			camera(40, "Overlay Camera", 3, "{r: 0, g: 1, b: 0, a: 1}", 5, "") + overlay_data +
			camera(60, "Main Camera", 2, "{r: 0.2, g: 0.4, b: 0.6, a: 0}", 0, "") +
			camera(80, "Texture Camera", 2, "{r: 1, g: 0, b: 0, a: 1}", -1, "  m_TargetTexture: {fileID: 8400000, guid: bbbb, type: 2}\n");
	write_text("user://unity2d_test/Backgrounds.unity", body);
	UnityImportReport::begin_file("res://Backgrounds.unity");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Backgrounds.unity", warnings);
	UnityImportReport::end_file();
	REQUIRE(root != nullptr);
	CHECK(Object::cast_to<Camera2D>(root->find_child("Main Camera", true, false)) != nullptr);
	// A URP overlay camera is a disabled Camera2D (the camera stack draws it), never the view of the scene.
	Camera2D *overlay_camera = Object::cast_to<Camera2D>(root->find_child("Overlay Camera", true, false));
	REQUIRE(overlay_camera != nullptr);
	CHECK_FALSE(overlay_camera->is_enabled());
	CHECK(Object::cast_to<Camera2D>(root->find_child("Texture Camera", true, false)) == nullptr);
	Node *overlay = root->find_child("Overlay Camera", true, false);
	REQUIRE(overlay != nullptr);
	CHECK(bool(Dictionary(overlay->get_meta("unity_camera"))["overlay"]));
	// The camera's own background (clear flags Solid Color): a Camera2D that clears the view with the colour. Unity's alpha 0 of the
	// default camera colour is not applied to a screen. Depth only (3) cannot draw over another base camera here: the camera stays Inherit.
	Camera2D *main_camera = Object::cast_to<Camera2D>(root->find_child("Main Camera", true, false));
	REQUIRE(main_camera != nullptr);
	CHECK(main_camera->get_background_mode() == Camera2D::BACKGROUND_COLOR);
	CHECK(main_camera->get_background_color().is_equal_approx(Color(0.2, 0.4, 0.6, 1)));
	CHECK(overlay_camera->get_background_mode() == Camera2D::BACKGROUND_INHERIT);
	Camera2D *first_camera = Object::cast_to<Camera2D>(root->find_child("Overlay First", true, false));
	REQUIRE(first_camera != nullptr);
	CHECK(first_camera->get_background_mode() == Camera2D::BACKGROUND_INHERIT);
	CHECK(root->find_child("CameraBackground", true, false) == nullptr);
	// Every object is on its Unity layer (3 here) for the culling masks of cameras.
	CanvasItem *sprite_item = Object::cast_to<CanvasItem>(root->find_child("Sprite", true, false));
	REQUIRE(sprite_item != nullptr);
	CHECK(sprite_item->get_visibility_layer() == (1u << 3));
	memdelete(root);
	Unity2DConverter::test_textures.clear();
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][Unity2D] 3D cameras keep their clear flags as the camera background") {
	UnityImportReport::reset_for_tests();
	auto camera = [&](int p_go, const String &p_name, int p_flags, const String &p_color, const String &p_extra) {
		return go_doc(p_go, p_name, "  - component: {fileID: " + itos(p_go + 1) + "}\n  - component: {fileID: " + itos(p_go + 2) + "}\n") +
				transform_doc(p_go + 1, p_go, "{x: 0, y: 0, z: -10}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
				"--- !u!20 &" + itos(p_go + 2) + "\nCamera:\n  m_GameObject: {fileID: " + itos(p_go) + "}\n  m_Enabled: 1\n  m_ClearFlags: " + itos(p_flags) +
				"\n  m_BackGroundColor: " + p_color + "\n  m_Depth: " + itos(p_go) + "\n" + p_extra;
	};
	write_text("user://unity2d_test/Cameras3D.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Mesh", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!33 &12\nMeshFilter:\n  m_GameObject: {fileID: 10}\n  m_Mesh: {fileID: 10202, guid: 0000000000000000e000000000000000, type: 0}\n"
					"--- !u!23 &13\nMeshRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Materials: []\n" +
					camera(20, "Sky Camera", 1, "{r: 0.1, g: 0.2, b: 0.3, a: 0}", "") +
					camera(40, "Color Camera", 2, "{r: 0.4, g: 0.5, b: 0.6, a: 0}", "") +
					camera(60, "Depth Camera", 3, "{r: 1, g: 1, b: 1, a: 1}", "") +
					camera(80, "Texture Camera", 2, "{r: 1, g: 0, b: 0, a: 0.25}", "  m_TargetTexture: {fileID: 8400000, guid: bbbb, type: 2}\n"));
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Cameras3D.unity", warnings);
	REQUIRE(root != nullptr);
	Camera3D *sky = Object::cast_to<Camera3D>(root->find_child("Sky Camera", true, false));
	Camera3D *color = Object::cast_to<Camera3D>(root->find_child("Color Camera", true, false));
	Camera3D *depth = Object::cast_to<Camera3D>(root->find_child("Depth Camera", true, false));
	Camera3D *texture = Object::cast_to<Camera3D>(root->find_child("Texture Camera", true, false));
	REQUIRE(sky != nullptr);
	REQUIRE(color != nullptr);
	REQUIRE(depth != nullptr);
	REQUIRE(texture != nullptr);
	CHECK(sky->get_background_mode() == Camera3D::BACKGROUND_SKY);
	CHECK(sky->get_background_color().is_equal_approx(Color(0.1, 0.2, 0.3, 1)));
	CHECK(color->get_background_mode() == Camera3D::BACKGROUND_COLOR);
	CHECK(color->get_background_color().is_equal_approx(Color(0.4, 0.5, 0.6, 1)));
	// Depth only on a base camera: nothing to draw over here, so the camera is cleared as before (flags kept in meta).
	CHECK(depth->get_background_mode() == Camera3D::BACKGROUND_INHERIT);
	CHECK(int(Dictionary(depth->get_meta("unity_camera"))["clear_flags"]) == 3);
	// A camera that renders into a texture keeps the alpha of its colour: the texture can carry it.
	CHECK(texture->get_background_mode() == Camera3D::BACKGROUND_COLOR);
	CHECK(texture->get_background_color().is_equal_approx(Color(1, 0, 0, 0.25)));
	memdelete(root);
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][Unity2D] A scene with meshes stays 3D") {
	UnityImportReport::reset_for_tests();
	write_text("user://unity2d_test/Mixed.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Both", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n  - component: {fileID: 14}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!33 &12\nMeshFilter:\n  m_GameObject: {fileID: 10}\n  m_Mesh: {fileID: 10202, guid: 0000000000000000e000000000000000, type: 0}\n"
					"--- !u!23 &13\nMeshRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Materials: []\n"
					"--- !u!212 &14\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Mixed.unity", warnings);
	REQUIRE(root != nullptr);
	CHECK(Object::cast_to<Node3D>(root) != nullptr);
	CHECK_FALSE(root->has_meta("_unity_2d"));
	bool reported = false;
	for (const String &w : warnings) {
		reported = reported || w.contains("mixes 3D meshes and 2D");
	}
	CHECK(reported);
	memdelete(root);
}

TEST_CASE("[Unity2D] Sorting layers of the Unity project become a project setting") {
	const String dir = ProjectSettings::get_singleton()->globalize_path("user://unity2d_project");
	DirAccess::make_dir_recursive_absolute(dir.path_join("Assets"));
	DirAccess::make_dir_recursive_absolute(dir.path_join("ProjectSettings"));
	write_text(dir.path_join("ProjectSettings/ProjectVersion.txt"), "m_EditorVersion: 6000.5.8f1\n");
	write_text(dir.path_join("ProjectSettings/TagManager.asset"),
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!78 &1\nTagManager:\n  m_SortingLayers:\n"
			"  - name: Default\n    uniqueID: 0\n    locked: 0\n  - name: Background\n    uniqueID: 7\n    locked: 0\n  - name: Foreground\n    uniqueID: 5\n    locked: 0\n"
			"  layers:\n  - Default\n  - TransparentFX\n  - Ignore Raycast\n  - \n  - Water\n  - UI\n  - \n  - \n  - Enemies\n  - Player\n");
	// A collision matrix where layer 0 and layer 1 do not collide (rows are 32 little endian words in hex).
	String rows;
	for (int i = 0; i < 32; i++) {
		const uint32_t v = i == 0 ? 0xFFFFFFFDu : i == 1 ? 0xFFFFFFFEu
														 : 0xFFFFFFFFu;
		for (int b = 0; b < 4; b++) {
			rows += String::num_int64((v >> (8 * b)) & 0xFF, 16).lpad(2, "0");
		}
	}
	write_text(dir.path_join("ProjectSettings/Physics2DSettings.asset"), "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!19 &1\nPhysics2DSettings:\n  m_LayerCollisionMatrix: " + rows + "\n");
	DirAccess::remove_file_or_error(dir.path_join("project.godot")); // Left over from an earlier run.
	REQUIRE(UnityProject::prepare_godot_project(dir) == OK);
	Ref<FileAccess> f = FileAccess::open(dir.path_join("project.godot"), FileAccess::READ);
	REQUIRE(f.is_valid());
	const String text = f->get_as_text();
	CHECK(text.contains("[rendering]"));
	CHECK(text.contains("2d/sorting/layers=PackedStringArray(\"Default\", \"Background\", \"Foreground\")"));
	// Layer names for LayerMask.NameToLayer and GetMask (index 8 is layer_9), the matrix for run-time layer changes.
	CHECK(text.contains("[layer_names]"));
	CHECK(text.contains("2d_physics/layer_9=\"Enemies\""));
	CHECK(text.contains("3d_physics/layer_10=\"Player\""));
	CHECK(text.contains("layer_matrix_2d=PackedInt32Array(-3, -2, -1,"));
}

TEST_CASE("[SceneTree][Unity2D] The 2D layer collision matrix becomes collision masks") {
	DirAccess::make_dir_recursive_absolute("user://unity2d_matrix/Assets");
	DirAccess::make_dir_recursive_absolute("user://unity2d_matrix/ProjectSettings");
	write_text("user://unity2d_matrix/ProjectSettings/Physics2DSettings.asset",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!19 &1\nPhysics2DSettings:\n  m_LayerCollisionMatrix: ffffffffffffffffffffffffdffffffffffffffff7ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff\n");
	write_text("user://unity2d_matrix/Assets/Level.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Player", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n  - component: {fileID: 14}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!50 &13\nRigidbody2D:\n  m_GameObject: {fileID: 10}\n  m_BodyType: 0\n  m_Mass: 1\n"
					"--- !u!61 &14\nBoxCollider2D:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_IsTrigger: 0\n  m_Size: {x: 1, y: 1}\n  m_Offset: {x: 0, y: 0}\n");
	UnityPhysicsConverter::reset_layer_matrices();
	// The editor import uses res:// paths: the project folder is "res://", not "res:/".
	CHECK(UnityPhysicsConverter::project_dir_of("res://Assets/Scenes/Level.unity") == "res://");
	CHECK(UnityPhysicsConverter::project_dir_of("res://Assets/Scenes/Level.unity").path_join("ProjectSettings/Physics2DSettings.asset") == "res://ProjectSettings/Physics2DSettings.asset");
	CHECK(UnityPhysicsConverter::project_dir_of("user://game/Assets/Level.unity") == "user://game");
	UnityImportReport::reset_for_tests();
	UnityImportReport::begin_file("matrix");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_matrix/Assets/Level.unity", warnings);
	UnityImportReport::end_file();
	CHECK_MESSAGE(UnityImportReport::build_markdown(false).contains("2D layer collision matrix converted ("), "The report names the matrix.");
	REQUIRE(root != nullptr);
	RigidBody2D *body = Object::cast_to<RigidBody2D>(root->find_child("Player", true, false));
	REQUIRE(body != nullptr);
	CHECK(body->get_collision_layer() == (1u << 3));
	CHECK_MESSAGE(body->get_collision_mask() == 0xFFFFFFDFu, "Layer 3 does not collide with layer 5.");
	memdelete(root);
	UnityPhysicsConverter::reset_layer_matrices();
}

TEST_CASE("[SceneTree][Unity2D] A prefab instance that overrides the layer changes the collision layer of its body") {
	DirAccess::make_dir_recursive_absolute("user://unity2d_layerover");
	UnityProject::test_paths["pppp"] = "user://unity2d_layerover/Body.prefab";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	write_text("user://unity2d_layerover/Body.prefab",
			header + go_doc(100, "Crate", "  - component: {fileID: 101}\n  - component: {fileID: 103}\n  - component: {fileID: 104}\n") +
					transform_doc(101, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!50 &103\nRigidbody2D:\n  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Mass: 1\n"
					"--- !u!61 &104\nBoxCollider2D:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_IsTrigger: 0\n  m_Size: {x: 1, y: 1}\n  m_Offset: {x: 0, y: 0}\n");
	write_text("user://unity2d_layerover/Level.unity",
			header +
					"--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					"    - target: {fileID: 100, guid: pppp, type: 3}\n      propertyPath: m_Layer\n      value: 5\n      objectReference: {fileID: 0}\n"
					"    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_layerover/Level.unity", warnings);
	REQUIRE(root != nullptr);
	RigidBody2D *body = Object::cast_to<RigidBody2D>(root->find_child("Crate", true, false));
	REQUIRE(body != nullptr);
	CHECK(body->get_collision_layer() == (1u << 5));
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][Unity2D] Sprite Masks: masked sprites get a shader, the mask is a hidden sprite with its settings") {
	prepare_sprite_sheet();
	write_text("user://unity2d_test/Mask.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Overlay", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n  m_MaskInteraction: 1\n" +
					go_doc(20, "Outside", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					transform_doc(21, 20, "{x: 1, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &22\nSpriteRenderer:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n  m_MaskInteraction: 2\n" +
					go_doc(30, "Window", "  - component: {fileID: 31}\n  - component: {fileID: 32}\n") +
					transform_doc(31, 30, "{x: 2, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!331 &32\nSpriteMask:\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n  m_AlphaCutoff: 0.4\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Mask.unity", warnings);
	REQUIRE(root != nullptr);
	Sprite2D *inside = Object::cast_to<Sprite2D>(root->find_child("Sprite", true, false));
	REQUIRE(inside != nullptr);
	CHECK(inside->is_visible());
	Ref<ShaderMaterial> inside_mat = inside->get_material();
	REQUIRE(inside_mat.is_valid());
	CHECK(inside_mat->get_shader()->get_code().contains("COLOR.a *= inside;"));
	CHECK((int)inside->get_meta("unity_mask_interaction") == 1);
	Node *window_go = root->find_child("Window", true, false);
	REQUIRE(window_go != nullptr);
	Sprite2D *mask = Object::cast_to<Sprite2D>(window_go->find_child("Sprite Mask", true, false));
	REQUIRE(mask != nullptr);
	CHECK_FALSE(mask->is_visible());
	CHECK(mask->has_meta("unity_sprite_mask"));
	CHECK((double)Dictionary(mask->get_meta("unity_sprite_mask"))["alpha_cutoff"] == doctest::Approx(0.4));
	Node *outside_go = root->find_child("Outside", true, false);
	REQUIRE(outside_go != nullptr);
	Sprite2D *outside = Object::cast_to<Sprite2D>(outside_go->find_child("Sprite", true, false));
	REQUIRE(outside != nullptr);
	CHECK(outside->is_visible());
	Ref<ShaderMaterial> outside_mat = outside->get_material();
	REQUIRE(outside_mat.is_valid());
	CHECK(outside_mat->get_shader()->get_code().contains("1.0 - inside"));
	memdelete(root);
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[Unity2D] The summary report lists no file names") {
	UnityImportReport::reset_for_tests();
	UnityImportReport::begin_file("res://Secret.unity");
	UnityImportReport::count("converted:prefab overrides applied in Hero.prefab");
	UnityImportReport::count("texture:sprite sheet shrunk by Maximum Texture Size 2048 (rects scaled): Face.png 4096x4096 -> 2048x2048");
	UnityImportReport::end_file();
	UnityImportReport::begin_file("res://Other.unity");
	UnityImportReport::count("converted:prefab overrides applied in Villain.prefab");
	UnityImportReport::count("converted:zero axis (in " + UnityImportReport::mark("Evil Lord Big Room.unity") + ")");
	UnityImportReport::end_file();
	const String summary = UnityImportReport::build_markdown(true);
	CHECK_FALSE(summary.contains("Hero"));
	CHECK_FALSE(summary.contains("Villain"));
	CHECK_FALSE(summary.contains("Face.png"));
	CHECK_FALSE(summary.contains("Evil"));
	CHECK_FALSE(summary.contains("Lord"));
	CHECK(summary.contains("zero axis (in <name>)"));
	CHECK(UnityImportReport::build_markdown(false).contains("zero axis (in Evil Lord Big Room.unity)"));
	CHECK(summary.contains("prefab overrides applied in <file>"));
	CHECK(summary.contains("| 2 | 2 | prefab overrides applied in <file> |"));
	UnityImportReport::reset_for_tests();
}

} // namespace TestUnity2D
