/**************************************************************************/
/*  skin_bone_driver.h                                                    */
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

#include "scene/main/node.h"

#ifndef _3D_DISABLED

class Skeleton3D;
class Node3D;

// Lets the bone objects of an imported Unity prefab drive a skeleton: child of a Skeleton3D, bone i of the skeleton follows the
// Node3D at bone_nodes[i]. Animations, scripts and physics move those nodes (as they move the bone Transforms in Unity); each
// frame, after them, the pose of the skeleton bone becomes its rest pose plus what the node moved since the first frame. The
// change is taken in skeleton space (bone object seen from the skeleton), so a different bone axis or a different parent chain in
// the model file does not matter: the world misalignment of the two rigs is estimated once from the first driven bone (M), the
// axis difference of every bone from its rest pose (C), and the target is rotation = M * now * C, position = rest position + the
// moved distance rotated by M and scaled by the unit ratio between the skeleton's and the nodes' bone lengths. Scales follow the
// ratio of the local scales.
class SkinBoneDriver : public Node {
	GDCLASS(SkinBoneDriver, Node);

	struct Bone {
		ObjectID node;
		Transform3D first; // Local transform of the node when driving started.
		Transform3D last_world; // World transform applied last.
		Transform3D last_skel; // The same seen from the skeleton: only a change of this moves the bone (a parent that is placed anew does not).
		Quaternion first_skel; // Rotation of the node in skeleton space when driving started.
		Vector3 first_skel_origin;
		Quaternion axis; // C: node axes to rest axes.
		bool captured = false;
	};

	Array bone_nodes; // NodePath per skeleton bone ("" = not driven).
	Vector<Bone> bones;
	bool prepared = false;
	real_t unit_scale = 1.0;
	int agreeing_rotations = 0;
	int driven = 0;
	int aligned = 0;
	int moved_last_frame = 0;
	Quaternion misalignment; // M

	void _prepare();
	void _update();
	Skeleton3D *_skeleton() const;

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void set_bone_nodes(const Array &p_nodes);
	Array get_bone_nodes() const { return bone_nodes; }
	// For traces: how many bones are driven, the unit ratio and how many rest rotations of nodes and skeleton agree.
	Dictionary get_debug_info();
	// One bone for traces: name, rest, pose, driving object (path, first and current world transform), axis difference.
	Dictionary get_bone_debug(int p_bone);
};

#endif // _3D_DISABLED
