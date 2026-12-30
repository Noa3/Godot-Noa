/**************************************************************************/
/*  test_animators.h                                                      */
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

#include "../animator_variables.h"
#include "../animators.h"

#include "scene/animation/animation_blend_tree.h"
#include "scene/animation/animation_node_state_machine.h"
#include "scene/animation/animation_player.h"
#include "scene/animation/animation_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

namespace TestAnimators {

TEST_CASE("[SceneTree][Animators] float and bool parameters by name") {
	AnimationTree *tree = memnew(AnimationTree);
	SceneTree::get_singleton()->get_root()->add_child(tree);

	Ref<AnimationNodeBlendTree> blend_tree;
	blend_tree.instantiate();
	Ref<AnimationNodeBlend2> blend;
	blend.instantiate();
	blend_tree->add_node("Blend", blend);
	blend_tree->connect_node("output", 0, "Blend");
	tree->set_root_animation_node(blend_tree);
	tree->advance(0.0);

	CHECK(Animators::has_parameter(tree, "Blend/blend_amount"));
	CHECK_FALSE(Animators::has_parameter(tree, "nonexistent"));

	Animators::set_float(tree, "Blend/blend_amount", 0.25);
	CHECK(Animators::get_float(tree, "Blend/blend_amount") == doctest::Approx(0.25));

	PackedStringArray names = Animators::get_parameter_names(tree);
	CHECK(names.has("Blend/blend_amount"));

	memdelete(tree);
}

TEST_CASE("[SceneTree][Animators] variables of an imported Animator") {
	Node *go = memnew(Node);
	AnimationTree *tree = memnew(AnimationTree);
	tree->set_name("AnimationTree");
	AnimatorVariables *vars = memnew(AnimatorVariables);
	vars->set_name("AnimatorVariables");
	go->add_child(tree);
	go->add_child(vars);
	SceneTree::get_singleton()->get_root()->add_child(go);
	tree->set_advance_expression_base_node(NodePath("../AnimatorVariables"));
	vars->set_value("speed", 0.0);
	vars->set_value("Is Grounded", true);

	// Names are sanitized, the helper finds them through the tree's expression base node.
	CHECK(Animators::has_parameter(tree, "speed"));
	CHECK(Animators::has_parameter(tree, "Is Grounded"));
	CHECK(vars->get("Is_Grounded").operator bool());
	CHECK_FALSE(Animators::has_parameter(tree, "missing"));
	Animators::set_float(tree, "speed", 2.5);
	CHECK(Animators::get_float(tree, "speed") == doctest::Approx(2.5));
	CHECK(vars->get("speed").operator double() == doctest::Approx(2.5)); // What an advance expression reads.
	Animators::set_integer(tree, "speed", 3);
	CHECK(Animators::get_integer(tree, "speed") == 3);

	// A trigger stays set until it is reset.
	vars->set_value("jump", false);
	Animators::set_trigger(tree, "jump");
	CHECK(Animators::get_bool(tree, "jump"));
	Animators::reset_trigger(tree, "jump");
	CHECK_FALSE(Animators::get_bool(tree, "jump"));
	CHECK(Animators::get_parameter_names(tree).has("speed"));

	SceneTree::get_singleton()->get_root()->remove_child(go);
	memdelete(go);
}

TEST_CASE("[SceneTree][Animators] a trigger stays set until the transition took it") {
	Node *go = memnew(Node);
	AnimationPlayer *player = memnew(AnimationPlayer);
	player->set_name("Player");
	AnimationTree *tree = memnew(AnimationTree);
	tree->set_name("Tree");
	go->add_child(player);
	go->add_child(tree);
	Ref<AnimationLibrary> lib;
	lib.instantiate();
	for (const char *n : { "idle", "shown" }) {
		Ref<Animation> a;
		a.instantiate();
		a->set_length(0.1);
		a->set_loop_mode(Animation::LOOP_LINEAR);
		lib->add_animation(n, a);
	}
	player->add_animation_library("", lib);
	Ref<AnimationNodeStateMachine> sm;
	sm.instantiate();
	Ref<AnimationNodeAnimation> idle;
	idle.instantiate();
	idle->set_animation("idle");
	Ref<AnimationNodeAnimation> shown;
	shown.instantiate();
	shown->set_animation("shown");
	sm->add_node("Start state", idle);
	sm->add_node("Show", shown);
	Ref<AnimationNodeStateMachineTransition> start;
	start.instantiate();
	start->set_advance_mode(AnimationNodeStateMachineTransition::ADVANCE_MODE_AUTO);
	sm->add_transition("Start", "Start state", start);
	Ref<AnimationNodeStateMachineTransition> take;
	take.instantiate();
	take->set_advance_mode(AnimationNodeStateMachineTransition::ADVANCE_MODE_AUTO);
	take->set_advance_condition("show");
	take->set_xfade_time(0.0);
	sm->add_transition("Start state", "Show", take);
	tree->set_animation_player(NodePath("../Player"));
	tree->set_root_animation_node(sm);
	SceneTree::get_singleton()->get_root()->add_child(go);
	tree->set_active(true);
	tree->advance(0.05);
	tree->advance(0.05);
	{
		Ref<AnimationNodeStateMachinePlayback> first = tree->get("parameters/playback");
		REQUIRE(first.is_valid());
		CHECK(String(first->get_current_node()) == "Start state");
	}

	// Set while the tree has not moved on: several frames pass without the tree being advanced, then it runs.
	Animators::set_trigger(tree, "show");
	for (int i = 0; i < 8; i++) {
		SceneTree::get_singleton()->emit_signal("process_frame");
	}
	CHECK(Animators::get_bool(tree, "show"));
	tree->advance(0.05);
	tree->advance(0.05);
	Ref<AnimationNodeStateMachinePlayback> pb = tree->get("parameters/playback");
	REQUIRE(pb.is_valid());
	CHECK(String(pb->get_current_node()) == "Show");
	// Taken: the next frame resets it.
	SceneTree::get_singleton()->emit_signal("process_frame");
	SceneTree::get_singleton()->emit_signal("process_frame");
	CHECK_FALSE(Animators::get_bool(tree, "show"));

	SceneTree::get_singleton()->get_root()->remove_child(go);
	memdelete(go);
}

} // namespace TestAnimators
