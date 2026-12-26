/**************************************************************************/
/*  ik_posing_2d_editor.cpp                                               */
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

#include "ik_posing_2d_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/gui/editor_toaster.h"
#include "editor/themes/editor_scale.h"
#include "scene/2d/marker_2d.h"
#include "scene/2d/skeleton_2d.h"
#include "scene/gui/box_container.h"
#include "scene/gui/check_box.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/label.h"
#include "scene/gui/option_button.h"
#include "scene/gui/spin_box.h"
#include "scene/resources/2d/skeleton/skeleton_modification_2d_fabrik.h"
#include "scene/resources/2d/skeleton/skeleton_modification_2d_twoboneik.h"
#include "scene/resources/2d/skeleton/skeleton_modification_stack_2d.h"

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// The IK targets and the bones of all supported modifications of a skeleton.
static void _collect_ik_nodes(Skeleton2D *p_skeleton, Vector<Node2D *> &r_targets, Vector<Bone2D *> &r_bones) {
	Ref<SkeletonModificationStack2D> stack = p_skeleton->get_modification_stack();
	if (stack.is_null()) {
		return;
	}
	const auto add_target = [&](const NodePath &p_path) {
		Node2D *target = p_path.is_empty() ? nullptr : Object::cast_to<Node2D>(p_skeleton->get_node_or_null(p_path));
		if (target && !r_targets.has(target)) {
			r_targets.push_back(target);
		}
	};
	const auto add_bone = [&](const NodePath &p_path) {
		Bone2D *bone = p_path.is_empty() ? nullptr : Object::cast_to<Bone2D>(p_skeleton->get_node_or_null(p_path));
		if (bone && !r_bones.has(bone)) {
			r_bones.push_back(bone);
		}
	};
	for (int i = 0; i < stack->get_modification_count(); i++) {
		Ref<SkeletonModification2D> modification = stack->get_modification(i);
		if (const SkeletonModification2DTwoBoneIK *two_bone = Object::cast_to<SkeletonModification2DTwoBoneIK>(modification.ptr())) {
			add_target(two_bone->get_target_node());
			add_bone(two_bone->get_joint_one_bone2d_node());
			add_bone(two_bone->get_joint_two_bone2d_node());
		} else if (SkeletonModification2DFABRIK *fabrik = Object::cast_to<SkeletonModification2DFABRIK>(modification.ptr())) {
			add_target(fabrik->get_target_node());
			for (int j = 0; j < fabrik->get_fabrik_data_chain_length(); j++) {
				add_bone(fabrik->get_fabrik_joint_bone2d_node(j));
			}
		}
	}
}

static Node *_get_single_selected_node() {
	List<Node *> selection = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
	return selection.size() == 1 ? selection.front()->get() : nullptr;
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

// ---------------------------------------------------------------------------
// Scene tree context menu
// ---------------------------------------------------------------------------

void IKPosing2DContextMenu::get_options(const OptionsData &p_data) {
	if (!p_data.has("selected_nodes")) {
		return;
	}
	const Array nodes = p_data["selected_nodes"];
	if (nodes.size() != 1) {
		return;
	}
	Object *object = nodes[0];
	if (Bone2D *bone = Object::cast_to<Bone2D>(object)) {
		if (IKPosing2DEditorPlugin::find_skeleton(bone)) {
			add_context_menu_item(TTR("Add IK Handle..."), callable_mp(this, &IKPosing2DContextMenu::_add_handle), Ref<Texture2D>());
		}
	} else if (Skeleton2D *skeleton = Object::cast_to<Skeleton2D>(object)) {
		if (IKPosing2DEditorPlugin::has_modifications(skeleton)) {
			add_context_menu_item(TTR("Key IK Targets"), callable_mp(this, &IKPosing2DContextMenu::_key_targets), Ref<Texture2D>());
			add_context_menu_item(TTR("Bake IK Pose to Bone Keys"), callable_mp(this, &IKPosing2DContextMenu::_bake_pose), Ref<Texture2D>());
		}
	}
}

void IKPosing2DContextMenu::_add_handle(const Variant &p_data) {
	Bone2D *bone = Object::cast_to<Bone2D>(_get_single_selected_node());
	if (owner && bone) {
		owner->open_add_handle_dialog(bone);
	}
}

void IKPosing2DContextMenu::_key_targets(const Variant &p_data) {
	Skeleton2D *skeleton = Object::cast_to<Skeleton2D>(_get_single_selected_node());
	if (owner && skeleton) {
		owner->key_targets(skeleton);
	}
}

void IKPosing2DContextMenu::_bake_pose(const Variant &p_data) {
	Skeleton2D *skeleton = Object::cast_to<Skeleton2D>(_get_single_selected_node());
	if (owner && skeleton) {
		owner->bake_pose(skeleton);
	}
}

// ---------------------------------------------------------------------------
// Editor plugin
// ---------------------------------------------------------------------------

void IKPosing2DEditorPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(IKPosing2DContextMenu);
	GDREGISTER_ABSTRACT_CLASS(IKPosing2DEditorPlugin);
}

Skeleton2D *IKPosing2DEditorPlugin::find_skeleton(const Node *p_node) {
	for (Node *parent = p_node->get_parent(); parent; parent = parent->get_parent()) {
		if (Skeleton2D *skeleton = Object::cast_to<Skeleton2D>(parent)) {
			return skeleton;
		}
	}
	return nullptr;
}

bool IKPosing2DEditorPlugin::has_modifications(const Skeleton2D *p_skeleton) {
	Ref<SkeletonModificationStack2D> stack = p_skeleton->get_modification_stack();
	return stack.is_valid() && stack->get_modification_count() > 0;
}

String IKPosing2DEditorPlugin::_unique_child_name(const Node *p_parent, const String &p_wanted) {
	const String base = p_wanted.validate_node_name();
	String name = base;
	int counter = 2;
	while (p_parent->has_node(NodePath(name))) {
		name = base + itos(counter++);
	}
	return name;
}

void IKPosing2DEditorPlugin::open_add_handle_dialog(Bone2D *p_bone) {
	ERR_FAIL_NULL(p_bone);
	Node *scene_root = EditorNode::get_singleton()->get_edited_scene();
	Skeleton2D *skeleton = find_skeleton(p_bone);
	if (!scene_root || !skeleton || !scene_root->is_ancestor_of(p_bone)) {
		return;
	}
	Node *owner = skeleton->get_owner();
	if (owner && owner != scene_root && !scene_root->is_editable_instance(owner)) {
		EditorNode::get_singleton()->show_warning(TTR("The skeleton belongs to an instanced scene. Turn on \"Editable Children\" for it (right-click the scene in the Hierarchy) so the IK target can be added and saved."));
		return;
	}
	dialog_bone = p_bone->get_instance_id();
	bone_label->set_text(vformat(TTR("Bone: %s"), p_bone->get_name()));
	_update_dialog_state();
	dialog->popup_centered(Size2(420, 0) * EDSCALE);
}

void IKPosing2DEditorPlugin::_solver_changed(int p_index) {
	if (solver_option->get_selected_id() == SOLVER_TWO_BONE) {
		chain_length->set_value(2);
	}
	_update_dialog_state();
}

void IKPosing2DEditorPlugin::_length_changed(double p_value) {
	_update_dialog_state();
}

void IKPosing2DEditorPlugin::_update_dialog_state() {
	const bool two_bone = solver_option->get_selected_id() == SOLVER_TWO_BONE;
	chain_length->set_editable(!two_bone);
	flip_check->set_disabled(!two_bone);

	const Bone2D *bone = Object::cast_to<Bone2D>(ObjectDB::get_instance(dialog_bone));
	int available = 0;
	for (const Node *n = bone; n && Object::cast_to<Bone2D>(n); n = n->get_parent()) {
		available++;
	}
	const int needed = two_bone ? 2 : (int)chain_length->get_value();
	const bool ok = bone && available >= needed;
	if (ok) {
		info_label->set_text(TTR("The chain is the selected bone and the bones above it. The target is created at the tip of the selected bone."));
	} else {
		info_label->set_text(vformat(TTR("There are only %d bone(s) in this chain, %d are needed."), available, needed));
	}
	dialog->get_ok_button()->set_disabled(!ok);
}

void IKPosing2DEditorPlugin::_dialog_confirmed() {
	Bone2D *tip = Object::cast_to<Bone2D>(ObjectDB::get_instance(dialog_bone));
	Node *scene_root = EditorNode::get_singleton()->get_edited_scene();
	Skeleton2D *skeleton = tip ? find_skeleton(tip) : nullptr;
	if (!tip || !skeleton || !scene_root) {
		return;
	}

	const Solver solver = (Solver)solver_option->get_selected_id();
	const int length = solver == SOLVER_TWO_BONE ? 2 : (int)chain_length->get_value();

	// Bones from the root of the chain down to the selected tip bone.
	Vector<Bone2D *> chain;
	for (Bone2D *bone = tip; bone && (int)chain.size() < length; bone = Object::cast_to<Bone2D>(bone->get_parent())) {
		chain.insert(0, bone);
	}
	ERR_FAIL_COND((int)chain.size() != length);

	const String target_name = _unique_child_name(scene_root, "IK_Target_" + String(tip->get_name()));
	const NodePath target_path = skeleton->get_path().rel_path_to(NodePath(String(scene_root->get_path()) + "/" + target_name));

	Ref<SkeletonModification2D> modification;
	if (solver == SOLVER_TWO_BONE) {
		Ref<SkeletonModification2DTwoBoneIK> two_bone;
		two_bone.instantiate();
		two_bone->set_target_node(target_path);
		two_bone->set_joint_one_bone2d_node(skeleton->get_path_to(chain[0]));
		two_bone->set_joint_two_bone2d_node(skeleton->get_path_to(chain[1]));
		two_bone->set_flip_bend_direction(flip_check->is_pressed());
		modification = two_bone;
	} else {
		Ref<SkeletonModification2DFABRIK> fabrik;
		fabrik.instantiate();
		fabrik->set_target_node(target_path);
		fabrik->set_fabrik_data_chain_length(length);
		for (int i = 0; i < length; i++) {
			fabrik->set_fabrik_joint_bone2d_node(i, skeleton->get_path_to(chain[i]));
		}
		modification = fabrik;
	}

	// The target sits at the tip of the selected bone.
	const Vector2 tip_position = tip->get_global_transform().xform(Vector2(tip->get_length(), 0).rotated(tip->get_bone_angle()));
	Marker2D *target = memnew(Marker2D);
	target->set_name(target_name);
	target->set_gizmo_extents(MAX(tip->get_length() * 0.3f, 6.0f));

	Ref<SkeletonModificationStack2D> stack = skeleton->get_modification_stack();
	const bool new_stack = stack.is_null();
	const bool was_enabled = stack.is_valid() && stack->get_enabled();
	if (new_stack) {
		stack.instantiate();
		stack->set_enabled(true);
		stack->add_modification(modification);
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Add IK Handle"), UndoRedo::MERGE_DISABLE, skeleton);
	ur->add_do_method(scene_root, "add_child", target, true);
	ur->add_do_method(target, "set_owner", scene_root);
	ur->add_do_method(target, "set_global_position", tip_position);
	ur->add_do_reference(target);
	ur->add_undo_method(scene_root, "remove_child", target);
	if (new_stack) {
		ur->add_do_property(skeleton, "modification_stack", stack);
		ur->add_undo_property(skeleton, "modification_stack", Variant());
	} else {
		const int index = stack->get_modification_count();
		ur->add_do_method(stack.ptr(), "add_modification", modification);
		ur->add_undo_method(stack.ptr(), "delete_modification", index);
		if (!was_enabled) {
			ur->add_do_method(stack.ptr(), "set_enabled", true);
			ur->add_undo_method(stack.ptr(), "set_enabled", false);
		}
	}
	ur->commit_action();

	// Select the target so it can be moved right away.
	EditorSelection *selection = EditorNode::get_singleton()->get_editor_selection();
	selection->clear();
	selection->add_node(target);
}

void IKPosing2DEditorPlugin::key_targets(Skeleton2D *p_skeleton) {
	ERR_FAIL_NULL(p_skeleton);
	AnimationTrackEditor *te = AnimationPlayerEditor::get_singleton()->get_track_editor();
	if (!_check_keying(te)) {
		return;
	}
	Vector<Node2D *> targets;
	Vector<Bone2D *> bones;
	_collect_ik_nodes(p_skeleton, targets, bones);
	te->make_insert_queue();
	for (Node2D *target : targets) {
		te->insert_node_value_key(target, "position");
	}
	te->commit_insert_queue();
}

void IKPosing2DEditorPlugin::bake_pose(Skeleton2D *p_skeleton) {
	ERR_FAIL_NULL(p_skeleton);
	AnimationTrackEditor *te = AnimationPlayerEditor::get_singleton()->get_track_editor();
	if (!_check_keying(te)) {
		return;
	}
	Vector<Node2D *> targets;
	Vector<Bone2D *> bones;
	_collect_ik_nodes(p_skeleton, targets, bones);
	te->make_insert_queue();
	for (Bone2D *bone : bones) {
		te->insert_node_value_key(bone, "rotation");
	}
	te->commit_insert_queue();
	EditorToaster::get_singleton()->popup_str(TTR("IK pose written as bone rotation keys. Turn off the modification stack (Enabled) so the baked keys play back unchanged."), EditorToaster::SEVERITY_INFO);
}

void IKPosing2DEditorPlugin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			context_menu.instantiate();
			context_menu->set_owner_plugin(this);
			add_context_menu_plugin(EditorContextMenuPlugin::CONTEXT_SLOT_SCENE_TREE, context_menu);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (context_menu.is_valid()) {
				remove_context_menu_plugin(context_menu);
				context_menu->set_owner_plugin(nullptr);
				context_menu.unref();
			}
		} break;
	}
}

IKPosing2DEditorPlugin::IKPosing2DEditorPlugin() {
	dialog = memnew(ConfirmationDialog);
	dialog->set_title(TTR("Add IK Handle"));
	dialog->set_ok_button_text(TTR("Create"));
	dialog->connect(SceneStringName(confirmed), callable_mp(this, &IKPosing2DEditorPlugin::_dialog_confirmed));
	add_child(dialog);

	VBoxContainer *vbox = memnew(VBoxContainer);
	dialog->add_child(vbox);

	bone_label = memnew(Label);
	vbox->add_child(bone_label);

	HBoxContainer *solver_row = memnew(HBoxContainer);
	vbox->add_child(solver_row);
	Label *solver_label = memnew(Label);
	solver_label->set_text(TTR("Solver"));
	solver_row->add_child(solver_label);
	solver_option = memnew(OptionButton);
	solver_option->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	solver_option->add_item(TTR("Two Bone (arm or leg)"), SOLVER_TWO_BONE);
	solver_option->add_item(TTR("FABRIK (long chain, tail, tentacle)"), SOLVER_FABRIK);
	solver_option->connect(SceneStringName(item_selected), callable_mp(this, &IKPosing2DEditorPlugin::_solver_changed));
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
	chain_length->set_value(2);
	chain_length->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	chain_length->connect(SceneStringName(value_changed), callable_mp(this, &IKPosing2DEditorPlugin::_length_changed));
	length_row->add_child(chain_length);

	flip_check = memnew(CheckBox);
	flip_check->set_text(TTR("Flip bend direction (elbow or knee the other way)"));
	vbox->add_child(flip_check);

	info_label = memnew(Label);
	info_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	info_label->set_custom_minimum_size(Size2(380, 0) * EDSCALE);
	vbox->add_child(info_label);
}

#endif // TOOLS_ENABLED
