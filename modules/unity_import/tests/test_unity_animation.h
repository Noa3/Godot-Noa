/**************************************************************************/
/*  test_unity_animation.h                                                */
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

#include "../unity_animation_converter.h"
#include "../unity_import_report.h"
#include "test_unity_2d.h"

#include "scene/animation/animation_blend_tree.h"
#include "scene/animation/animation_node_state_machine.h"
#include "scene/animation/animation_player.h"
#include "scene/animation/animation_tree.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

#include "modules/unity_api/animators.h"

namespace TestUnityAnimation {

using TestUnity2D::go_doc;
using TestUnity2D::prepare_sprite_sheet;
using TestUnity2D::transform_doc;
using TestUnity2D::write_text;

TEST_CASE("[Unity2D][Animation] Condition expressions") {
	Array conditions;
	conditions.push_back(UnityYAML::parse_map("m_ConditionMode: 3\nm_ConditionEvent: speed\nm_EventTreshold: 0.5\n"));
	conditions.push_back(UnityYAML::parse_map("m_ConditionMode: 2\nm_ConditionEvent: grounded\nm_EventTreshold: 0\n"));
	CHECK(UnityAnimationConverter::condition_expression(conditions) == "speed > 0.5 and not grounded");
	CHECK(UnityAnimationConverter::condition_expression(Array()) == "");
	CHECK(UnityAnimationConverter::variable_name("Is Grounded") == "Is_Grounded");
	CHECK(UnityAnimationConverter::variable_name("2fast") == "_fast");
}

TEST_CASE("[SceneTree][Unity2D][Animation] Animator with clips, sprite swaps and a state machine") {
	prepare_sprite_sheet();
	Unity2DConverter::test_guid_paths["cccc"] = "user://unity2d_test/Hero.controller";
	Unity2DConverter::test_guid_paths["dddd"] = "user://unity2d_test/Idle.anim";
	Unity2DConverter::test_guid_paths["eeee"] = "user://unity2d_test/Run.anim";
	const String sprite_ref = "{fileID: 100, guid: aaaa, type: 3}";
	write_text("user://unity2d_test/Idle.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: Idle\n"
			"  m_PositionCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: {x: 0, y: 0, z: 0}, outSlope: {x: 0, y: 0, z: 0}}\n      - {time: 1, value: {x: 1, y: 2, z: 0}, outSlope: {x: 0, y: 0, z: 0}}\n    path: Arm\n"
			"  m_PPtrCurves:\n  - curve:\n    - {time: 0, value: " +
					sprite_ref + "}\n    - {time: 0.5, value: " + sprite_ref + "}\n    attribute: m_Sprite\n    path: \n    classID: 212\n"
																			   "  m_FloatCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: 1, outSlope: Infinity}\n      - {time: 1, value: 0, outSlope: Infinity}\n    attribute: m_IsActive\n    path: Arm\n    classID: 1\n"
																			   "  - curve:\n      m_Curve:\n      - {time: 0, value: 1, outSlope: 0}\n    attribute: m_SomeScriptField\n    path: \n    classID: 114\n"
																			   "  - curve:\n      m_Curve:\n      - {time: 0, value: 0}\n      - {time: 1, value: 1}\n    attribute: m_Alpha\n    path: Arm\n    classID: 225\n"
																			   "  - curve:\n      m_Curve:\n      - {time: 0, value: 0}\n    attribute: m_LocalScale.z\n    path: Arm\n    classID: 4\n"
																			   "  m_Events:\n  - {time: 0.5, functionName: Step}\n"
																			   "  m_AnimationClipSettings:\n    m_StartTime: 0\n    m_StopTime: 1\n    m_LoopTime: 1\n");
	write_text("user://unity2d_test/Run.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: Run\n"
			"  m_EulerCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: {x: 0, y: 0, z: 0}}\n      - {time: 0.4, value: {x: 0, y: 0, z: 90}}\n    path: Arm\n"
			"  m_AnimationClipSettings:\n    m_StopTime: 0.4\n    m_LoopTime: 0\n");
	write_text("user://unity2d_test/Hero.controller",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Hero\n"
			"  m_AnimatorParameters:\n  - m_Name: speed\n    m_Type: 1\n    m_DefaultFloat: 0\n  m_AnimatorLayers:\n  - serializedVersion: 5\n    m_Name: Base Layer\n    m_StateMachine: {fileID: 1100}\n"
			"--- !u!1107 &1100\nAnimatorStateMachine:\n  m_Name: Base Layer\n  m_ChildStates:\n  - serializedVersion: 1\n    m_State: {fileID: 1101}\n    m_Position: {x: 10, y: 20, z: 0}\n"
			"  - serializedVersion: 1\n    m_State: {fileID: 1102}\n    m_Position: {x: 30, y: 20, z: 0}\n  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: 1101}\n"
			"--- !u!1102 &1101\nAnimatorState:\n  m_Name: Idle\n  m_Speed: 1\n  m_Transitions:\n  - {fileID: 1201}\n  m_Motion: {fileID: 7400000, guid: dddd, type: 2}\n"
			"--- !u!1102 &1102\nAnimatorState:\n  m_Name: Run\n  m_Speed: 1\n  m_Transitions: []\n  m_Motion: {fileID: 7400000, guid: eeee, type: 2}\n"
			"--- !u!1101 &1201\nAnimatorStateTransition:\n  m_Conditions:\n  - {m_ConditionMode: 3, m_ConditionEvent: speed, m_EventTreshold: 0.1}\n  m_DstStateMachine: {fileID: 0}\n  m_DstState: {fileID: 1102}\n"
			"  m_HasExitTime: 0\n  m_TransitionDuration: 0.25\n  m_HasFixedDuration: 1\n");
	write_text("user://unity2d_test/Anim.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Hero", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 21}") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: " + sprite_ref + "\n"
																																 "--- !u!95 &13\nAnimator:\n  m_GameObject: {fileID: 10}\n  m_Controller: {fileID: 9100000, guid: cccc, type: 2}\n" +
					go_doc(20, "Arm", "  - component: {fileID: 21}\n") +
					transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]"));
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Anim.unity", warnings);
	REQUIRE(root != nullptr);
	Node *hero = root->find_child("Hero", true, false);
	REQUIRE(hero != nullptr);
	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(hero->find_child("AnimationPlayer", false, false));
	REQUIRE(player != nullptr);
	CHECK(player->get_root_node() == NodePath(".."));

	Ref<Animation> idle = player->get_animation("Idle");
	REQUIRE(idle.is_valid());
	CHECK(idle->get_length() == doctest::Approx(1.0));
	CHECK(idle->get_loop_mode() == Animation::LOOP_LINEAR);
	const int pos_track = idle->find_track(NodePath("Arm:position"), Animation::TYPE_VALUE);
	REQUIRE(pos_track >= 0);
	CHECK(idle->track_get_key_count(pos_track) == 2);
	CHECK(Vector2(idle->track_get_key_value(pos_track, 1)).is_equal_approx(Vector2(100, -200))); // Pixels, y down.
	const int tex_track = idle->find_track(NodePath("Sprite:texture"), Animation::TYPE_VALUE);
	REQUIRE(tex_track >= 0);
	CHECK(idle->value_track_get_update_mode(tex_track) == Animation::UPDATE_DISCRETE);
	CHECK(idle->track_get_key_count(tex_track) == 2);
	CHECK(Object::cast_to<AtlasTexture>(Object::cast_to<Object>(idle->track_get_key_value(tex_track, 0))) != nullptr);
	// A CanvasGroup's alpha is the node's modulate alpha (uGUI panels fade with it); a depth scale curve is silently dropped.
	const int alpha_track = idle->find_track(NodePath("Arm:modulate:a"), Animation::TYPE_VALUE);
	REQUIRE(alpha_track >= 0);
	CHECK(double(idle->track_get_key_value(alpha_track, 1)) == doctest::Approx(1.0));
	CHECK(idle->find_track(NodePath("Arm:scale:z"), Animation::TYPE_VALUE) < 0);
	const int vis_track = idle->find_track(NodePath("Arm:visible"), Animation::TYPE_VALUE);
	REQUIRE(vis_track >= 0);
	CHECK(idle->track_get_interpolation_type(vis_track) == Animation::INTERPOLATION_NEAREST);
	// Events go to the relay child, which passes them to the scripts of the object (name and the three parameters).
	const int event_track = idle->find_track(NodePath("UnityAnimationEvents"), Animation::TYPE_METHOD);
	REQUIRE(event_track >= 0);
	CHECK(hero->has_node(NodePath("UnityAnimationEvents")));
	CHECK(StringName(Dictionary(idle->track_get_key_value(event_track, 0))["method"]) == StringName("fire"));
	CHECK(Array(Dictionary(idle->track_get_key_value(event_track, 0))["args"]).size() == 4);

	Ref<Animation> run = player->get_animation("Run");
	REQUIRE(run.is_valid());
	CHECK(run->get_loop_mode() == Animation::LOOP_NONE);
	const int rot_track = run->find_track(NodePath("Arm:rotation"), Animation::TYPE_VALUE);
	REQUIRE(rot_track >= 0);
	CHECK(double(run->track_get_key_value(rot_track, 1)) == doctest::Approx(-Math::PI / 2)); // Unity z 90 degrees, y flipped.

	AnimationTree *tree = Object::cast_to<AnimationTree>(hero->find_child("AnimationTree", false, false));
	REQUIRE(tree != nullptr);
	CHECK(tree->get_animation_player() == NodePath("../AnimationPlayer"));
	if (ClassDB::can_instantiate("AnimatorVariables")) {
		CHECK(tree->get_advance_expression_base_node() == NodePath("../AnimatorVariables"));
		Node *vars = hero->get_node_or_null(NodePath("AnimatorVariables"));
		REQUIRE(vars != nullptr);
		CHECK(vars->get("speed").operator double() == doctest::Approx(0.0)); // Default of the parameter.
	} else {
		CHECK(tree->get_advance_expression_base_node() == NodePath(".."));
	}
	Ref<AnimationNodeStateMachine> sm = tree->get_root_animation_node();
	REQUIRE(sm.is_valid());
	CHECK(sm->has_node("Idle"));
	CHECK(sm->has_node("Run"));
	CHECK(sm->has_transition("Start", "Idle"));
	REQUIRE(sm->has_transition("Idle", "Run"));
	bool found = false;
	for (int i = 0; i < sm->get_transition_count(); i++) {
		if (sm->get_transition_from(i) == "Idle" && sm->get_transition_to(i) == "Run") {
			Ref<AnimationNodeStateMachineTransition> t = sm->get_transition(i);
			CHECK(t->get_advance_expression() == "speed > 0.1");
			CHECK(t->get_xfade_time() == doctest::Approx(0.25));
			CHECK(t->get_switch_mode() == AnimationNodeStateMachineTransition::SWITCH_MODE_IMMEDIATE);
			found = true;
		}
	}
	CHECK(found);
	Array params = tree->get_meta("unity_animator_parameters");
	REQUIRE(params.size() == 1);
	CHECK(String(Dictionary(params[0])["name"]) == "speed");

	// Playing: the machine leaves Start for the default state and plays its clip.
	SceneTree::get_singleton()->get_root()->add_child(root);
	tree->advance(0.1);
	tree->advance(0.1);
	Ref<AnimationNodeStateMachinePlayback> playback = tree->get("parameters/playback");
	REQUIRE(playback.is_valid());
	CHECK(playback->get_current_node() == StringName("Idle"));
	memdelete(root);
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D][Animation] State names Godot cannot take are made valid and stay findable") {
	prepare_sprite_sheet();
	Unity2DConverter::test_guid_paths["ffff"] = "user://unity2d_test/Names.controller";
	write_text("user://unity2d_test/Names.controller",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Names\n"
			"  m_AnimatorParameters: []\n  m_AnimatorLayers:\n  - serializedVersion: 5\n    m_Name: Base Layer\n    m_StateMachine: {fileID: 1100}\n"
			"--- !u!1107 &1100\nAnimatorStateMachine:\n  m_Name: Base Layer\n  m_ChildStates:\n"
			"  - m_State: {fileID: 1101}\n    m_Position: {x: 0, y: 0, z: 0}\n  - m_State: {fileID: 1102}\n    m_Position: {x: 0, y: 0, z: 0}\n"
			"  - m_State: {fileID: 1103}\n    m_Position: {x: 0, y: 0, z: 0}\n  - m_State: {fileID: 1104}\n    m_Position: {x: 0, y: 0, z: 0}\n"
			"  m_ChildStateMachines:\n  - m_StateMachine: {fileID: 1200}\n    m_Position: {x: 0, y: 0, z: 0}\n"
			"  m_AnyStateTransitions:\n  - {fileID: 1301}\n  m_DefaultState: {fileID: 1101}\n"
			"--- !u!1107 &1200\nAnimatorStateMachine:\n  m_Name: Sub\n  m_ChildStates:\n  - m_State: {fileID: 1201}\n    m_Position: {x: 0, y: 0, z: 0}\n  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_DefaultState: {fileID: 1201}\n"
			"--- !u!1102 &1101\nAnimatorState:\n  m_Name: Idle\n  m_Transitions:\n  - {fileID: 1302}\n  m_Motion: {fileID: 0}\n"
			"--- !u!1102 &1102\nAnimatorState:\n  m_Name: Idle\n  m_Transitions: []\n  m_Motion: {fileID: 0}\n"
			"--- !u!1102 &1103\nAnimatorState:\n  m_Name: Start\n  m_Transitions: []\n  m_Motion: {fileID: 0}\n"
			"--- !u!1102 &1104\nAnimatorState:\n  m_Name: End\n  m_Transitions: []\n  m_Motion: {fileID: 0}\n"
			"--- !u!1102 &1201\nAnimatorState:\n  m_Name: Idle\n  m_Transitions: []\n  m_Motion: {fileID: 0}\n"
			"--- !u!1101 &1301\nAnimatorStateTransition:\n  m_Conditions: []\n  m_DstStateMachine: {fileID: 0}\n  m_DstState: {fileID: 1103}\n  m_HasExitTime: 0\n"
			"--- !u!1101 &1302\nAnimatorStateTransition:\n  m_Conditions: []\n  m_DstStateMachine: {fileID: 1200}\n  m_DstState: {fileID: 0}\n  m_HasExitTime: 0\n");
	write_text("user://unity2d_test/Names.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Hero", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n"
					"--- !u!95 &13\nAnimator:\n  m_GameObject: {fileID: 10}\n  m_Controller: {fileID: 9100000, guid: ffff, type: 2}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Names.unity", warnings);
	REQUIRE(root != nullptr);
	AnimationTree *tree = Object::cast_to<AnimationTree>(root->find_child("AnimationTree", true, false));
	REQUIRE(tree != nullptr);
	Ref<AnimationNodeStateMachine> sm = tree->get_root_animation_node();
	REQUIRE(sm.is_valid());
	CHECK(sm->has_node("Idle"));
	CHECK(sm->has_node("Idle_2")); // The second state of that name.
	CHECK(sm->has_node("Start state")); // "Start" and "End" are the machine's own nodes.
	CHECK(sm->has_node("End state"));
	CHECK(sm->has_node("Sub.Idle")); // The sub machine's state, no "/" in the name.
	CHECK(sm->has_transition("Idle", "Sub.Idle")); // Into the sub machine = its entry state.
	CHECK(sm->has_transition("Idle_2", "Start state")); // Any State reaches the renamed state.
	REQUIRE(tree->has_meta("unity_state_names"));
	Dictionary names = tree->get_meta("unity_state_names");
	CHECK(String(names["Start state"]) == "Start");
	CHECK(String(names["Sub.Idle"]) == "Idle");
	memdelete(root);
	Unity2DConverter::test_guid_paths.clear();
}

TEST_CASE("[SceneTree][Unity2D][Animation] A controller with a blend tree, a clip state, an empty state and two layers plays") {
	prepare_sprite_sheet();
	Unity2DConverter::test_guid_paths["gggg"] = "user://unity2d_test/Layers.controller";
	Unity2DConverter::test_guid_paths["hhhh"] = "user://unity2d_test/Walk.anim";
	write_text("user://unity2d_test/Walk.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: Walk\n"
			"  m_EulerCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: {x: 0, y: 0, z: 0}}\n      - {time: 0.4, value: {x: 0, y: 0, z: 90}}\n    path: \n"
			"  m_AnimationClipSettings:\n    m_StopTime: 0.4\n    m_LoopTime: 1\n");
	write_text("user://unity2d_test/Layers.controller",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Layers\n"
			"  m_AnimatorParameters:\n  - m_Name: x\n    m_Type: 1\n    m_DefaultFloat: 0\n  - m_Name: y\n    m_Type: 1\n    m_DefaultFloat: 0\n"
			"  m_AnimatorLayers:\n  - serializedVersion: 5\n    m_Name: Base Layer\n    m_StateMachine: {fileID: 1100}\n    m_DefaultWeight: 0\n"
			"  - serializedVersion: 5\n    m_Name: Arms\n    m_StateMachine: {fileID: 1500}\n    m_DefaultWeight: 1\n    m_BlendingMode: 0\n    m_Mask: {fileID: 0}\n"
			"--- !u!1107 &1100\nAnimatorStateMachine:\n  m_Name: Base Layer\n  m_ChildStates:\n"
			"  - m_State: {fileID: 1101}\n    m_Position: {x: 0, y: 0, z: 0}\n  - m_State: {fileID: 1102}\n    m_Position: {x: 0, y: 0, z: 0}\n  - m_State: {fileID: 1103}\n    m_Position: {x: 0, y: 0, z: 0}\n"
			"  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: 1101}\n"
			"--- !u!1102 &1101\nAnimatorState:\n  m_Name: Walk\n  m_Transitions: []\n  m_Motion: {fileID: 1201}\n"
			"--- !u!1102 &1102\nAnimatorState:\n  m_Name: Hit\n  m_Transitions: []\n  m_Motion: {fileID: 7400000, guid: hhhh, type: 2}\n"
			"--- !u!1102 &1103\nAnimatorState:\n  m_Name: Nothing\n  m_Transitions: []\n  m_Motion: {fileID: 0}\n"
			"--- !u!206 &1201\nBlendTree:\n  m_Name: Blend\n  m_Childs:\n  - m_Motion: {fileID: 7400000, guid: hhhh, type: 2}\n    m_Position: {x: 0, y: 1}\n    m_Threshold: 0\n"
			"  - m_Motion: {fileID: 7400000, guid: hhhh, type: 2}\n    m_Position: {x: 1, y: 0}\n    m_Threshold: 0\n"
			"  m_BlendParameter: x\n  m_BlendParameterY: y\n  m_BlendType: 1\n"
			"--- !u!1107 &1500\nAnimatorStateMachine:\n  m_Name: Arms\n  m_ChildStates:\n  - m_State: {fileID: 1501}\n    m_Position: {x: 0, y: 0, z: 0}\n"
			"  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: 1502}\n"
			"--- !u!1102 &1501\nAnimatorState:\n  m_Name: Wave\n  m_Transitions: []\n  m_Motion: {fileID: 7400000, guid: hhhh, type: 2}\n");
	write_text("user://unity2d_test/Layers.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Hero", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n"
					"--- !u!95 &13\nAnimator:\n  m_GameObject: {fileID: 10}\n  m_Controller: {fileID: 9100000, guid: gggg, type: 2}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Layers.unity", warnings);
	REQUIRE(root != nullptr);
	AnimationTree *tree = Object::cast_to<AnimationTree>(root->find_child("AnimationTree", true, false));
	REQUIRE(tree != nullptr);
	SceneTree::get_singleton()->get_root()->add_child(root);
	tree->advance(0.1);
	tree->advance(0.1);
	Ref<AnimationNodeStateMachinePlayback> playback = tree->get("parameters/Layer0/playback");
	REQUIRE(playback.is_valid());
	CHECK(playback->get_current_node() == StringName("Walk"));
	Ref<AnimationNodeStateMachinePlayback> arms = tree->get("parameters/Layer1/playback");
	if (arms.is_valid()) {
		CHECK(arms->get_current_node() == StringName("Wave"));
	}
	memdelete(root);
	Unity2DConverter::test_guid_paths.clear();
}

TEST_CASE("[SceneTree][Unity2D][Animation] A layered character swaps sprites through a blend tree below ten further layers") {
	prepare_sprite_sheet();
	Ref<Image> img = Image::create_empty(64, 32, false, Image::FORMAT_RGBA8);
	const String second_path = "user://unity2d_test/hero_b.png";
	Unity2DConverter::test_textures[second_path] = ImageTexture::create_from_image(img);
	Unity2DConverter::test_guid_paths["aaac"] = second_path;
	write_text(second_path + ".meta",
			"fileFormatVersion: 2\nguid: aaac\nTextureImporter:\n  spriteMode: 2\n  spritePixelsToUnits: 32\n  spriteSheet:\n    sprites:\n"
			"    - serializedVersion: 2\n      name: hero_b\n      rect:\n        serializedVersion: 2\n        x: 0\n        y: 0\n        width: 16\n        height: 16\n"
			"      alignment: 9\n      pivot: {x: 0.5, y: 0.5}\n      border: {x: 0, y: 0, z: 0, w: 0}\n      internalID: 200\n");
	Unity2DConverter::test_guid_paths["gggg"] = "user://unity2d_test/Chars.controller";
	Unity2DConverter::test_guid_paths["hhhh"] = "user://unity2d_test/Step.anim";
	write_text("user://unity2d_test/Step.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: Step\n"
			"  m_PPtrCurves:\n  - curve:\n    - {time: 0, value: {fileID: 100, guid: aaaa, type: 3}}\n    - {time: 0.1, value: {fileID: 200, guid: aaac, type: 3}}\n    attribute: m_Sprite\n    path: \n    classID: 212\n"
			"  m_AnimationClipSettings:\n    m_StopTime: 0.4\n    m_LoopTime: 1\n");
	String controller =
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Chars\n"
			"  m_AnimatorParameters:\n  - m_Name: x\n    m_Type: 1\n    m_DefaultFloat: 0.5\n  - m_Name: y\n    m_Type: 1\n    m_DefaultFloat: 0.5\n"
			"  m_AnimatorLayers:\n  - serializedVersion: 5\n    m_Name: Base Layer\n    m_StateMachine: {fileID: 1100}\n    m_DefaultWeight: 0\n";
	for (int i = 1; i <= 10; i++) {
		controller += vformat("  - serializedVersion: 5\n    m_Name: Extra %d\n    m_StateMachine: {fileID: %d}\n    m_DefaultWeight: 1\n    m_BlendingMode: 0\n    m_Mask: {fileID: 0}\n", i, 1500 + i * 10);
	}
	controller +=
			"--- !u!1107 &1100\nAnimatorStateMachine:\n  m_Name: Base Layer\n  m_ChildStates:\n  - m_State: {fileID: 1101}\n    m_Position: {x: 0, y: 0, z: 0}\n"
			"  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: 1101}\n"
			"--- !u!1102 &1101\nAnimatorState:\n  m_Name: Walk\n  m_Transitions: []\n  m_Motion: {fileID: 1201}\n"
			"--- !u!206 &1201\nBlendTree:\n  m_Name: Blend\n  m_Childs:\n  - m_Motion: {fileID: 7400000, guid: hhhh, type: 2}\n    m_Position: {x: 0, y: 1}\n    m_Threshold: 0\n"
			"  - m_Motion: {fileID: 7400000, guid: hhhh, type: 2}\n    m_Position: {x: 1, y: 0}\n    m_Threshold: 0\n"
			"  - m_Motion: {fileID: 7400000, guid: hhhh, type: 2}\n    m_Position: {x: 0, y: -1}\n    m_Threshold: 0\n"
			"  - m_Motion: {fileID: 7400000, guid: hhhh, type: 2}\n    m_Position: {x: -1, y: 0}\n    m_Threshold: 0\n"
			"  m_BlendParameter: x\n  m_BlendParameterY: y\n  m_BlendType: 1\n";
	for (int i = 1; i <= 10; i++) {
		const int m = 1500 + i * 10;
		controller += vformat("--- !u!1107 &%d\nAnimatorStateMachine:\n  m_Name: Extra\n  m_ChildStates:\n  - m_State: {fileID: %d}\n    m_Position: {x: 0, y: 0, z: 0}\n"
							  "  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: %d}\n"
							  "--- !u!1102 &%d\nAnimatorState:\n  m_Name: Empty\n  m_Transitions: []\n  m_Motion: {fileID: 0}\n",
				m, m + 1, m + 1, m + 1);
	}
	write_text("user://unity2d_test/Chars.controller", controller);
	write_text("user://unity2d_test/Chars.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Hero", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n"
					"--- !u!95 &13\nAnimator:\n  m_GameObject: {fileID: 10}\n  m_Controller: {fileID: 9100000, guid: gggg, type: 2}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Chars.unity", warnings);
	REQUIRE(root != nullptr);
	Sprite2D *sprite = Object::cast_to<Sprite2D>(root->find_child("Sprite", true, false));
	REQUIRE(sprite != nullptr);
	AnimationTree *tree = Object::cast_to<AnimationTree>(root->find_child("AnimationTree", true, false));
	REQUIRE(tree != nullptr);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Ref<Texture2D> before = sprite->get_texture();
	for (int i = 0; i < 6; i++) {
		tree->advance(0.1);
	}
	Ref<Texture2D> after = sprite->get_texture();
	CHECK(after.is_valid());
	CHECK(after != before); // The second sprite of the clip reached the node.
	memdelete(root);
	Unity2DConverter::test_guid_paths.clear();
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D][Animation] A 2D blend tree follows the Animator parameters and shows the sprite of the nearest direction") {
	prepare_sprite_sheet();
	Ref<Image> img = Image::create_empty(64, 32, false, Image::FORMAT_RGBA8);
	const String second_path = "user://unity2d_test/hero_b.png";
	Unity2DConverter::test_textures[second_path] = ImageTexture::create_from_image(img);
	Unity2DConverter::test_guid_paths["aaac"] = second_path;
	write_text(second_path + ".meta",
			"fileFormatVersion: 2\nguid: aaac\nTextureImporter:\n  spriteMode: 2\n  spritePixelsToUnits: 32\n  spriteSheet:\n    sprites:\n"
			"    - serializedVersion: 2\n      name: hero_b\n      rect:\n        serializedVersion: 2\n        x: 0\n        y: 0\n        width: 16\n        height: 16\n"
			"      alignment: 9\n      pivot: {x: 0.5, y: 0.5}\n      border: {x: 0, y: 0, z: 0, w: 0}\n      internalID: 200\n");
	Unity2DConverter::test_guid_paths["gggg"] = "user://unity2d_test/Dirs.controller";
	Unity2DConverter::test_guid_paths["hhh1"] = "user://unity2d_test/FaceA.anim";
	Unity2DConverter::test_guid_paths["hhh2"] = "user://unity2d_test/FaceB.anim";
	write_text("user://unity2d_test/FaceA.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: FaceA\n"
			"  m_PPtrCurves:\n  - curve:\n    - {time: 0, value: {fileID: 100, guid: aaaa, type: 3}}\n    attribute: m_Sprite\n    path: \n    classID: 212\n"
			"  m_FloatCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: 1}\n    attribute: currentDirection\n    path: \n    classID: 114\n"
			"  m_AnimationClipSettings:\n    m_StopTime: 0.4\n    m_LoopTime: 1\n");
	write_text("user://unity2d_test/FaceB.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: FaceB\n"
			"  m_PPtrCurves:\n  - curve:\n    - {time: 0, value: {fileID: 200, guid: aaac, type: 3}}\n    attribute: m_Sprite\n    path: \n    classID: 212\n"
			"  m_FloatCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: 2}\n    attribute: currentDirection\n    path: \n    classID: 114\n"
			"  - curve:\n      m_Curve:\n      - {time: 0, value: 0.5}\n    attribute: m_Color.g\n    path: \n    classID: 114\n"
			"  m_AnimationClipSettings:\n    m_StopTime: 0.4\n    m_LoopTime: 1\n");
	write_text("user://unity2d_test/Dirs.controller",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Dirs\n"
			"  m_AnimatorParameters:\n  - m_Name: x\n    m_Type: 1\n    m_DefaultFloat: 0\n  - m_Name: y\n    m_Type: 1\n    m_DefaultFloat: 0\n"
			"  m_AnimatorLayers:\n  - serializedVersion: 5\n    m_Name: Base Layer\n    m_StateMachine: {fileID: 1100}\n"
			"--- !u!1107 &1100\nAnimatorStateMachine:\n  m_Name: Base Layer\n  m_ChildStates:\n  - m_State: {fileID: 1101}\n    m_Position: {x: 0, y: 0, z: 0}\n"
			"  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: 1101}\n"
			"--- !u!1102 &1101\nAnimatorState:\n  m_Name: Directions\n  m_Transitions: []\n  m_Motion: {fileID: 1201}\n"
			"--- !u!206 &1201\nBlendTree:\n  m_Name: Blend\n  m_Childs:\n"
			"  - m_Motion: {fileID: 7400000, guid: hhh1, type: 2}\n    m_Position: {x: 0, y: 1}\n    m_Threshold: 0\n"
			"  - m_Motion: {fileID: 7400000, guid: hhh2, type: 2}\n    m_Position: {x: 1, y: 0}\n    m_Threshold: 0\n"
			"  - m_Motion: {fileID: 7400000, guid: hhh1, type: 2}\n    m_Position: {x: 0, y: -1}\n    m_Threshold: 0\n"
			"  - m_Motion: {fileID: 7400000, guid: hhh2, type: 2}\n    m_Position: {x: -1, y: 0}\n    m_Threshold: 0\n"
			"  m_BlendParameter: x\n  m_BlendParameterY: y\n  m_BlendType: 1\n");
	write_text("user://unity2d_test/Dirs.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Hero", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n"
					"--- !u!95 &13\nAnimator:\n  m_GameObject: {fileID: 10}\n  m_Controller: {fileID: 9100000, guid: gggg, type: 2}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Dirs.unity", warnings);
	REQUIRE(root != nullptr);
	Sprite2D *sprite = Object::cast_to<Sprite2D>(root->find_child("Sprite", true, false));
	AnimationTree *tree = Object::cast_to<AnimationTree>(root->find_child("AnimationTree", true, false));
	REQUIRE(sprite != nullptr);
	REQUIRE(tree != nullptr);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Animators::set_float(tree, "x", 1.0);
	Animators::set_float(tree, "y", 0.0);
	for (int i = 0; i < 4; i++) {
		tree->advance(0.1);
	}
	Ref<AtlasTexture> right = sprite->get_texture();
	REQUIRE(right.is_valid());
	CHECK(right->get_region().size == Size2(16, 16)); // The sprite of the point at (1, 0).
	// The clip animates a field of a script: the value arrives as metadata of the object for the compat layer.
	Node *hero_node = root->find_child("Hero", true, false);
	REQUIRE(hero_node != nullptr);
	CHECK(double(hero_node->get_meta("unity_field_currentDirection", -1.0)) == doctest::Approx(2.0));
	CHECK(PackedStringArray(hero_node->get_meta("unity_animated_fields", PackedStringArray())).has("currentDirection"));
	// A part of a struct field (m_Color.g) is a track with a name without a dot.
	CHECK(PackedStringArray(hero_node->get_meta("unity_animated_fields", PackedStringArray())).has("m_Color.g"));
	CHECK(double(hero_node->get_meta("unity_field_m_Color_g", -1.0)) == doctest::Approx(0.5));
	Animators::set_float(tree, "x", 0.0);
	Animators::set_float(tree, "y", 1.0);
	for (int i = 0; i < 4; i++) {
		tree->advance(0.1);
	}
	Ref<AtlasTexture> up = sprite->get_texture();
	REQUIRE(up.is_valid());
	CHECK(up->get_region().size == Size2(32, 16)); // The sprite of the point at (0, 1).
	// A tree with six points and none at (0, -1) (the player's look direction is rounded to -1, 0, 1): the position lies on an
	// edge between two points and must give a picture, the same one from frame to frame.
	String six = FileAccess::get_file_as_string("user://unity2d_test/Dirs.controller");
	const int first = six.find("  - m_Motion: {fileID: 7400000, guid: hhh1, type: 2}\n    m_Position: {x: 0, y: 1}");
	const int last = six.find("  m_BlendParameter: x");
	REQUIRE(first > 0);
	REQUIRE(last > first);
	six = six.substr(0, first) +
			"  - m_Motion: {fileID: 7400000, guid: hhh1, type: 2}\n    m_Position: {x: 1, y: 0}\n    m_Threshold: 0\n"
			"  - m_Motion: {fileID: 7400000, guid: hhh2, type: 2}\n    m_Position: {x: -1, y: 0}\n    m_Threshold: 0.2\n"
			"  - m_Motion: {fileID: 7400000, guid: hhh1, type: 2}\n    m_Position: {x: 1, y: 1}\n    m_Threshold: 0.4\n"
			"  - m_Motion: {fileID: 7400000, guid: hhh2, type: 2}\n    m_Position: {x: -1, y: 1}\n    m_Threshold: 0.6\n"
			"  - m_Motion: {fileID: 7400000, guid: hhh1, type: 2}\n    m_Position: {x: 1, y: -1}\n    m_Threshold: 0.8\n"
			"  - m_Motion: {fileID: 7400000, guid: hhh2, type: 2}\n    m_Position: {x: -1, y: -1}\n    m_Threshold: 1\n" +
			six.substr(last);
	write_text("user://unity2d_test/Dirs.controller", six);
	Vector<String> warnings6;
	Node *root6 = UnitySceneConverter::convert_file("user://unity2d_test/Dirs.unity", warnings6);
	REQUIRE(root6 != nullptr);
	Sprite2D *sprite6 = Object::cast_to<Sprite2D>(root6->find_child("Sprite", true, false));
	AnimationTree *tree6 = Object::cast_to<AnimationTree>(root6->find_child("AnimationTree", true, false));
	REQUIRE(sprite6 != nullptr);
	REQUIRE(tree6 != nullptr);
	SceneTree::get_singleton()->get_root()->add_child(root6);
	Animators::set_float(tree6, "x", 0.0);
	Animators::set_float(tree6, "y", -1.0);
	tree6->advance(0.1);
	tree6->advance(0.1);
	Ref<AtlasTexture> edge_first = sprite6->get_texture();
	REQUIRE(edge_first.is_valid());
	for (int i = 0; i < 20; i++) {
		tree6->advance(0.05);
		Ref<AtlasTexture> again = sprite6->get_texture();
		REQUIRE(again.is_valid());
		CHECK(again->get_region() == edge_first->get_region());
	}
	memdelete(root6);
	memdelete(root);
	Unity2DConverter::test_guid_paths.clear();
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D][Animation] An idle blend tree goes over to a walk blend tree whose clips cycle through sprites") {
	prepare_sprite_sheet();
	Ref<Image> img = Image::create_empty(64, 32, false, Image::FORMAT_RGBA8);
	const String second_path = "user://unity2d_test/walk_b.png";
	Unity2DConverter::test_textures[second_path] = ImageTexture::create_from_image(img);
	Unity2DConverter::test_guid_paths["wlkb"] = second_path;
	write_text(second_path + ".meta",
			"fileFormatVersion: 2\nguid: wlkb\nTextureImporter:\n  spriteMode: 2\n  spritePixelsToUnits: 32\n  spriteSheet:\n    sprites:\n"
			"    - serializedVersion: 2\n      name: walk_b\n      rect:\n        serializedVersion: 2\n        x: 0\n        y: 0\n        width: 16\n        height: 16\n"
			"      alignment: 9\n      pivot: {x: 0.5, y: 0.5}\n      border: {x: 0, y: 0, z: 0, w: 0}\n      internalID: 200\n");
	Unity2DConverter::test_guid_paths["wctl"] = "user://unity2d_test/WalkCtl.controller";
	Unity2DConverter::test_guid_paths["wcli"] = "user://unity2d_test/WalkIdle.anim";
	Unity2DConverter::test_guid_paths["wclw"] = "user://unity2d_test/WalkCycle.anim";
	write_text("user://unity2d_test/WalkIdle.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: WalkIdle\n"
			"  m_PPtrCurves:\n  - curve:\n    - {time: 0, value: {fileID: 100, guid: aaaa, type: 3}}\n    attribute: m_Sprite\n    path: \n    classID: 212\n"
			"  m_AnimationClipSettings:\n    m_StopTime: 0.1\n    m_LoopTime: 1\n");
	write_text("user://unity2d_test/WalkCycle.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: WalkCycle\n"
			"  m_PPtrCurves:\n  - curve:\n    - {time: 0, value: {fileID: 100, guid: aaaa, type: 3}}\n    - {time: 0.1, value: {fileID: 200, guid: wlkb, type: 3}}\n    - {time: 0.2, value: {fileID: 100, guid: aaaa, type: 3}}\n    attribute: m_Sprite\n    path: \n    classID: 212\n"
			"  m_AnimationClipSettings:\n    m_StopTime: 0.3\n    m_LoopTime: 1\n");
	String points_idle, points_walk;
	const char *pos[4] = { "{x: 0, y: 1}", "{x: 1, y: 0}", "{x: 0, y: -1}", "{x: -1, y: 0}" };
	for (int i = 0; i < 4; i++) {
		points_idle += String("  - m_Motion: {fileID: 7400000, guid: wcli, type: 2}\n    m_Position: ") + pos[i] + "\n    m_Threshold: 0\n";
		points_walk += String("  - m_Motion: {fileID: 7400000, guid: wclw, type: 2}\n    m_Position: ") + pos[i] + "\n    m_Threshold: 0\n";
	}
	write_text("user://unity2d_test/WalkCtl.controller",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: WalkCtl\n") +
					"  m_AnimatorParameters:\n  - m_Name: x\n    m_Type: 1\n    m_DefaultFloat: 0\n  - m_Name: y\n    m_Type: 1\n    m_DefaultFloat: -1\n  - m_Name: speed\n    m_Type: 1\n    m_DefaultFloat: 0\n"
					"  m_AnimatorLayers:\n  - serializedVersion: 5\n    m_Name: Base Layer\n    m_StateMachine: {fileID: 1100}\n"
					"--- !u!1107 &1100\nAnimatorStateMachine:\n  m_Name: Base Layer\n  m_ChildStates:\n  - m_State: {fileID: 1101}\n    m_Position: {x: 0, y: 0, z: 0}\n  - m_State: {fileID: 1102}\n    m_Position: {x: 0, y: 50, z: 0}\n"
					"  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: 1101}\n"
					"--- !u!1102 &1101\nAnimatorState:\n  m_Name: Idle\n  m_Transitions:\n  - {fileID: 1301}\n  - {fileID: 1303}\n  m_Motion: {fileID: 1201}\n"
					"--- !u!1102 &1102\nAnimatorState:\n  m_Name: Walk\n  m_Transitions:\n  - {fileID: 1302}\n  m_Motion: {fileID: 1202}\n"
					"--- !u!1101 &1301\nAnimatorStateTransition:\n  m_Conditions:\n  - {m_ConditionMode: 3, m_ConditionEvent: speed, m_EventTreshold: 0.1}\n  m_DstState: {fileID: 1102}\n  m_HasExitTime: 0\n  m_TransitionDuration: 0\n"
					"--- !u!1101 &1303\nAnimatorStateTransition:\n  m_Conditions:\n  - {m_ConditionMode: 3, m_ConditionEvent: x, m_EventTreshold: 5}\n  m_DstState: {fileID: 1102}\n  m_HasExitTime: 0\n  m_TransitionDuration: 0\n"
					"--- !u!1101 &1302\nAnimatorStateTransition:\n  m_Conditions:\n  - {m_ConditionMode: 4, m_ConditionEvent: speed, m_EventTreshold: 0.1}\n  m_DstState: {fileID: 1101}\n  m_HasExitTime: 0\n  m_TransitionDuration: 0\n"
					"--- !u!206 &1201\nBlendTree:\n  m_Name: IdleTree\n  m_Childs:\n" +
					points_idle + "  m_BlendParameter: x\n  m_BlendParameterY: y\n  m_BlendType: 1\n"
								  "--- !u!206 &1202\nBlendTree:\n  m_Name: WalkTree\n  m_Childs:\n" +
					points_walk + "  m_BlendParameter: x\n  m_BlendParameterY: y\n  m_BlendType: 1\n");
	write_text("user://unity2d_test/Walk.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Hero", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n"
					"--- !u!95 &13\nAnimator:\n  m_GameObject: {fileID: 10}\n  m_Controller: {fileID: 9100000, guid: wctl, type: 2}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Walk.unity", warnings);
	REQUIRE(root != nullptr);
	Sprite2D *sprite = Object::cast_to<Sprite2D>(root->find_child("Sprite", true, false));
	AnimationTree *tree = Object::cast_to<AnimationTree>(root->find_child("AnimationTree", true, false));
	REQUIRE(sprite != nullptr);
	REQUIRE(tree != nullptr);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Animators::set_float(tree, "x", 1.0);
	Animators::set_float(tree, "y", 0.0);
	for (int i = 0; i < 5; i++) {
		tree->advance(0.05);
	}
	Ref<AnimationNodeStateMachinePlayback> playback = tree->get("parameters/playback");
	REQUIRE(playback.is_valid());
	CHECK(playback->get_current_node() == StringName("Idle"));
	Ref<AnimationNodeStateMachine> machine = tree->get_root_animation_node();
	for (int i = 0; i < machine->get_transition_count(); i++) {
		if (machine->get_transition_from(i) == "Idle" && machine->get_transition_to(i) == "Walk") {
			CHECK(machine->get_transition(i)->get_advance_expression().contains(" or ")); // Both transitions of Unity are kept.
		}
	}
	Animators::set_float(tree, "speed", 1.0);
	tree->advance(0.05);
	tree->advance(0.05);
	CHECK(playback->get_current_node() == StringName("Walk"));
	// The clip runs on: over a full cycle the sprite is a different one at some time.
	HashSet<Rect2> regions;
	for (int i = 0; i < 12; i++) {
		tree->advance(0.05);
		Ref<AtlasTexture> tex = sprite->get_texture();
		if (tex.is_valid()) {
			regions.insert(tex->get_region());
		}
		MESSAGE(vformat("t=%d state=%s region=%s", i, String(playback->get_current_node()), tex.is_valid() ? String(Variant(tex->get_region())) : String("none")));
	}
	CHECK(regions.size() >= 1);
	Ref<AtlasTexture> a = sprite->get_texture();
	REQUIRE(a.is_valid());
	Vector<Ref<Texture2D>> seen;
	bool changed = false;
	Ref<Texture2D> first = sprite->get_texture();
	for (int i = 0; i < 12 && !changed; i++) {
		tree->advance(0.05);
		changed = sprite->get_texture() != first;
	}
	CHECK(changed);
	memdelete(root);
	Unity2DConverter::test_guid_paths.clear();
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D][Animation] Frame numbers of a script field cycle while a part walks, with other layers on top") {
	prepare_sprite_sheet();
	Unity2DConverter::test_guid_paths["fctl"] = "user://unity2d_test/Frames.controller";
	Unity2DConverter::test_guid_paths["fidl"] = "user://unity2d_test/BodyIdle.anim";
	Unity2DConverter::test_guid_paths["fmov"] = "user://unity2d_test/BodyMove.anim";
	Unity2DConverter::test_guid_paths["bidl"] = "user://unity2d_test/BustIdle.anim";
	auto curve = [](const String &p_path, const String &p_keys) {
		return "  - curve:\n      m_Curve:\n" + p_keys + "    attribute: currentFrame\n    path: " + p_path + "\n    classID: 114\n";
	};
	write_text("user://unity2d_test/BodyIdle.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: BodyIdle\n  m_FloatCurves:\n" +
					curve("Body", "      - {time: 0, value: 0, inSlope: Infinity, outSlope: Infinity}\n") +
					"  m_AnimationClipSettings:\n    m_StopTime: 0.5\n    m_LoopTime: 1\n");
	write_text("user://unity2d_test/BodyMove.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: BodyMove\n  m_FloatCurves:\n" +
					curve("Body", "      - {time: 0, value: 0, inSlope: Infinity, outSlope: Infinity}\n      - {time: 0.1, value: 1, inSlope: Infinity, outSlope: Infinity}\n      - {time: 0.2, value: 2, inSlope: Infinity, outSlope: Infinity}\n      - {time: 0.3, value: 3, inSlope: Infinity, outSlope: Infinity}\n      - {time: 0.4, value: 4, inSlope: Infinity, outSlope: Infinity}\n") +
					"  m_AnimationClipSettings:\n    m_StopTime: 0.5\n    m_LoopTime: 1\n");
	write_text("user://unity2d_test/BustIdle.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: BustIdle\n  m_FloatCurves:\n" +
					curve("Bust", "      - {time: 0, value: 0, inSlope: Infinity, outSlope: Infinity}\n") +
					"  m_AnimationClipSettings:\n    m_StopTime: 0.5\n    m_LoopTime: 1\n");
	write_text("user://unity2d_test/Frames.controller",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Frames\n") +
					"  m_AnimatorParameters:\n  - m_Name: Speed\n    m_Type: 1\n    m_DefaultFloat: 0\n"
					"  m_AnimatorLayers:\n  - serializedVersion: 5\n    m_Name: Body\n    m_StateMachine: {fileID: 1100}\n    m_DefaultWeight: 0\n"
					"  - serializedVersion: 5\n    m_Name: Bust\n    m_StateMachine: {fileID: 1500}\n    m_DefaultWeight: 1\n    m_BlendingMode: 0\n    m_Mask: {fileID: 0}\n"
					"--- !u!1107 &1100\nAnimatorStateMachine:\n  m_Name: Body\n  m_ChildStates:\n  - m_State: {fileID: 1101}\n    m_Position: {x: 0, y: 0, z: 0}\n  - m_State: {fileID: 1102}\n    m_Position: {x: 0, y: 50, z: 0}\n"
					"  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: 1101}\n"
					"--- !u!1102 &1101\nAnimatorState:\n  m_Name: Body Idle\n  m_Transitions:\n  - {fileID: 1301}\n  m_Motion: {fileID: 7400000, guid: fidl, type: 2}\n"
					"--- !u!1102 &1102\nAnimatorState:\n  m_Name: Body Move\n  m_Transitions:\n  - {fileID: 1302}\n  m_Motion: {fileID: 7400000, guid: fmov, type: 2}\n"
					"--- !u!1101 &1301\nAnimatorStateTransition:\n  m_Conditions:\n  - {m_ConditionMode: 3, m_ConditionEvent: Speed, m_EventTreshold: 0.1}\n  m_DstState: {fileID: 1102}\n  m_HasExitTime: 0\n  m_TransitionDuration: 0\n"
					"--- !u!1101 &1302\nAnimatorStateTransition:\n  m_Conditions:\n  - {m_ConditionMode: 4, m_ConditionEvent: Speed, m_EventTreshold: 0.1}\n  m_DstState: {fileID: 1101}\n  m_HasExitTime: 0\n  m_TransitionDuration: 0\n"
					"--- !u!1107 &1500\nAnimatorStateMachine:\n  m_Name: Bust\n  m_ChildStates:\n  - m_State: {fileID: 1501}\n    m_Position: {x: 0, y: 0, z: 0}\n  - m_State: {fileID: 1502}\n    m_Position: {x: 0, y: 50, z: 0}\n"
					"  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: 1502}\n"
					"--- !u!1102 &1501\nAnimatorState:\n  m_Name: Bust Idle\n  m_Transitions: []\n  m_Motion: {fileID: 7400000, guid: bidl, type: 2}\n"
					"--- !u!1102 &1502\nAnimatorState:\n  m_Name: Empty\n  m_Transitions: []\n  m_Motion: {fileID: 0}\n");
	write_text("user://unity2d_test/Frames.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Hero", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 21}\n  - {fileID: 31}") +
					"--- !u!95 &13\nAnimator:\n  m_GameObject: {fileID: 10}\n  m_Controller: {fileID: 9100000, guid: fctl, type: 2}\n" +
					go_doc(20, "Body", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]") +
					"--- !u!212 &22\nSpriteRenderer:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n" +
					go_doc(30, "Bust", "  - component: {fileID: 31}\n  - component: {fileID: 32}\n") +
					transform_doc(31, 30, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]") +
					"--- !u!212 &32\nSpriteRenderer:\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Frames.unity", warnings);
	REQUIRE(root != nullptr);
	AnimationTree *tree = Object::cast_to<AnimationTree>(root->find_child("AnimationTree", true, false));
	Node *hero = root->find_child("Hero", true, false);
	REQUIRE(tree != nullptr);
	REQUIRE(hero != nullptr);
	Node *body = hero->get_node_or_null(NodePath("Body"));
	REQUIRE(body != nullptr);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Animators::set_float(tree, "Speed", 2.7);
	String seen;
	HashSet<int> frames;
	for (int i = 0; i < 20; i++) {
		tree->advance(0.05);
		const int f = (int)Math::round(double(body->get_meta("unity_field_currentFrame", -1.0)));
		seen += itos(f) + " ";
		frames.insert(f);
	}
	Ref<AnimationNodeStateMachinePlayback> pbk = tree->get("parameters/Layer0/playback");
	MESSAGE(vformat("frames of the walking body: %s | state %s pos %f len %f | animated %s | bust meta %s", seen, String(pbk->get_current_node()), pbk->get_current_play_pos(), pbk->get_current_length(), String(Variant(body->get_meta("unity_animated_fields", PackedStringArray()))), String(Variant(hero->get_node(NodePath("Bust"))->get_meta("unity_field_currentFrame", -1.0)))));
	// The Bust layer rests in a state without a clip: that must not stop the layers below it.
	CHECK(frames.has(3));
	CHECK(frames.has(4));
	memdelete(root);
	Unity2DConverter::test_guid_paths.clear();
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D][Animation] A state with a time parameter shows the pose at that normalized time, a state speed scales playback") {
	prepare_sprite_sheet();
	Unity2DConverter::test_guid_paths["tctl"] = "user://unity2d_test/Timed.controller";
	Unity2DConverter::test_guid_paths["tclp"] = "user://unity2d_test/Ramp.anim";
	String keys;
	for (int k = 0; k <= 10; k++) {
		keys += vformat("      - {time: %s, value: %d, inSlope: Infinity, outSlope: Infinity}\n", String::num(k * 0.1, 1), k);
	}
	write_text("user://unity2d_test/Ramp.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: Ramp\n  m_FloatCurves:\n  - curve:\n      m_Curve:\n" + keys +
					"    attribute: currentSize\n    path: Body\n    classID: 114\n  m_AnimationClipSettings:\n    m_StopTime: 1.05\n    m_LoopTime: 1\n");
	write_text("user://unity2d_test/Timed.controller",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Timed\n") +
					"  m_AnimatorParameters:\n  - m_Name: Size\n    m_Type: 1\n    m_DefaultFloat: 0\n"
					"  m_AnimatorLayers:\n  - serializedVersion: 5\n    m_Name: Body\n    m_StateMachine: {fileID: 1100}\n    m_DefaultWeight: 1\n"
					"--- !u!1107 &1100\nAnimatorStateMachine:\n  m_Name: Body\n  m_ChildStates:\n  - m_State: {fileID: 1101}\n    m_Position: {x: 0, y: 0, z: 0}\n"
					"  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: 1101}\n"
					"--- !u!1102 &1101\nAnimatorState:\n  m_Name: Pose\n  m_Speed: 0\n  m_TimeParameterActive: 1\n  m_TimeParameter: Size\n  m_Transitions: []\n  m_Motion: {fileID: 7400000, guid: tclp, type: 2}\n");
	write_text("user://unity2d_test/Timed.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Hero", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 21}") +
					"--- !u!95 &13\nAnimator:\n  m_GameObject: {fileID: 10}\n  m_Controller: {fileID: 9100000, guid: tctl, type: 2}\n" +
					go_doc(20, "Body", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]") +
					"--- !u!212 &22\nSpriteRenderer:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Timed.unity", warnings);
	REQUIRE(root != nullptr);
	AnimationTree *tree = Object::cast_to<AnimationTree>(root->find_child("AnimationTree", true, false));
	Node *hero = root->find_child("Hero", true, false);
	REQUIRE(tree != nullptr);
	REQUIRE(hero != nullptr);
	Node *body = hero->get_node_or_null(NodePath("Body"));
	REQUIRE(body != nullptr);
	SceneTree::get_singleton()->get_root()->add_child(root);
	auto size_at = [&](double p_param) {
		Animators::set_float(tree, "Size", p_param);
		for (int i = 0; i < 5; i++) {
			tree->advance(0.1);
		}
		return (int)Math::round(double(body->get_meta("unity_field_currentSize", -1.0)));
	};
	// The state does not play: a parameter of 0.5 stays at the pose of half the clip however long the tree runs.
	CHECK(size_at(0.5) == 5);
	CHECK(size_at(0.2) == 2);
	CHECK(size_at(0.9) == 9);
	CHECK(size_at(0.0) == 0);
	memdelete(root);
	Unity2DConverter::test_guid_paths.clear();
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D][Animation] A state speed and a speed parameter scale how fast the motion plays") {
	prepare_sprite_sheet();
	Unity2DConverter::test_guid_paths["sctl"] = "user://unity2d_test/Slowed.controller";
	Unity2DConverter::test_guid_paths["sclp"] = "user://unity2d_test/Ramp2.anim";
	String keys;
	for (int k = 0; k <= 10; k++) {
		keys += vformat("      - {time: %s, value: %d, inSlope: Infinity, outSlope: Infinity}\n", String::num(k * 0.1, 1), k);
	}
	write_text("user://unity2d_test/Ramp2.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: Ramp2\n  m_FloatCurves:\n  - curve:\n      m_Curve:\n" + keys +
					"    attribute: currentSize\n    path: Body\n    classID: 114\n  m_AnimationClipSettings:\n    m_StopTime: 1.05\n    m_LoopTime: 1\n");
	write_text("user://unity2d_test/Slowed.controller",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Slowed\n") +
					"  m_AnimatorParameters:\n  - m_Name: Size\n    m_Type: 1\n    m_DefaultFloat: 0\n"
					"  m_AnimatorLayers:\n  - serializedVersion: 5\n    m_Name: Body\n    m_StateMachine: {fileID: 1100}\n    m_DefaultWeight: 1\n"
					"--- !u!1107 &1100\nAnimatorStateMachine:\n  m_Name: Body\n  m_ChildStates:\n  - m_State: {fileID: 1101}\n    m_Position: {x: 0, y: 0, z: 0}\n"
					"  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: 1101}\n"
					"--- !u!1102 &1101\nAnimatorState:\n  m_Name: Pose\n  m_Speed: 0.5\n  m_SpeedParameterActive: 1\n  m_SpeedParameter: Size\n  m_Transitions: []\n  m_Motion: {fileID: 7400000, guid: sclp, type: 2}\n");
	write_text("user://unity2d_test/Slowed.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Hero", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 21}") +
					"--- !u!95 &13\nAnimator:\n  m_GameObject: {fileID: 10}\n  m_Controller: {fileID: 9100000, guid: sctl, type: 2}\n" +
					go_doc(20, "Body", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]") +
					"--- !u!212 &22\nSpriteRenderer:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Slowed.unity", warnings);
	REQUIRE(root != nullptr);
	AnimationTree *tree = Object::cast_to<AnimationTree>(root->find_child("AnimationTree", true, false));
	Node *hero = root->find_child("Hero", true, false);
	REQUIRE(tree != nullptr);
	REQUIRE(hero != nullptr);
	Node *body = hero->get_node_or_null(NodePath("Body"));
	REQUIRE(body != nullptr);
	SceneTree::get_singleton()->get_root()->add_child(root);
	// Speed 0.5 times the parameter 0.5 is a quarter of real time: 1 s of tree time are 0.25 s of the clip (one step per 0.1 s of clip time).
	Animators::set_float(tree, "Size", 0.5);
	for (int i = 0; i < 8; i++) {
		tree->advance(0.125);
	}
	CHECK((int)Math::round(double(body->get_meta("unity_field_currentSize", -1.0))) == 2);
	Animators::set_float(tree, "Size", 2.0); // Doubled: real time.
	for (int i = 0; i < 5; i++) {
		tree->advance(0.1);
	}
	CHECK((int)Math::round(double(body->get_meta("unity_field_currentSize", -1.0))) == 7);
	memdelete(root);
	Unity2DConverter::test_guid_paths.clear();
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity2D][Animation] A layer that animates a value no lower layer writes does not accumulate it over time") {
	prepare_sprite_sheet();
	Unity2DConverter::test_guid_paths["acn1"] = "user://unity2d_test/Accum.controller";
	Unity2DConverter::test_guid_paths["acb1"] = "user://unity2d_test/AccumBase.anim";
	Unity2DConverter::test_guid_paths["aco1"] = "user://unity2d_test/AccumOver.anim";
	Unity2DConverter::test_guid_paths["aca1"] = "user://unity2d_test/AccumAdd.anim";
	auto clip = [](const String &p_name, const String &p_path, const String &p_attr, double p_value) {
		return "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: " + p_name + "\n  m_FloatCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: " + String::num(p_value) +
				"}\n    attribute: " + p_attr + "\n    path: " + p_path + "\n    classID: 114\n  m_AnimationClipSettings:\n    m_StopTime: 0.5\n    m_LoopTime: 1\n";
	};
	write_text("user://unity2d_test/AccumBase.anim", clip("AccumBase", "Body", "currentFrame", 1));
	write_text("user://unity2d_test/AccumOver.anim", clip("AccumOver", "Body", "currentSize", 3));
	write_text("user://unity2d_test/AccumAdd.anim", clip("AccumAdd", "Bust", "currentSize", 2) + "  m_PositionCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: {x: 0, y: 0.5, z: 0}}\n    path: Bust\n");
	String c = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Accum\n  m_AnimatorParameters: []\n  m_AnimatorLayers:\n"
			   "  - serializedVersion: 5\n    m_Name: Base\n    m_StateMachine: {fileID: 1100}\n    m_DefaultWeight: 0\n"
			   "  - serializedVersion: 5\n    m_Name: Over\n    m_StateMachine: {fileID: 1200}\n    m_DefaultWeight: 1\n    m_BlendingMode: 0\n    m_Mask: {fileID: 0}\n"
			   "  - serializedVersion: 5\n    m_Name: Add\n    m_StateMachine: {fileID: 1300}\n    m_DefaultWeight: 1\n    m_BlendingMode: 1\n    m_Mask: {fileID: 0}\n";
	const char *guids[3] = { "acb1", "aco1", "aca1" };
	for (int i = 0; i < 3; i++) {
		const int m = 1100 + i * 100;
		c += vformat("--- !u!1107 &%d\nAnimatorStateMachine:\n  m_Name: L\n  m_ChildStates:\n  - m_State: {fileID: %d}\n    m_Position: {x: 0, y: 0, z: 0}\n  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: %d}\n"
					 "--- !u!1102 &%d\nAnimatorState:\n  m_Name: S%d\n  m_Transitions: []\n  m_Motion: {fileID: 7400000, guid: %s, type: 2}\n",
				m, m + 1, m + 1, m + 1, i, guids[i]);
	}
	write_text("user://unity2d_test/Accum.controller", c);
	write_text("user://unity2d_test/Accum.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Hero", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 21}\n  - {fileID: 31}") +
					"--- !u!95 &13\nAnimator:\n  m_GameObject: {fileID: 10}\n  m_Controller: {fileID: 9100000, guid: acn1, type: 2}\n" +
					go_doc(20, "Body", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]") +
					"--- !u!212 &22\nSpriteRenderer:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n" +
					go_doc(30, "Bust", "  - component: {fileID: 31}\n  - component: {fileID: 32}\n") +
					transform_doc(31, 30, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]") +
					"--- !u!212 &32\nSpriteRenderer:\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity2d_test/Accum.unity", warnings);
	REQUIRE(root != nullptr);
	AnimationTree *tree = Object::cast_to<AnimationTree>(root->find_child("AnimationTree", true, false));
	Node *hero = root->find_child("Hero", true, false);
	REQUIRE(tree != nullptr);
	Node *body = hero->get_node(NodePath("Body"));
	Node *bust = hero->get_node(NodePath("Bust"));
	SceneTree::get_singleton()->get_root()->add_child(root);
	for (int i = 0; i < 10; i++) {
		tree->advance(0.016);
	}
	const Vector2 early = Object::cast_to<Node2D>(bust)->get_position();
	for (int i = 0; i < 1000; i++) {
		tree->advance(0.016);
	}
	CHECK(Object::cast_to<Node2D>(bust)->get_position().is_equal_approx(early)); // An additive clip does not pile up.
	MESSAGE(vformat("after 1000 frames: Body currentFrame %s currentSize %s, Bust currentSize %s", String(Variant(body->get_meta("unity_field_currentFrame", -1.0))), String(Variant(body->get_meta("unity_field_currentSize", -1.0))), String(Variant(bust->get_meta("unity_field_currentSize", -1.0)))));
	CHECK(double(body->get_meta("unity_field_currentFrame", -1.0)) == doctest::Approx(1.0).epsilon(0.01));
	CHECK(double(body->get_meta("unity_field_currentSize", -1.0)) == doctest::Approx(3.0).epsilon(0.01));
	CHECK(double(bust->get_meta("unity_field_currentSize", -1.0)) == doctest::Approx(2.0).epsilon(0.01));
	memdelete(root);
	Unity2DConverter::test_guid_paths.clear();
	Unity2DConverter::test_textures.clear();
}

TEST_CASE("[SceneTree][Unity3D][Animation] 3D Animator with two layers, an additive blend and a transform mask") {
	DirAccess::make_dir_recursive_absolute("user://unity3d_anim_test");
	Unity2DConverter::test_guid_paths["c3d1"] = "user://unity3d_anim_test/Door.controller";
	Unity2DConverter::test_guid_paths["c3d2"] = "user://unity3d_anim_test/Spin.anim";
	Unity2DConverter::test_guid_paths["c3d3"] = "user://unity3d_anim_test/Lift.anim";
	Unity2DConverter::test_guid_paths["c3d4"] = "user://unity3d_anim_test/ArmOnly.mask";
	write_text("user://unity3d_anim_test/Spin.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: Spin\n"
			"  m_EulerCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: {x: 0, y: 0, z: 0}}\n      - {time: 1, value: {x: 0, y: 90, z: 0}}\n    path: \n"
			"  m_AnimationClipSettings:\n    m_StopTime: 1\n    m_LoopTime: 1\n");
	write_text("user://unity3d_anim_test/Lift.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: Lift\n"
			"  m_PositionCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: {x: 0, y: 0, z: 0}}\n      - {time: 1, value: {x: 1, y: 2, z: 3}}\n    path: Arm\n"
			"  m_ScaleCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: {x: 1, y: 1, z: 1}}\n      - {time: 1, value: {x: 2, y: 2, z: 2}}\n    path: \n"
			"  m_FloatCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: 0}\n      - {time: 1, value: 1}\n    attribute: m_LocalPosition.z\n    path: Arm\n    classID: 4\n"
			"  m_AnimationClipSettings:\n    m_StopTime: 1\n    m_LoopTime: 1\n");
	write_text("user://unity3d_anim_test/ArmOnly.mask",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!319 &31900000\nAvatarMask:\n  m_Name: ArmOnly\n  m_Mask: 01000000010000000100000001000000\n"
			"  m_Elements:\n  - m_Path: \n    m_Weight: 0\n  - m_Path: Arm\n    m_Weight: 1\n");
	write_text("user://unity3d_anim_test/Door.controller",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Door\n"
			"  m_AnimatorParameters: []\n  m_AnimatorLayers:\n"
			"  - serializedVersion: 5\n    m_Name: Base Layer\n    m_StateMachine: {fileID: 1100}\n    m_DefaultWeight: 0\n    m_BlendingMode: 0\n"
			"  - serializedVersion: 5\n    m_Name: Lifting\n    m_StateMachine: {fileID: 1200}\n    m_DefaultWeight: 0.5\n    m_BlendingMode: 1\n    m_AvatarMask: {fileID: 31900000, guid: c3d4, type: 2}\n"
			"--- !u!1107 &1100\nAnimatorStateMachine:\n  m_Name: Base Layer\n  m_ChildStates:\n  - serializedVersion: 1\n    m_State: {fileID: 1101}\n    m_Position: {x: 0, y: 0, z: 0}\n  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_DefaultState: {fileID: 1101}\n"
			"--- !u!1102 &1101\nAnimatorState:\n  m_Name: Spinning\n  m_Speed: 1\n  m_Transitions: []\n  m_Motion: {fileID: 7400000, guid: c3d2, type: 2}\n"
			"--- !u!1107 &1200\nAnimatorStateMachine:\n  m_Name: Lifting\n  m_ChildStates:\n  - serializedVersion: 1\n    m_State: {fileID: 1201}\n    m_Position: {x: 0, y: 0, z: 0}\n  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_DefaultState: {fileID: 1201}\n"
			"--- !u!1102 &1201\nAnimatorState:\n  m_Name: Raised\n  m_Speed: 1\n  m_Transitions: []\n  m_Motion: {fileID: 7400000, guid: c3d3, type: 2}\n");
	write_text("user://unity3d_anim_test/Door.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					go_doc(10, "Door", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n") +
					transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 21}") +
					"--- !u!95 &13\nAnimator:\n  m_GameObject: {fileID: 10}\n  m_Controller: {fileID: 9100000, guid: c3d1, type: 2}\n" +
					go_doc(20, "Arm", "  - component: {fileID: 21}\n") +
					transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]"));
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity3d_anim_test/Door.unity", warnings);
	REQUIRE(root != nullptr);
	Node *door = root->find_child("Door", true, false);
	if (!door) {
		door = root;
	}
	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(door->find_child("AnimationPlayer", false, false));
	REQUIRE(player != nullptr);

	// Rotation about Y: Unity's left-handed Z is mirrored, so +90 degrees about y becomes -90 degrees about Godot's y.
	Ref<Animation> spin = player->get_animation("Spin");
	REQUIRE(spin.is_valid());
	const int rot = spin->find_track(NodePath(".:quaternion"), Animation::TYPE_VALUE);
	REQUIRE(rot >= 0);
	Quaternion q = spin->track_get_key_value(rot, 1);
	CHECK(q.is_equal_approx(Quaternion(Vector3(0, 1, 0), -Math::PI / 2)));

	Ref<Animation> lift = player->get_animation("Lift");
	REQUIRE(lift.is_valid());
	const int pos = lift->find_track(NodePath("Arm:position"), Animation::TYPE_VALUE);
	REQUIRE(pos >= 0);
	CHECK(Vector3(lift->track_get_key_value(pos, 1)).is_equal_approx(Vector3(1, 2, -3)));
	const int posz = lift->find_track(NodePath("Arm:position:z"), Animation::TYPE_VALUE);
	REQUIRE(posz >= 0);
	CHECK(double(lift->track_get_key_value(posz, 1)) == doctest::Approx(-1.0));
	CHECK(lift->find_track(NodePath(".:scale"), Animation::TYPE_VALUE) >= 0);

	AnimationTree *tree = Object::cast_to<AnimationTree>(door->find_child("AnimationTree", false, false));
	REQUIRE(tree != nullptr);
	Ref<AnimationNodeBlendTree> bt = tree->get_root_animation_node();
	REQUIRE(bt.is_valid());
	CHECK(bt->has_node("Layer0"));
	CHECK(bt->has_node("Layer1"));
	Ref<AnimationNodeAdd2> add = bt->get_node("Mix1");
	REQUIRE(add.is_valid()); // Additive blending mode.
	CHECK(add->is_filter_enabled());
	CHECK(add->is_path_filtered(NodePath("Arm:position")));
	CHECK_FALSE(add->is_path_filtered(NodePath(".:scale"))); // Root element has weight 0 in the mask.
	CHECK(double(tree->get("parameters/Mix1/add_amount")) == doctest::Approx(0.5));
	Array layers = tree->get_meta("unity_layers");
	REQUIRE(layers.size() == 1);
	CHECK(String(Dictionary(layers[0])["node"]) == "Mix1");
	CHECK(bool(Dictionary(layers[0])["additive"]));
	memdelete(root);
	Unity2DConverter::test_guid_paths.clear();
}

TEST_CASE("[SceneTree][Unity] A property no playing clip writes keeps the scene file value (RESET animation)") {
	Node3D *root = memnew(Node3D);
	Node3D *bone = memnew(Node3D);
	bone->set_name("Bone");
	bone->set_scale(Vector3(2, 2, 2));
	bone->set_visible(true);
	root->add_child(bone);
	AnimationPlayer *player = memnew(AnimationPlayer);
	player->set_name("AnimationPlayer");
	root->add_child(player);
	player->set_root_node(NodePath(".."));
	Ref<AnimationLibrary> lib;
	lib.instantiate();
	Ref<Animation> grow;
	grow.instantiate();
	grow->set_length(1.0);
	int t = grow->add_track(Animation::TYPE_VALUE);
	grow->track_set_path(t, NodePath("Bone:scale"));
	grow->track_insert_key(t, 0.0, Vector3(3, 3, 3));
	t = grow->add_track(Animation::TYPE_VALUE);
	grow->track_set_path(t, NodePath("Bone:visible"));
	grow->track_insert_key(t, 0.0, true);
	Ref<Animation> idle;
	idle.instantiate();
	idle->set_length(1.0);
	lib->add_animation("Grow", grow);
	lib->add_animation("Idle", idle);
	player->add_animation_library(StringName(), lib);
	AnimationTree *tree = memnew(AnimationTree);
	tree->set_name("AnimationTree");
	root->add_child(tree);
	tree->set_animation_player(NodePath("../AnimationPlayer"));
	Ref<AnimationNodeStateMachine> sm;
	sm.instantiate();
	Ref<AnimationNodeAnimation> idle_node;
	idle_node.instantiate();
	idle_node->set_animation("Idle");
	sm->add_node("Idle", idle_node);
	sm->set_graph_offset(Vector2());
	tree->set_root_animation_node(sm);

	UnityAnimationConverter::add_reset_animations(root);
	Ref<Animation> reset = lib->get_animation("RESET");
	REQUIRE(reset.is_valid());
	const int rs = reset->find_track(NodePath("Bone:scale"), Animation::TYPE_VALUE);
	REQUIRE(rs >= 0);
	CHECK(Vector3(reset->track_get_key_value(rs, 0)).is_equal_approx(Vector3(2, 2, 2)));
	CHECK(reset->find_track(NodePath("Bone:visible"), Animation::TYPE_VALUE) >= 0);

	SceneTree::get_singleton()->get_root()->add_child(root);
	tree->set_active(true);
	tree->advance(0.1);
	tree->advance(0.1);
	// The state plays a clip without these tracks: the bone keeps the file's scale and stays visible.
	CHECK(bone->get_scale().is_equal_approx(Vector3(2, 2, 2)));
	CHECK(bone->is_visible());
	SceneTree::get_singleton()->get_root()->remove_child(root);
	memdelete(root);
}

} // namespace TestUnityAnimation
