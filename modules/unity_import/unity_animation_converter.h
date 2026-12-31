/**************************************************************************/
/*  unity_animation_converter.h                                           */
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
#include "unity_physics_converter.h"
#include "unity_yaml.h"

#include "scene/2d/node_2d.h"
#include "scene/resources/animation.h"

// Unity Animator and animation clips to AnimationPlayer + AnimationTree (2D scenes).
//  - A clip (.anim) becomes an Animation: position/rotation/scale curves, sprite swaps (m_Sprite), enabled/active
//    flags, color channels, loop flag and animation events (as method calls).
//  - A controller (.controller) becomes an AnimationNodeStateMachine: states, transitions with exit time and
//    conditions (as advance expressions on the Animator's node), "Any State", sub state machines and 1D/2D blend trees.
// Track paths are relative to the Animator's node, which is the AnimationPlayer's root.
class UnityAnimationConverter {
public:
	// Converts one clip file. p_go is the Animator's node, used to check that the animated nodes exist.
	static Ref<Animation> convert_clip(const String &p_path, const Node *p_go, UnityPhysicsConverter::Host *p_host);

	// A clip that lives inside a model file (FBX...): the imported animation with its bone tracks, pointed at the
	// skeleton below p_go. p_file_id selects the clip through the model's .meta (name table).
	static Ref<Animation> clip_from_model(const String &p_path, int64_t p_file_id, const Node *p_go, UnityPhysicsConverter::Host *p_host);

	// Adds "AnimationPlayer" (all clips of the controller) and "AnimationTree" (the state machine) to p_go.
	static void build_animator(Node *p_go, const Dictionary &p_animator, UnityPhysicsConverter::Host *p_host);

	// Godot blends every animated property from an "init" value, which is ZERO unless the player has a RESET animation: a property that no
	// playing clip writes (the clip of the current state does not animate it) then becomes 0 (scale 0, visible false, colour transparent).
	// Unity keeps such a property at the value of the scene file. This adds a RESET animation to every player of the converted tree with the
	// current (scene file) value of every property any of its clips animates. Called once on the finished tree.
	static void add_reset_animations(Node *p_root);

	// 3D scenes: every Node3D with a stashed Animator gets its AnimationPlayer and AnimationTree (transform and
	// visibility curves, state machines, layers with weights, blending modes and transform masks).
	static void build_animators_3d(Node *p_root, UnityPhysicsConverter::Host *p_host);

	// Unity condition modes: 1 If, 2 IfNot, 3 Greater, 4 Less, 6 Equals, 7 NotEqual. Returns an expression such as
	// "speed > 0.5 and grounded", evaluated on the Animator's node.
	// Parameter names as the AnimatorVariables node stores them (letters, digits and underscores).
	static String variable_name(const String &p_name);
	static String condition_expression(const Array &p_conditions);
};
