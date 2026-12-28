/**************************************************************************/
/*  ik_posing_editor.cpp                                                  */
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

#ifdef TOOLS_ENABLED

#include "ik_posing_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/gui/editor_toaster.h"
#include "editor/scene/3d/node_3d_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/3d/ccd_ik_3d.h"
#include "scene/3d/fabr_ik_3d.h"
#include "scene/3d/jacobian_ik_3d.h"
#include "scene/3d/marker_3d.h"
#include "scene/3d/skeleton_3d.h"
#include "scene/3d/two_bone_ik_3d.h"
#include "scene/gui/box_container.h"
#include "scene/gui/check_box.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/label.h"
#include "scene/gui/option_button.h"
#include "scene/gui/spin_box.h"
#include "scene/gui/tree.h"

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static Vector3 _bone_global_origin(const Skeleton3D *p_skeleton, int p_bone) {
	return p_skeleton->get_global_transform().xform(p_skeleton->get_bone_global_pose(p_bone).origin);
}

// The bones of every setting that an IK modifier rotates.
static Vector<int> _get_chain_bones(const IKModifier3D *p_ik) {
	Vector<int> bones;
	if (const TwoBoneIK3D *tb = Object::cast_to<TwoBoneIK3D>(p_ik)) {
		for (int i = 0; i < tb->get_setting_count(); i++) {
			const int chain[3] = { tb->get_root_bone(i), tb->get_middle_bone(i), tb->is_using_virtual_end(i) ? -1 : tb->get_end_bone(i) };
			for (int b : chain) {
				if (b >= 0 && !bones.has(b)) {
					bones.push_back(b);
				}
			}
		}
	} else if (const ChainIK3D *chain_ik = Object::cast_to<ChainIK3D>(p_ik)) {
		for (int i = 0; i < chain_ik->get_setting_count(); i++) {
			for (int j = 0; j < chain_ik->get_joint_count(i); j++) {
				const int b = chain_ik->get_joint_bone(i, j);
				if (b >= 0 && !bones.has(b)) {
					bones.push_back(b);
				}
			}
		}
	}
	return bones;
}

static bool _positions_equal(const Vector<Vector3> &p_a, const Vector<Vector3> &p_b) {
	if (p_a.size() != p_b.size()) {
		return false;
	}
	for (int i = 0; i < p_a.size(); i++) {
		if (!p_a[i].is_equal_approx(p_b[i])) {
			return false;
		}
	}
	return true;
}

// ---------------------------------------------------------------------------
// Handles in the 3D view
// ---------------------------------------------------------------------------

int IKHandleGizmoPlugin::get_handle_count(const IKModifier3D *p_ik) {
	if (Object::cast_to<TwoBoneIK3D>(p_ik) || Object::cast_to<IterateIK3D>(p_ik)) {
		return p_ik->get_setting_count() * 2;
	}
	return 0;
}

Node3D *IKHandleGizmoPlugin::get_handle_node(const IKModifier3D *p_ik, int p_id) {
	const int setting = p_id >> 1;
	const bool pole = (p_id & 1) != 0;
	if (setting < 0 || setting >= p_ik->get_setting_count() || !p_ik->is_inside_tree()) {
		return nullptr;
	}
	NodePath path;
	if (const TwoBoneIK3D *tb = Object::cast_to<TwoBoneIK3D>(p_ik)) {
		path = pole ? tb->get_pole_node(setting) : tb->get_target_node(setting);
	} else if (const IterateIK3D *it = Object::cast_to<IterateIK3D>(p_ik)) {
		if (pole) {
			return nullptr;
		}
		path = it->get_target_node(setting);
	}
	if (path.is_empty()) {
		return nullptr;
	}
	Node3D *node = Object::cast_to<Node3D>(p_ik->get_node_or_null(path));
	return (node && node->is_inside_tree()) ? node : nullptr;
}

bool IKHandleGizmoPlugin::has_gizmo(Node3D *p_spatial) {
	return Object::cast_to<TwoBoneIK3D>(p_spatial) != nullptr || Object::cast_to<IterateIK3D>(p_spatial) != nullptr;
}

String IKHandleGizmoPlugin::get_gizmo_name() const {
	return "IKHandles";
}

int IKHandleGizmoPlugin::get_priority() const {
	return -1;
}

void IKHandleGizmoPlugin::redraw(EditorNode3DGizmo *p_gizmo) {
	IKModifier3D *ik = Object::cast_to<IKModifier3D>(p_gizmo->get_node_3d());
	p_gizmo->clear();
	if (!ik) {
		return;
	}

	Skeleton3D *skeleton = ik->get_skeleton();
	const Transform3D to_local = ik->get_global_transform().affine_inverse();

	Vector<Vector3> handles;
	Vector<int> ids;
	Vector<Vector3> lines;
	const int count = get_handle_count(ik);
	for (int id = 0; id < count; id++) {
		Node3D *node = get_handle_node(ik, id);
		if (!node) {
			continue;
		}
		const Vector3 global = node->get_global_position();
		handles.push_back(to_local.xform(global));
		ids.push_back(id);

		// A line from the bone the handle pulls on to the handle.
		if (!skeleton) {
			continue;
		}
		const int setting = id >> 1;
		int bone = -1;
		if (const TwoBoneIK3D *tb = Object::cast_to<TwoBoneIK3D>(ik)) {
			bone = (id & 1) ? tb->get_middle_bone(setting) : (tb->is_using_virtual_end(setting) ? tb->get_middle_bone(setting) : tb->get_end_bone(setting));
		} else if (const ChainIK3D *chain = Object::cast_to<ChainIK3D>(ik)) {
			bone = chain->get_end_bone(setting);
		}
		if (bone >= 0 && bone < skeleton->get_bone_count()) {
			lines.push_back(to_local.xform(_bone_global_origin(skeleton, bone)));
			lines.push_back(to_local.xform(global));
		}
	}

	if (!lines.is_empty()) {
		p_gizmo->add_lines(lines, get_material("ik_line", p_gizmo));
	}
	if (!handles.is_empty()) {
		p_gizmo->add_handles(handles, get_material("handles", p_gizmo), ids);
	}
}

String IKHandleGizmoPlugin::get_handle_name(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const {
	return (p_id & 1) ? TTR("IK Pole") : TTR("IK Target");
}

Variant IKHandleGizmoPlugin::get_handle_value(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const {
	const IKModifier3D *ik = Object::cast_to<IKModifier3D>(p_gizmo->get_node_3d());
	const Node3D *node = ik ? get_handle_node(ik, p_id) : nullptr;
	return node ? node->get_global_position() : Vector3();
}

void IKHandleGizmoPlugin::set_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, Camera3D *p_camera, const Point2 &p_point) {
	IKModifier3D *ik = Object::cast_to<IKModifier3D>(p_gizmo->get_node_3d());
	Node3D *node = ik ? get_handle_node(ik, p_id) : nullptr;
	if (!node) {
		return;
	}
	// Move the handle on the plane through it that faces the camera.
	const Vector3 origin = p_camera->project_ray_origin(p_point);
	const Vector3 direction = p_camera->project_ray_normal(p_point);
	const Vector3 forward = -p_camera->get_global_transform().basis.get_column(2);
	const Plane plane(forward, node->get_global_position());
	Vector3 hit;
	if (plane.intersects_ray(origin, direction, &hit)) {
		node->set_global_position(hit);
		ik->update_gizmos();
	}
}

void IKHandleGizmoPlugin::commit_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, const Variant &p_restore, bool p_cancel) {
	IKModifier3D *ik = Object::cast_to<IKModifier3D>(p_gizmo->get_node_3d());
	Node3D *node = ik ? get_handle_node(ik, p_id) : nullptr;
	if (!node) {
		return;
	}
	const Vector3 restore = p_restore;
	if (p_cancel) {
		node->set_global_position(restore);
		ik->update_gizmos();
		return;
	}
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Move IK Handle"), UndoRedo::MERGE_DISABLE, node);
	ur->add_do_property(node, "global_position", node->get_global_position());
	ur->add_undo_property(node, "global_position", restore);
	ur->commit_action();
}

IKHandleGizmoPlugin::IKHandleGizmoPlugin() {
	create_material("ik_line", Color(1.0, 0.8, 0.2, 0.8), false, true);
	create_handle_material("handles");
}

// ---------------------------------------------------------------------------
// Scene tree context menu
// ---------------------------------------------------------------------------

void IKPosingContextMenu::get_options(const OptionsData &p_data) {
	if (!p_data.has("selected_nodes")) {
		return;
	}
	const Array nodes = p_data["selected_nodes"];
	if (nodes.size() != 1) {
		return;
	}
	Object *object = nodes[0];
	if (Object::cast_to<Skeleton3D>(object)) {
		add_context_menu_item(TTR("Add IK Handle..."), callable_mp(this, &IKPosingContextMenu::_add_handle), Ref<Texture2D>());
	} else if (IKHandleGizmoPlugin::get_handle_count(Object::cast_to<IKModifier3D>(object)) > 0) {
		add_context_menu_item(TTR("Key IK Handles"), callable_mp(this, &IKPosingContextMenu::_key_handles), Ref<Texture2D>());
		add_context_menu_item(TTR("Bake IK Pose to Bone Keys"), callable_mp(this, &IKPosingContextMenu::_bake_pose), Ref<Texture2D>());
	}
}

static Node *_get_single_selected_node() {
	List<Node *> selection = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
	return selection.size() == 1 ? selection.front()->get() : nullptr;
}

void IKPosingContextMenu::_add_handle(const Variant &p_data) {
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(_get_single_selected_node());
	if (owner && skeleton) {
		owner->open_add_handle_dialog(skeleton);
	}
}

void IKPosingContextMenu::_key_handles(const Variant &p_data) {
	IKModifier3D *ik = Object::cast_to<IKModifier3D>(_get_single_selected_node());
	if (owner && ik) {
		owner->key_handles(ik);
	}
}

void IKPosingContextMenu::_bake_pose(const Variant &p_data) {
	IKModifier3D *ik = Object::cast_to<IKModifier3D>(_get_single_selected_node());
	if (owner && ik) {
		owner->bake_pose(ik);
	}
}

// ---------------------------------------------------------------------------
// Editor plugin
// ---------------------------------------------------------------------------

void IKPosingEditorPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(IKHandleGizmoPlugin);
	GDREGISTER_ABSTRACT_CLASS(IKPosingContextMenu);
	GDREGISTER_ABSTRACT_CLASS(IKPosingEditorPlugin);
}

Skeleton3D *IKPosingEditorPlugin::_get_dialog_skeleton() const {
	return Object::cast_to<Skeleton3D>(ObjectDB::get_instance(dialog_skeleton));
}

String IKPosingEditorPlugin::_unique_child_name(const Node *p_parent, const String &p_wanted) {
	const String base = p_wanted.validate_node_name();
	String name = base;
	int counter = 2;
	while (p_parent->has_node(NodePath(name))) {
		name = base + itos(counter++);
	}
	return name;
}

static void _add_bone_items(const Skeleton3D *p_skeleton, Tree *p_tree, TreeItem *p_parent, int p_parent_bone, const Ref<Texture2D> &p_icon) {
	for (int i = 0; i < p_skeleton->get_bone_count(); i++) {
		if (p_skeleton->get_bone_parent(i) != p_parent_bone) {
			continue;
		}
		TreeItem *item = p_tree->create_item(p_parent);
		item->set_text(0, p_skeleton->get_bone_name(i));
		item->set_icon(0, p_icon);
		item->set_metadata(0, i);
		_add_bone_items(p_skeleton, p_tree, item, i, p_icon);
	}
}

void IKPosingEditorPlugin::_fill_bone_tree(Skeleton3D *p_skeleton) {
	bone_tree->clear();
	TreeItem *root = bone_tree->create_item();
	_add_bone_items(p_skeleton, bone_tree, root, -1, bone_tree->get_editor_theme_icon(SNAME("BoneAttachment3D")));
}

void IKPosingEditorPlugin::open_add_handle_dialog(Skeleton3D *p_skeleton) {
	ERR_FAIL_NULL(p_skeleton);
	if (p_skeleton->get_bone_count() < 2) {
		EditorNode::get_singleton()->show_warning(TTR("This skeleton has too few bones for an IK handle."));
		return;
	}
	Node *scene_root = EditorNode::get_singleton()->get_edited_scene();
	if (!scene_root || !scene_root->is_ancestor_of(p_skeleton)) {
		return;
	}
	Node *owner = p_skeleton->get_owner();
	if (owner && owner != scene_root && !scene_root->is_editable_instance(owner)) {
		EditorNode::get_singleton()->show_warning(TTR("The skeleton belongs to an instanced scene. Turn on \"Editable Children\" for it (right-click the scene in the Hierarchy) so the IK nodes can be added and saved."));
		return;
	}

	dialog_skeleton = p_skeleton->get_instance_id();
	skeleton_label->set_text(vformat(TTR("Skeleton: %s"), p_skeleton->get_name()));
	_fill_bone_tree(p_skeleton);
	_update_dialog_state();
	dialog->popup_centered(Size2(420, 520) * EDSCALE);
}

void IKPosingEditorPlugin::_solver_changed(int p_index) {
	if (solver_option->get_selected_id() == SOLVER_TWO_BONE) {
		chain_length->set_value(3);
	}
	_update_dialog_state();
}

void IKPosingEditorPlugin::_length_changed(double p_value) {
	_update_dialog_state();
}

void IKPosingEditorPlugin::_bone_selected() {
	_update_dialog_state();
}

void IKPosingEditorPlugin::_update_dialog_state() {
	const bool two_bone = solver_option->get_selected_id() == SOLVER_TWO_BONE;
	chain_length->set_editable(!two_bone);
	pole_check->set_disabled(!two_bone);

	String message;
	bool ok = true;
	const Skeleton3D *skeleton = _get_dialog_skeleton();
	TreeItem *selected = bone_tree->get_selected();
	if (!skeleton || !selected) {
		ok = false;
		message = TTR("Pick the bone that should reach the target, for example a hand or a foot.");
	} else {
		int depth = 0;
		for (int b = selected->get_metadata(0); b >= 0; b = skeleton->get_bone_parent(b)) {
			depth++;
		}
		const int needed = two_bone ? 3 : (int)chain_length->get_value();
		if (depth < needed) {
			ok = false;
			message = vformat(TTR("This bone only has %d bone(s) above it, the chain needs %d."), depth, needed);
		} else {
			message = two_bone ? TTR("The chain is the picked bone, its parent and the parent's parent (hand, forearm, upper arm).") : TTR("The chain starts that many bones above the picked bone.");
		}
	}
	info_label->set_text(message);
	dialog->get_ok_button()->set_disabled(!ok);
}

void IKPosingEditorPlugin::_dialog_confirmed() {
	Skeleton3D *skeleton = _get_dialog_skeleton();
	TreeItem *selected = bone_tree->get_selected();
	Node *scene_root = EditorNode::get_singleton()->get_edited_scene();
	if (!skeleton || !selected || !scene_root) {
		return;
	}

	const Solver solver = (Solver)solver_option->get_selected_id();
	const bool two_bone = solver == SOLVER_TWO_BONE;
	const int length = two_bone ? 3 : (int)chain_length->get_value();

	// Bones from the picked end bone up to the chain root.
	Vector<int> chain;
	int bone = selected->get_metadata(0);
	for (int i = 0; i < length && bone >= 0; i++) {
		chain.push_back(bone);
		bone = skeleton->get_bone_parent(bone);
	}
	ERR_FAIL_COND(chain.size() != length);
	const int end_bone = chain[0];
	const int root_bone = chain[length - 1];
	const String bone_name = skeleton->get_bone_name(end_bone);

	// Where the handles go: the target sits on the end bone, the pole in front of the bend.
	const Transform3D skeleton_xform = skeleton->get_global_transform();
	const Transform3D end_xform = skeleton_xform * skeleton->get_bone_global_pose(end_bone);
	Transform3D target_xform(end_xform.basis.orthonormalized(), end_xform.origin);

	float chain_length_sum = 0.0;
	for (int i = 0; i + 1 < length; i++) {
		chain_length_sum += _bone_global_origin(skeleton, chain[i]).distance_to(_bone_global_origin(skeleton, chain[i + 1]));
	}
	const float extents = MAX(chain_length_sum / (float)(length - 1) * 0.25f, 0.02f);

	const String ik_name = _unique_child_name(skeleton, "IK_" + bone_name);
	const String target_name = _unique_child_name(scene_root, "IK_Target_" + bone_name);
	const String pole_name = _unique_child_name(scene_root, "IK_Pole_" + bone_name);
	const bool with_pole = two_bone && pole_check->is_pressed();

	const NodePath ik_path = NodePath(String(skeleton->get_path()) + "/" + ik_name);
	const NodePath target_path = ik_path.rel_path_to(NodePath(String(scene_root->get_path()) + "/" + target_name));
	const NodePath pole_path = ik_path.rel_path_to(NodePath(String(scene_root->get_path()) + "/" + pole_name));

	IKModifier3D *ik = nullptr;
	if (two_bone) {
		TwoBoneIK3D *tb = memnew(TwoBoneIK3D);
		tb->set_setting_count(1);
		tb->set_root_bone_name(0, skeleton->get_bone_name(root_bone));
		tb->set_middle_bone_name(0, skeleton->get_bone_name(chain[1]));
		tb->set_end_bone_name(0, bone_name);
		tb->set_target_node(0, target_path);
		if (with_pole) {
			tb->set_pole_node(0, pole_path);
		}
		ik = tb;
	} else {
		IterateIK3D *it = nullptr;
		switch (solver) {
			case SOLVER_CCD:
				it = memnew(CCDIK3D);
				break;
			case SOLVER_JACOBIAN:
				it = memnew(JacobianIK3D);
				break;
			default:
				it = memnew(FABRIK3D);
				break;
		}
		it->set_setting_count(1);
		it->set_root_bone_name(0, skeleton->get_bone_name(root_bone));
		it->set_end_bone_name(0, bone_name);
		it->set_target_node(0, target_path);
		ik = it;
	}
	ik->set_name(ik_name);

	Marker3D *target = memnew(Marker3D);
	target->set_name(target_name);
	target->set_gizmo_extents(extents);

	Marker3D *pole = nullptr;
	Transform3D pole_xform;
	if (with_pole) {
		const Vector3 root_pos = _bone_global_origin(skeleton, root_bone);
		const Vector3 mid_pos = _bone_global_origin(skeleton, chain[1]);
		const Vector3 end_pos = end_xform.origin;
		const Vector3 axis = end_pos - root_pos;
		const float axis_len = axis.length();
		Vector3 bend;
		if (axis_len > CMP_EPSILON) {
			const Vector3 axis_dir = axis / axis_len;
			bend = (mid_pos - root_pos) - axis_dir * (mid_pos - root_pos).dot(axis_dir);
		}
		if (bend.length() < axis_len * 0.05f) {
			// Straight limb: knees bend forward, elbows backward. Models face +Z.
			const Vector3 forward = skeleton_xform.basis.get_column(2).normalized();
			bend = (end_pos.y < root_pos.y) ? forward : -forward;
		}
		pole = memnew(Marker3D);
		pole->set_name(pole_name);
		pole->set_gizmo_extents(extents);
		pole_xform = Transform3D(Basis(), mid_pos + bend.normalized() * MAX(axis_len * 0.8f, 0.05f));
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Add IK Handle"), UndoRedo::MERGE_DISABLE, skeleton);
	ur->add_do_method(skeleton, "add_child", ik, true);
	ur->add_do_method(ik, "set_owner", scene_root);
	ur->add_do_method(scene_root, "add_child", target, true);
	ur->add_do_method(target, "set_owner", scene_root);
	ur->add_do_method(target, "set_global_transform", target_xform);
	ur->add_do_reference(ik);
	ur->add_do_reference(target);
	ur->add_undo_method(skeleton, "remove_child", ik);
	ur->add_undo_method(scene_root, "remove_child", target);
	if (pole) {
		ur->add_do_method(scene_root, "add_child", pole, true);
		ur->add_do_method(pole, "set_owner", scene_root);
		ur->add_do_method(pole, "set_global_transform", pole_xform);
		ur->add_do_reference(pole);
		ur->add_undo_method(scene_root, "remove_child", pole);
	}
	ur->commit_action();

	// Select the new modifier so its handles show up right away.
	EditorSelection *selection = EditorNode::get_singleton()->get_editor_selection();
	selection->clear();
	selection->add_node(ik);
}

static bool _check_keying(AnimationTrackEditor *p_track_editor) {
	if (!p_track_editor->has_keying()) {
		EditorNode::get_singleton()->show_warning(TTR("Open an animation first: select an AnimationPlayer, pick or create an animation and turn on keying."));
		return false;
	}
	if (p_track_editor->is_read_only()) {
		p_track_editor->popup_read_only_dialog();
		return false;
	}
	return true;
}

void IKPosingEditorPlugin::key_handles(IKModifier3D *p_ik) {
	ERR_FAIL_NULL(p_ik);
	AnimationTrackEditor *te = AnimationPlayerEditor::get_singleton()->get_track_editor();
	if (!_check_keying(te)) {
		return;
	}
	te->make_insert_queue();
	const int count = IKHandleGizmoPlugin::get_handle_count(p_ik);
	for (int id = 0; id < count; id++) {
		Node3D *node = IKHandleGizmoPlugin::get_handle_node(p_ik, id);
		if (node) {
			te->insert_node_value_key(node, "position");
		}
	}
	te->commit_insert_queue();
}

void IKPosingEditorPlugin::bake_pose(IKModifier3D *p_ik) {
	ERR_FAIL_NULL(p_ik);
	Skeleton3D *skeleton = p_ik->get_skeleton();
	if (!skeleton) {
		return;
	}
	AnimationTrackEditor *te = AnimationPlayerEditor::get_singleton()->get_track_editor();
	if (!_check_keying(te)) {
		return;
	}

	// Let the modifiers run once so the bones hold the IK result, then key them.
	const Vector<int> bones = _get_chain_bones(p_ik);
	te->make_insert_queue();
	skeleton->force_update_deferred();
	skeleton->notification(Skeleton3D::NOTIFICATION_UPDATE_SKELETON);
	for (int bone : bones) {
		const String name = skeleton->get_bone_name(bone);
		if (!name.is_empty()) {
			te->insert_transform_3d_key(skeleton, name, Animation::TYPE_ROTATION_3D, skeleton->get_bone_pose_rotation(bone));
		}
	}
	te->commit_insert_queue();
	EditorToaster::get_singleton()->popup_str(TTR("IK pose written as bone rotation keys. Turn off the IK modifier (Active) so the baked keys play back unchanged."), EditorToaster::SEVERITY_INFO);
}

void IKPosingEditorPlugin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (Node3DEditor::get_singleton() && gizmo_plugin.is_null()) {
				gizmo_plugin.instantiate();
				Node3DEditor::get_singleton()->add_gizmo_plugin(gizmo_plugin);
			}
			context_menu.instantiate();
			context_menu->set_owner_plugin(this);
			add_context_menu_plugin(EditorContextMenuPlugin::CONTEXT_SLOT_SCENE_TREE, context_menu);
			set_process(true);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			set_process(false);
			if (context_menu.is_valid()) {
				remove_context_menu_plugin(context_menu);
				context_menu->set_owner_plugin(nullptr);
				context_menu.unref();
			}
			if (gizmo_plugin.is_valid() && Node3DEditor::get_singleton()) {
				Node3DEditor::get_singleton()->remove_gizmo_plugin(gizmo_plugin);
			}
			gizmo_plugin.unref();
		} break;
		case NOTIFICATION_PROCESS: {
			// Handles follow their nodes when those are moved with other tools or by an animation.
			HashMap<ObjectID, Vector<Vector3>> next;
			List<Node *> selection = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
			for (Node *node : selection) {
				IKModifier3D *ik = Object::cast_to<IKModifier3D>(node);
				const int count = ik ? IKHandleGizmoPlugin::get_handle_count(ik) : 0;
				if (count == 0) {
					continue;
				}
				Vector<Vector3> positions;
				for (int id = 0; id < count; id++) {
					const Node3D *handle_node = IKHandleGizmoPlugin::get_handle_node(ik, id);
					positions.push_back(handle_node ? handle_node->get_global_position() : Vector3());
				}
				const HashMap<ObjectID, Vector<Vector3>>::Iterator previous = drawn_positions.find(ik->get_instance_id());
				if (previous == drawn_positions.end() || !_positions_equal(previous->value, positions)) {
					ik->update_gizmos();
				}
				next[ik->get_instance_id()] = positions;
			}
			drawn_positions = next;
		} break;
	}
}

IKPosingEditorPlugin::IKPosingEditorPlugin() {
	dialog = memnew(ConfirmationDialog);
	dialog->set_title(TTR("Add IK Handle"));
	dialog->set_ok_button_text(TTR("Create"));
	dialog->connect(SceneStringName(confirmed), callable_mp(this, &IKPosingEditorPlugin::_dialog_confirmed));
	add_child(dialog);

	VBoxContainer *vbox = memnew(VBoxContainer);
	dialog->add_child(vbox);

	skeleton_label = memnew(Label);
	vbox->add_child(skeleton_label);

	bone_tree = memnew(Tree);
	bone_tree->set_hide_root(true);
	bone_tree->set_auto_translate_mode(Node::AUTO_TRANSLATE_MODE_DISABLED);
	bone_tree->set_custom_minimum_size(Size2(0, 260) * EDSCALE);
	bone_tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	bone_tree->connect(SceneStringName(item_selected), callable_mp(this, &IKPosingEditorPlugin::_bone_selected));
	vbox->add_child(bone_tree);

	HBoxContainer *solver_row = memnew(HBoxContainer);
	vbox->add_child(solver_row);
	Label *solver_label = memnew(Label);
	solver_label->set_text(TTR("Solver"));
	solver_row->add_child(solver_label);
	solver_option = memnew(OptionButton);
	solver_option->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	solver_option->add_item(TTR("Two Bone (arm or leg)"), SOLVER_TWO_BONE);
	solver_option->add_item(TTR("FABRIK (long chain, tail, tentacle)"), SOLVER_FABRIK);
	solver_option->add_item(TTR("CCD (long chain)"), SOLVER_CCD);
	solver_option->add_item(TTR("Jacobian (long chain)"), SOLVER_JACOBIAN);
	solver_option->connect(SceneStringName(item_selected), callable_mp(this, &IKPosingEditorPlugin::_solver_changed));
	solver_row->add_child(solver_option);

	HBoxContainer *length_row = memnew(HBoxContainer);
	vbox->add_child(length_row);
	Label *length_label = memnew(Label);
	length_label->set_text(TTR("Bones in chain"));
	length_row->add_child(length_label);
	chain_length = memnew(SpinBox);
	chain_length->set_min(2);
	chain_length->set_max(32);
	chain_length->set_step(1);
	chain_length->set_value(3);
	chain_length->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	chain_length->connect(SceneStringName(value_changed), callable_mp(this, &IKPosingEditorPlugin::_length_changed));
	length_row->add_child(chain_length);

	pole_check = memnew(CheckBox);
	pole_check->set_text(TTR("Create pole target (where the elbow or knee points)"));
	pole_check->set_pressed(true);
	vbox->add_child(pole_check);

	info_label = memnew(Label);
	info_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	info_label->set_custom_minimum_size(Size2(380, 0) * EDSCALE);
	vbox->add_child(info_label);
}

IKPosingEditorPlugin::~IKPosingEditorPlugin() {
}

#endif // TOOLS_ENABLED
