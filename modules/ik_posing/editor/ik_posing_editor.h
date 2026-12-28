/**************************************************************************/
/*  ik_posing_editor.h                                                    */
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

#ifdef TOOLS_ENABLED

#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/scene/3d/node_3d_editor_gizmos.h"

class ConfirmationDialog;
class CheckBox;
class IKModifier3D;
class Label;
class OptionButton;
class SpinBox;
class Skeleton3D;
class Tree;

// Draggable handles for the targets (and poles) of IK modifiers. Select an IK modifier node
// and pull the handle in the 3D view: the node it points to moves, the bones follow.
class IKHandleGizmoPlugin : public EditorNode3DGizmoPlugin {
	GDCLASS(IKHandleGizmoPlugin, EditorNode3DGizmoPlugin);

public:
	// Handle ids: setting index * 2, plus 1 for the pole.
	static Node3D *get_handle_node(const IKModifier3D *p_ik, int p_id);
	static int get_handle_count(const IKModifier3D *p_ik);

	virtual bool has_gizmo(Node3D *p_spatial) override;
	virtual String get_gizmo_name() const override;
	virtual int get_priority() const override;
	virtual void redraw(EditorNode3DGizmo *p_gizmo) override;
	virtual String get_handle_name(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const override;
	virtual Variant get_handle_value(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const override;
	virtual void set_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, Camera3D *p_camera, const Point2 &p_point) override;
	virtual void commit_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, const Variant &p_restore, bool p_cancel = false) override;

	IKHandleGizmoPlugin();
};

class IKPosingEditorPlugin;

// Scene tree entries: "Add IK Handle..." on a Skeleton3D, key and bake entries on IK modifiers.
class IKPosingContextMenu : public EditorContextMenuPlugin {
	GDCLASS(IKPosingContextMenu, EditorContextMenuPlugin);

	IKPosingEditorPlugin *owner = nullptr;

	void _add_handle(const Variant &p_data);
	void _key_handles(const Variant &p_data);
	void _bake_pose(const Variant &p_data);

public:
	virtual void get_options(const OptionsData &p_data) override;
	void set_owner_plugin(IKPosingEditorPlugin *p_owner) { owner = p_owner; }
};

class IKPosingEditorPlugin : public EditorPlugin {
	GDCLASS(IKPosingEditorPlugin, EditorPlugin);

	enum Solver {
		SOLVER_TWO_BONE,
		SOLVER_FABRIK,
		SOLVER_CCD,
		SOLVER_JACOBIAN,
	};

	Ref<IKHandleGizmoPlugin> gizmo_plugin;
	Ref<IKPosingContextMenu> context_menu;

	ConfirmationDialog *dialog = nullptr;
	Label *skeleton_label = nullptr;
	Tree *bone_tree = nullptr;
	OptionButton *solver_option = nullptr;
	SpinBox *chain_length = nullptr;
	CheckBox *pole_check = nullptr;
	Label *info_label = nullptr;
	ObjectID dialog_skeleton;

	// Positions of the handle nodes as last drawn, to redraw while they are moved by other tools.
	HashMap<ObjectID, Vector<Vector3>> drawn_positions;

	void _fill_bone_tree(Skeleton3D *p_skeleton);
	void _solver_changed(int p_index);
	void _length_changed(double p_value);
	void _bone_selected();
	void _dialog_confirmed();
	void _update_dialog_state();
	Skeleton3D *_get_dialog_skeleton() const;
	static String _unique_child_name(const Node *p_parent, const String &p_wanted);

protected:
	void _notification(int p_what);

public:
	static void register_classes();

	void open_add_handle_dialog(Skeleton3D *p_skeleton);
	// Keys the position of every target and pole of the modifier into the open animation.
	void key_handles(IKModifier3D *p_ik);
	// Writes the bones that the modifier moves into the open animation as rotation keys.
	void bake_pose(IKModifier3D *p_ik);

	virtual String get_plugin_name() const override { return "IKPosing"; }
	IKPosingEditorPlugin();
	~IKPosingEditorPlugin();
};

#endif // TOOLS_ENABLED
