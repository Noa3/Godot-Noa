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

#include "../animators.h"

#include "scene/animation/animation_blend_tree.h"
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

} // namespace TestAnimators
