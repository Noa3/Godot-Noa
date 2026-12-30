/**************************************************************************/
/*  test_skin_bone_driver.h                                               */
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

#include "../skin_bone_driver.h"

#include "core/os/os.h"
#include "scene/3d/node_3d.h"
#include "scene/3d/skeleton_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

namespace TestSkinBoneDriver {

TEST_CASE("[SceneTree][SkinBoneDriver] Bone objects move the bones of a skeleton, also for 82 bones on 7 skeletons") {
	Node3D *root = memnew(Node3D);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Vector<Node3D *> nodes;
	for (int i = 0; i < 82; i++) {
		Node3D *n = memnew(Node3D);
		n->set_position(Vector3(0, 0.1, 0));
		root->add_child(n);
		nodes.push_back(n);
	}
	Vector<Skeleton3D *> skeletons;
	for (int s = 0; s < 7; s++) {
		Skeleton3D *sk = memnew(Skeleton3D);
		root->add_child(sk);
		Array paths;
		for (int i = 0; i < 82; i++) {
			sk->add_bone(vformat("b%d", i));
			if (i > 0) {
				sk->set_bone_parent(i, i - 1);
			}
			sk->set_bone_rest(i, Transform3D(Basis(), Vector3(0, 0.1, 0)));
		}
		SkinBoneDriver *driver = memnew(SkinBoneDriver);
		sk->add_child(driver);
		for (int i = 0; i < 82; i++) {
			paths.push_back(driver->get_path_to(nodes[i]));
		}
		driver->set_bone_nodes(paths);
		skeletons.push_back(sk);
	}
	SceneTree::get_singleton()->process(0.016);
	for (int i = 0; i < 82; i++) {
		nodes[i]->set_rotation(Vector3(0, 0, 0.01 * i));
	}
	SceneTree::get_singleton()->process(0.016);
	CHECK(skeletons[3]->get_bone_pose_rotation(40).is_equal_approx(Quaternion(Vector3(0, 0, 1), 0.4)));
	// Cost of a frame in which every bone moved (not a pass/fail value).
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	const int frames = 50;
	for (int f = 0; f < frames; f++) {
		for (int i = 0; i < 82; i++) {
			nodes[i]->set_rotation(Vector3(0, 0, 0.01 * i + 0.001 * (f + 1)));
		}
		SceneTree::get_singleton()->process(0.016);
	}
	MESSAGE(vformat("82 bones x 7 skeletons, all moving: %.3f ms per frame including the tree update (unoptimized build)", (OS::get_singleton()->get_ticks_usec() - start) / 1000.0 / frames));
	memdelete(root);
}

} // namespace TestSkinBoneDriver
