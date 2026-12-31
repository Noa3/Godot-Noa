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
#include "../layer_filter.h"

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

TEST_CASE("[SceneTree][Animators] a layer overrides only what its current state animates") {
	Node *go = memnew(Node);
	Node3D *x = memnew(Node3D);
	x->set_name("X");
	Node3D *y = memnew(Node3D);
	y->set_name("Y");
	AnimationPlayer *player = memnew(AnimationPlayer);
	player->set_name("Player");
	AnimationTree *tree = memnew(AnimationTree);
	tree->set_name("Tree");
	go->add_child(x);
	go->add_child(y);
	go->add_child(player);
	go->add_child(tree);
	Ref<AnimationLibrary> lib;
	lib.instantiate();
	auto make = [&](const char *name, const Vector<Pair<String, double>> &p_tracks) {
		Ref<Animation> a;
		a.instantiate();
		a->set_length(1.0);
		a->set_loop_mode(Animation::LOOP_LINEAR);
		for (const Pair<String, double> &t : p_tracks) {
			int ti = a->add_track(Animation::TYPE_SCALE_3D);
			a->track_set_path(ti, NodePath(t.first));
			a->scale_track_insert_key(ti, 0.0, Vector3(t.second, t.second, t.second));
			a->scale_track_insert_key(ti, 1.0, Vector3(t.second, t.second, t.second));
		}
		lib->add_animation(name, a);
	};
	make("base", { Pair<String, double>("X", 2.0), Pair<String, double>("Y", 2.0) });
	make("idle", { Pair<String, double>("Y", 3.0) });
	make("pose", { Pair<String, double>("X", 5.0), Pair<String, double>("Y", 3.0) });
	player->add_animation_library("", lib);
	auto machine = [&](const char *first, const char *second) {
		Ref<AnimationNodeStateMachine> sm;
		sm.instantiate();
		Ref<AnimationNodeAnimation> a;
		a.instantiate();
		a->set_animation(first);
		sm->add_node("One", a);
		if (second) {
			Ref<AnimationNodeAnimation> b;
			b.instantiate();
			b->set_animation(second);
			sm->add_node("Two", b);
		}
		Ref<AnimationNodeStateMachineTransition> t;
		t.instantiate();
		t->set_advance_mode(AnimationNodeStateMachineTransition::ADVANCE_MODE_AUTO);
		sm->add_transition("Start", "One", t);
		return sm;
	};
	Ref<AnimationNodeBlendTree> bt;
	bt.instantiate();
	Ref<AnimationNodeStateMachine> layer0 = machine("base", nullptr);
	Ref<AnimationNodeStateMachine> layer1 = machine("idle", "pose");
	Ref<AnimationNodeBlend2> mix;
	mix.instantiate();
	mix->set_filter_enabled(true);
	mix->set_filter_path(NodePath("X"), true);
	mix->set_filter_path(NodePath("Y"), true);
	bt->add_node("Layer0", layer0);
	bt->add_node("Layer1", layer1);
	bt->add_node("Mix1", mix);
	bt->connect_node("Mix1", 0, "Layer0");
	bt->connect_node("Mix1", 1, "Layer1");
	bt->connect_node("output", 0, "Mix1");
	tree->set_animation_player(NodePath("../Player"));
	tree->set_root_animation_node(bt);
	UnityLayerFilter *filter = memnew(UnityLayerFilter);
	filter->set_name("LayerFilter");
	tree->add_child(filter);
	SceneTree::get_singleton()->get_root()->add_child(go);
	tree->set_active(true);
	tree->set("parameters/Mix1/blend_amount", 1.0);
	for (int i = 0; i < 3; i++) {
		tree->advance(0.05);
	}
	filter->update_filters();
	tree->advance(0.05);
	// The layer plays "idle": it animates Y only, so X keeps the base layer's value (without the filter it dropped to 1).
	CHECK(x->get_scale().x == doctest::Approx(2.0));
	CHECK(y->get_scale().x == doctest::Approx(3.0));
	Ref<AnimationNodeStateMachinePlayback> pb = tree->get("parameters/Layer1/playback");
	pb->start("Two", true);
	tree->advance(0.05);
	filter->update_filters();
	tree->advance(0.05);
	tree->advance(0.05);
	CHECK(x->get_scale().x == doctest::Approx(5.0));
	CHECK(y->get_scale().x == doctest::Approx(3.0));

	SceneTree::get_singleton()->get_root()->remove_child(go);
	memdelete(go);
}

} // namespace TestAnimators
