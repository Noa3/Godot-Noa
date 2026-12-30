/**************************************************************************/
/*  skin_bone_driver.cpp                                                  */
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

#include "skin_bone_driver.h"

#ifndef _3D_DISABLED

#include "core/object/class_db.h"
#include "core/templates/local_vector.h"
#include "scene/3d/node_3d.h"
#include "scene/3d/skeleton_3d.h"

Skeleton3D *SkinBoneDriver::_skeleton() const {
	return Object::cast_to<Skeleton3D>(get_parent());
}

void SkinBoneDriver::set_bone_nodes(const Array &p_nodes) {
	bone_nodes = p_nodes;
	prepared = false;
}

static Quaternion _rotation_of(const Basis &p_basis) {
	return p_basis.orthonormalized().get_rotation_quaternion();
}

void SkinBoneDriver::_prepare() {
	prepared = true;
	bones.clear();
	driven = 0;
	aligned = 0;
	agreeing_rotations = 0;
	misalignment = Quaternion();
	Skeleton3D *skeleton = _skeleton();
	if (!skeleton || !skeleton->is_inside_tree()) {
		prepared = false;
		return;
	}
	const Transform3D skeleton_inverse = skeleton->get_global_transform().affine_inverse();
	bones.resize(bone_nodes.size());
	Vector<real_t> ratios;
	bool have_misalignment = false;
	for (int i = 0; i < bone_nodes.size() && i < skeleton->get_bone_count(); i++) {
		const NodePath path = bone_nodes[i];
		Node3D *n = path.is_empty() ? nullptr : Object::cast_to<Node3D>(get_node_or_null(path));
		if (!n || !n->is_inside_tree()) {
			continue;
		}
		Bone &b = bones.write[i];
		b.node = n->get_instance_id();
		b.first = n->get_transform();
		b.last_world = n->get_global_transform();
		b.last_skel = skeleton_inverse * b.last_world;
		b.captured = true;
		driven++;
		const Transform3D in_skeleton = skeleton_inverse * b.last_world;
		b.first_skel = _rotation_of(in_skeleton.basis);
		b.first_skel_origin = in_skeleton.origin;
		const Transform3D rest = skeleton->get_bone_rest(i);
		if (_rotation_of(rest.basis).angle_to(_rotation_of(b.first.basis)) < 0.1) {
			agreeing_rotations++;
		}
		const Quaternion rest_global = _rotation_of(skeleton->get_bone_global_rest(i).basis);
		if (!have_misalignment) {
			misalignment = rest_global * b.first_skel.inverse();
			have_misalignment = true;
		}
		b.axis = (misalignment * b.first_skel).inverse() * rest_global;
		if (b.axis.get_angle() < 0.1) {
			aligned++;
		}
	}
	// The unit ratio between model and prefab: the length of the bone segments in skeleton space, rest pose against the bone objects
	// (both sides already carry their parents' scales, so a rig in centimetres below a scaled prefab gives 1).
	for (int i = 0; i < bones.size() && i < skeleton->get_bone_count(); i++) {
		const int parent = skeleton->get_bone_parent(i);
		if (!bones[i].captured || parent < 0 || parent >= bones.size() || !bones[parent].captured) {
			continue;
		}
		const real_t node_len = bones[i].first_skel_origin.distance_to(bones[parent].first_skel_origin);
		const real_t rest_len = skeleton->get_bone_global_rest(i).origin.distance_to(skeleton->get_bone_global_rest(parent).origin);
		if (node_len > 1e-6 && rest_len > 1e-6) {
			ratios.push_back(rest_len / node_len);
		}
	}
	unit_scale = 1.0;
	if (!ratios.is_empty()) {
		ratios.sort();
		unit_scale = ratios[ratios.size() / 2];
	}
}

void SkinBoneDriver::_update() {
	Skeleton3D *skeleton = _skeleton();
	if (!skeleton) {
		return;
	}
	if (!prepared) {
		_prepare();
		if (!prepared) {
			return;
		}
	}
	bool changed = false;
	const Transform3D skeleton_now = skeleton->get_global_transform();
	for (int i = 0; i < bones.size(); i++) {
		Bone &b = bones.write[i];
		if (!b.captured) {
			continue;
		}
		Node3D *n = ObjectDB::get_instance<Node3D>(b.node);
		if (!n || !n->is_inside_tree()) {
			b.captured = false;
			continue;
		}
		if (!(skeleton_now.affine_inverse() * n->get_global_transform()).is_equal_approx(b.last_skel)) {
			changed = true;
		}
	}
	if (!changed) {
		return;
	}
	const Transform3D skeleton_inverse = skeleton->get_global_transform().affine_inverse();
	const int count = skeleton->get_bone_count();
	moved_last_frame = 0;
	LocalVector<Transform3D> global_poses;
	global_poses.resize(count);
	for (int i = 0; i < count; i++) {
		const int parent = skeleton->get_bone_parent(i);
		Transform3D parent_global;
		if (parent >= 0) {
			parent_global = parent < i ? global_poses[parent] : skeleton->get_bone_global_pose(parent);
		}
		Transform3D pose = skeleton->get_bone_pose(i);
		if (i < bones.size() && bones[i].captured) {
			Bone &b = bones.write[i];
			Node3D *n = ObjectDB::get_instance<Node3D>(b.node);
			if (n) {
				const Transform3D world = n->get_global_transform();
				b.last_world = world;
				b.last_skel = skeleton_inverse * world;
				const Vector3 first_scale_now = b.first.basis.get_scale();
				const Vector3 now_scale_now = n->get_transform().basis.get_scale();
				if (world.basis.get_column(0).length_squared() < CMP_EPSILON2 || world.basis.get_column(1).length_squared() < CMP_EPSILON2 || world.basis.get_column(2).length_squared() < CMP_EPSILON2) {
					// Scaled to zero (the usual way to hide a part): the bone keeps its last rotation and position, only its scale follows.
					const Transform3D rest0 = skeleton->get_bone_rest(i);
					Vector3 zero_scale = rest0.basis.get_scale();
					for (int k = 0; k < 3; k++) {
						zero_scale[k] = Math::abs(first_scale_now[k]) > 1e-9 ? zero_scale[k] * now_scale_now[k] / first_scale_now[k] : zero_scale[k];
					}
					skeleton->set_bone_pose_scale(i, zero_scale);
					pose = Transform3D(Basis(skeleton->get_bone_pose_rotation(i)).scaled_local(zero_scale), skeleton->get_bone_pose_position(i));
					global_poses[i] = parent_global * pose;
					continue;
				}
				moved_last_frame++;
				const Transform3D in_skeleton = skeleton_inverse * world;
				const Transform3D rest = skeleton->get_bone_rest(i);
				const Quaternion rest_global_q = _rotation_of(skeleton->get_bone_global_rest(i).basis);
				const Vector3 rest_global_origin = skeleton->get_bone_global_rest(i).origin;
				const Quaternion target_q = (misalignment * _rotation_of(in_skeleton.basis) * b.axis).normalized();
				const Vector3 target_origin = rest_global_origin + misalignment.xform((in_skeleton.origin - b.first_skel_origin)) * unit_scale;
				(void)rest_global_q;
				Transform3D target(Basis(target_q), target_origin);
				Transform3D local = parent_global.affine_inverse() * target;
				const Vector3 first_scale = b.first.basis.get_scale();
				const Vector3 now_scale = n->get_transform().basis.get_scale();
				const Vector3 rest_scale = rest.basis.get_scale();
				Vector3 scale = rest_scale;
				for (int k = 0; k < 3; k++) {
					if (Math::abs(first_scale[k]) > 1e-9) {
						scale[k] = rest_scale[k] * now_scale[k] / first_scale[k];
					}
				}
				const Quaternion local_q = _rotation_of(local.basis);
				skeleton->set_bone_pose_position(i, local.origin);
				skeleton->set_bone_pose_rotation(i, local_q);
				skeleton->set_bone_pose_scale(i, scale);
				pose = Transform3D(Basis(local_q).scaled_local(scale), local.origin);
			}
		}
		global_poses[i] = parent_global * pose;
	}
}

void SkinBoneDriver::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			// The state of the bone objects now is the state of the file (no clip has run yet): it stands for the bind pose. Capturing
			// at the first frame instead would take the first animated pose for it.
			if (!prepared) {
				_prepare();
			}
		} break;
		case NOTIFICATION_ENTER_TREE: {
			// After the animation update and the late scripts of the frame, before the skeleton is drawn.
			set_process_priority(20000);
			set_process_internal(false);
			set_process(true);
		} break;
		case NOTIFICATION_PROCESS: {
			_update();
		} break;
	}
}

Dictionary SkinBoneDriver::get_debug_info() {
	if (!prepared) {
		_prepare();
	}
	Dictionary d;
	d["bones"] = bone_nodes.size();
	d["driven"] = driven;
	d["unit_scale"] = unit_scale;
	d["rest_rotations_agree"] = agreeing_rotations;
	d["axes_aligned"] = aligned;
	d["moved_last_frame"] = moved_last_frame;
	// Where the bones are now: the box around all bone origins (a collapsed skin is a box of size zero) and the bones with a zero scale.
	Skeleton3D *skeleton = _skeleton();
	if (skeleton && skeleton->get_bone_count() > 0) {
		AABB box;
		int zero_scaled = 0;
		for (int i = 0; i < skeleton->get_bone_count(); i++) {
			const Transform3D g = skeleton->get_bone_global_pose(i);
			if (i == 0) {
				box = AABB(g.origin, Vector3());
			} else {
				box.expand_to(g.origin);
			}
			if (skeleton->get_bone_pose_scale(i).length_squared() < CMP_EPSILON2) {
				zero_scaled++;
			}
		}
		d["bones_box_size"] = box.size;
		d["bones_zero_scaled"] = zero_scaled;
		d["bone_count"] = skeleton->get_bone_count();
	}
	return d;
}

Dictionary SkinBoneDriver::get_bone_debug(int p_bone) {
	Dictionary d;
	Skeleton3D *skeleton = _skeleton();
	if (!skeleton || p_bone < 0 || p_bone >= skeleton->get_bone_count()) {
		return d;
	}
	d["name"] = skeleton->get_bone_name(p_bone);
	d["parent"] = skeleton->get_bone_parent(p_bone);
	d["rest"] = skeleton->get_bone_rest(p_bone);
	d["pose_position"] = skeleton->get_bone_pose_position(p_bone);
	d["pose_rotation"] = skeleton->get_bone_pose_rotation(p_bone);
	d["pose_scale"] = skeleton->get_bone_pose_scale(p_bone);
	d["driven"] = false;
	if (p_bone < bones.size() && bones[p_bone].captured) {
		Node3D *n = ObjectDB::get_instance<Node3D>(bones[p_bone].node);
		if (n) {
			d["driven"] = true;
			d["object"] = String(n->get_path());
			d["object_world"] = n->get_global_transform();
			d["object_world_scale"] = n->get_global_transform().basis.get_scale();
			d["object_local_scale"] = n->get_scale();
			d["applied_world"] = bones[p_bone].last_world;
			d["axis_angle"] = bones[p_bone].axis.get_angle();
		}
	}
	return d;
}

void SkinBoneDriver::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_bone_debug", "bone"), &SkinBoneDriver::get_bone_debug);
	ClassDB::bind_method(D_METHOD("set_bone_nodes", "nodes"), &SkinBoneDriver::set_bone_nodes);
	ClassDB::bind_method(D_METHOD("get_bone_nodes"), &SkinBoneDriver::get_bone_nodes);
	ClassDB::bind_method(D_METHOD("get_debug_info"), &SkinBoneDriver::get_debug_info);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "bone_nodes", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_bone_nodes", "get_bone_nodes");
}

#endif // _3D_DISABLED
