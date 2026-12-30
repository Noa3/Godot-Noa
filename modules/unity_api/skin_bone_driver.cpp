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
#include "scene/3d/node_3d.h"
#include "scene/3d/skeleton_3d.h"

Skeleton3D *SkinBoneDriver::_skeleton() const {
	return Object::cast_to<Skeleton3D>(get_parent());
}

void SkinBoneDriver::set_bone_nodes(const Array &p_nodes) {
	bone_nodes = p_nodes;
	prepared = false;
}

void SkinBoneDriver::_prepare() {
	prepared = true;
	bones.clear();
	driven = 0;
	agreeing_rotations = 0;
	Skeleton3D *skeleton = _skeleton();
	if (!skeleton) {
		return;
	}
	bones.resize(bone_nodes.size());
	Vector<real_t> ratios;
	for (int i = 0; i < bone_nodes.size() && i < skeleton->get_bone_count(); i++) {
		const NodePath path = bone_nodes[i];
		Node3D *n = path.is_empty() ? nullptr : Object::cast_to<Node3D>(get_node_or_null(path));
		if (!n) {
			continue;
		}
		Bone &b = bones.write[i];
		b.node = n->get_instance_id();
		b.first = n->get_transform();
		b.last = b.first;
		b.captured = true;
		driven++;
		const Transform3D rest = skeleton->get_bone_rest(i);
		const real_t node_len = b.first.origin.length();
		const real_t rest_len = rest.origin.length();
		if (node_len > 1e-6 && rest_len > 1e-6) {
			ratios.push_back(rest_len / node_len);
		}
		if (rest.basis.get_rotation_quaternion().angle_to(b.first.basis.get_rotation_quaternion()) < 0.1) {
			agreeing_rotations++;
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
	}
	for (int i = 0; i < bones.size(); i++) {
		Bone &b = bones.write[i];
		if (!b.captured) {
			continue;
		}
		Node3D *n = ObjectDB::get_instance<Node3D>(b.node);
		if (!n) {
			b.captured = false;
			continue;
		}
		const Transform3D now = n->get_transform();
		if (now == b.last) {
			continue;
		}
		b.last = now;
		const Transform3D rest = skeleton->get_bone_rest(i);
		const Quaternion rest_q = rest.basis.get_rotation_quaternion();
		const Quaternion q = rest_q * (b.first.basis.get_rotation_quaternion().inverse() * now.basis.get_rotation_quaternion());
		const Vector3 first_scale = b.first.basis.get_scale();
		const Vector3 now_scale = now.basis.get_scale();
		const Vector3 rest_scale = rest.basis.get_scale();
		Vector3 scale = rest_scale;
		for (int k = 0; k < 3; k++) {
			if (Math::abs(first_scale[k]) > 1e-9) {
				scale[k] = rest_scale[k] * now_scale[k] / first_scale[k];
			}
		}
		skeleton->set_bone_pose_position(i, rest.origin + (now.origin - b.first.origin) * unit_scale);
		skeleton->set_bone_pose_rotation(i, q.normalized());
		skeleton->set_bone_pose_scale(i, scale);
	}
}

void SkinBoneDriver::_notification(int p_what) {
	switch (p_what) {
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
	return d;
}

void SkinBoneDriver::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_bone_nodes", "nodes"), &SkinBoneDriver::set_bone_nodes);
	ClassDB::bind_method(D_METHOD("get_bone_nodes"), &SkinBoneDriver::get_bone_nodes);
	ClassDB::bind_method(D_METHOD("get_debug_info"), &SkinBoneDriver::get_debug_info);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "bone_nodes", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_bone_nodes", "get_bone_nodes");
}

#endif // _3D_DISABLED
