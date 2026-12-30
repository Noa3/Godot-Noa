/**************************************************************************/
/*  ik_posing_2d_editor.h                                                 */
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

class Bone2D;
class CheckBox;
class ConfirmationDialog;
class IKPosing2DEditorPlugin;
class Label;
class Node2D;
class OptionButton;
class Skeleton2D;
class SpinBox;

// Scene tree entries: "Add IK Handle..." on a Bone2D, key and bake entries on a Skeleton2D.
class IKPosing2DContextMenu : public EditorContextMenuPlugin {
	GDCLASS(IKPosing2DContextMenu, EditorContextMenuPlugin);

	IKPosing2DEditorPlugin *owner = nullptr;

	void _add_handle(const Variant &p_data);
	void _key_targets(const Variant &p_data);
	void _bake_pose(const Variant &p_data);

public:
	virtual void get_options(const OptionsData &p_data) override;
	void set_owner_plugin(IKPosing2DEditorPlugin *p_owner) { owner = p_owner; }
};

class IKPosing2DEditorPlugin : public EditorPlugin {
	GDCLASS(IKPosing2DEditorPlugin, EditorPlugin);

	enum Solver {
		SOLVER_TWO_BONE,
		SOLVER_FABRIK,
	};

	Ref<IKPosing2DContextMenu> context_menu;

	ConfirmationDialog *dialog = nullptr;
	Label *bone_label = nullptr;
	OptionButton *solver_option = nullptr;
	SpinBox *chain_length = nullptr;
	CheckBox *flip_check = nullptr;
	Label *info_label = nullptr;
	ObjectID dialog_bone;

	void _solver_changed(int p_index);
	void _length_changed(double p_value);
	void _update_dialog_state();
	void _dialog_confirmed();
	static String _unique_child_name(const Node *p_parent, const String &p_wanted);

protected:
	void _notification(int p_what);

public:
	static void register_classes();
	static Skeleton2D *find_skeleton(const Node *p_node);
	static bool has_modifications(const Skeleton2D *p_skeleton);

	void open_add_handle_dialog(Bone2D *p_bone);
	// Keys the position of every IK target of the skeleton into the open animation.
	void key_targets(Skeleton2D *p_skeleton);
	// Writes the rotation of the bones that the IK moves into the open animation.
	void bake_pose(Skeleton2D *p_skeleton);

	virtual String get_plugin_name() const override { return "IKPosing2D"; }
	IKPosing2DEditorPlugin();
};

#endif // TOOLS_ENABLED
