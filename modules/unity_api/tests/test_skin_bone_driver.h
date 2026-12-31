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
		(i == 0 ? root : nodes[i - 1])->add_child(n); // The bone objects form a chain, like the bones.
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
	MESSAGE(vformat("bone 40: %s expected %s", String(Variant(skeletons[3]->get_bone_pose_rotation(40))), String(Variant(Quaternion(Vector3(0, 0, 1), 0.4)))));
	CHECK(skeletons[3]->get_bone_pose_rotation(40).angle_to(Quaternion(Vector3(0, 0, 1), 0.4)) < 1e-3);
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

TEST_CASE("[SceneTree][SkinBoneDriver] A bone object with other axes than the rest bone still moves the bone by its own change") {
	Node3D *root = memnew(Node3D);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Node3D *n0 = memnew(Node3D);
	root->add_child(n0);
	Node3D *n1 = memnew(Node3D);
	n1->set_position(Vector3(0, 1, 0));
	n0->add_child(n1);
	Skeleton3D *sk = memnew(Skeleton3D);
	sk->set_rotation(Vector3(Math::PI / 2, 0, 0)); // The model file puts the rig in another orientation than the prefab.
	root->add_child(sk);
	sk->add_bone("a");
	sk->add_bone("b");
	sk->set_bone_parent(1, 0);
	sk->set_bone_rest(0, Transform3D());
	sk->set_bone_rest(1, Transform3D(Basis(Vector3(0, 0, 1), Math::PI / 2), Vector3(0, 1, 0))); // Its axes are turned against the object's.
	SkinBoneDriver *driver = memnew(SkinBoneDriver);
	sk->add_child(driver);
	Array paths;
	paths.push_back(driver->get_path_to(n0));
	paths.push_back(driver->get_path_to(n1));
	driver->set_bone_nodes(paths);
	SceneTree::get_singleton()->process(0.016);
	Dictionary info = driver->call("get_debug_info");
	CHECK(int(info["driven"]) == 2);
	CHECK(int(info["axes_aligned"]) == 1);
	n1->set_basis(Basis(Vector3(1, 0, 0), Math::PI / 6));
	SceneTree::get_singleton()->process(0.016);
	const Quaternion expected = Quaternion(Vector3(1, 0, 0), Math::PI / 6) * Quaternion(Vector3(0, 0, 1), Math::PI / 2);
	CHECK(sk->get_bone_pose_rotation(1).angle_to(expected) < 1e-3);
	CHECK(sk->get_bone_pose_rotation(0).angle_to(Quaternion()) < 1e-3);
	memdelete(root);
}

TEST_CASE("[SceneTree][SkinBoneDriver] A bone object scaled to zero and back hides the part without errors or NaN") {
	Node3D *root = memnew(Node3D);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Node3D *n0 = memnew(Node3D);
	root->add_child(n0);
	Node3D *n1 = memnew(Node3D);
	n1->set_position(Vector3(0, 1, 0));
	n0->add_child(n1);
	Skeleton3D *sk = memnew(Skeleton3D);
	root->add_child(sk);
	sk->add_bone("a");
	sk->add_bone("b");
	sk->set_bone_parent(1, 0);
	sk->set_bone_rest(0, Transform3D());
	sk->set_bone_rest(1, Transform3D(Basis(), Vector3(0, 1, 0)));
	SkinBoneDriver *driver = memnew(SkinBoneDriver);
	sk->add_child(driver);
	Array paths;
	paths.push_back(driver->get_path_to(n0));
	paths.push_back(driver->get_path_to(n1));
	driver->set_bone_nodes(paths);
	SceneTree::get_singleton()->process(0.016);
	n1->set_rotation(Vector3(0, 0, 0.5));
	SceneTree::get_singleton()->process(0.016);
	n1->set_scale(Vector3(0, 0, 0)); // Hidden: the scale goes to zero while the rotation stays.
	SceneTree::get_singleton()->process(0.016);
	CHECK(sk->get_bone_pose_scale(1).is_zero_approx());
	CHECK(sk->get_bone_pose_rotation(1).is_finite());
	CHECK(n1->get_quaternion().angle_to(Quaternion(Vector3(0, 0, 1), 0.5)) < 1e-3); // The node still tells its rotation.
	n0->set_scale(Vector3(0, 0, 0)); // The parent too: nothing below it has a rotation to read.
	SceneTree::get_singleton()->process(0.016);
	CHECK(sk->get_bone_pose_rotation(0).is_finite());
	CHECK(Quaternion(n0->get_global_transform().basis.get_rotation_quaternion()).is_finite());
	n0->set_scale(Vector3(1, 1, 1));
	n1->set_scale(Vector3(1, 1, 1));
	SceneTree::get_singleton()->process(0.016);
	CHECK(sk->get_bone_pose_scale(1).is_equal_approx(Vector3(1, 1, 1)));
	CHECK(sk->get_bone_pose_rotation(1).angle_to(Quaternion(Vector3(0, 0, 1), 0.5)) < 1e-3);
	memdelete(root);
}

TEST_CASE("[SceneTree][SkinBoneDriver] A rig below scaled parents keeps its shape when nothing moves, also when the parent scale changes") {
	Node3D *holder = memnew(Node3D);
	holder->set_scale(Vector3(1e-6, 1e-6, 1e-6)); // The placeholder scale of a canvas holder before its first placement.
	SceneTree::get_singleton()->get_root()->add_child(holder);
	Node3D *prefab = memnew(Node3D);
	prefab->set_scale(Vector3(80, 80, 80));
	holder->add_child(prefab);
	const int count = 6;
	Vector<Node3D *> nodes;
	for (int i = 0; i < count; i++) {
		Node3D *n = memnew(Node3D);
		n->set_position(Vector3(0, 0.1, 0));
		// Axes differ from the skeleton's for every second bone.
		n->set_basis(Basis(Vector3(1, 0, 0), i % 2 ? Math::PI / 2 : 0.0));
		(i == 0 ? prefab : nodes[i - 1])->add_child(n);
		nodes.push_back(n);
	}
	Skeleton3D *sk = memnew(Skeleton3D);
	sk->set_scale(Vector3(0.01, 0.01, 0.01)); // Model in centimetres.
	prefab->add_child(sk);
	for (int i = 0; i < count; i++) {
		sk->add_bone(vformat("b%d", i));
		if (i > 0) {
			sk->set_bone_parent(i, i - 1);
		}
		sk->set_bone_rest(i, Transform3D(Basis(), Vector3(0, 10, 0)));
	}
	sk->reset_bone_poses();
	SkinBoneDriver *driver = memnew(SkinBoneDriver);
	sk->add_child(driver);
	Array paths;
	for (int i = 0; i < count; i++) {
		paths.push_back(driver->get_path_to(nodes[i]));
	}
	driver->set_bone_nodes(paths);
	SceneTree::get_singleton()->process(0.016);
	Dictionary info = driver->call("get_debug_info");
	MESSAGE(vformat("start: %s", String(Variant(info))));
	const Vector3 rest_box = Vector3(info["bones_box_size"]);
	CHECK(rest_box.y == doctest::Approx(50.0));
	CHECK(double(info["unit_scale"]) == doctest::Approx(1.0)); // Centimetres below a scaled prefab are the same size as the bone objects.
	holder->set_scale(Vector3(0.0084, 0.0084, 0.0084));
	SceneTree::get_singleton()->process(0.016);
	info = driver->call("get_debug_info");
	MESSAGE(vformat("after the parent scale changed: %s", String(Variant(info))));
	CHECK(Vector3(info["bones_box_size"]).length() > 1.0);
	CHECK(Vector3(info["bones_box_size"]).is_equal_approx(rest_box));
	CHECK(int(info["bones_zero_scaled"]) == 0);
	for (int i = 0; i < count; i++) {
		const Dictionary b = driver->call("get_bone_debug", i);
		MESSAGE(vformat("bone %d pose %s scale %s", i, String(Variant(b["pose_position"])), String(Variant(b["pose_scale"]))));
	}
	memdelete(holder);
}

TEST_CASE("[SceneTree][SkinBoneDriver] The pose the bone objects have when the scene is ready is the reference, not the first animated frame") {
	Node3D *root = memnew(Node3D);
	Node3D *n0 = memnew(Node3D);
	root->add_child(n0);
	Skeleton3D *sk = memnew(Skeleton3D);
	root->add_child(sk);
	sk->add_bone("a");
	sk->set_bone_rest(0, Transform3D());
	sk->reset_bone_poses();
	SkinBoneDriver *driver = memnew(SkinBoneDriver);
	sk->add_child(driver);
	Array paths;
	paths.push_back(driver->get_path_to(n0));
	driver->set_bone_nodes(paths);
	SceneTree::get_singleton()->get_root()->add_child(root);
	n0->set_rotation(Vector3(0, 0, 0.5)); // What the first animation tick does, before the driver's first frame.
	SceneTree::get_singleton()->process(0.016);
	CHECK(sk->get_bone_pose_rotation(0).angle_to(Quaternion(Vector3(0, 0, 1), 0.5)) < 1e-3);
	memdelete(root);
}

} // namespace TestSkinBoneDriver
