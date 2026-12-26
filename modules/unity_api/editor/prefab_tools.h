/**************************************************************************/
/*  prefab_tools.h                                                        */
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

#include "editor/plugins/editor_plugin.h"

class AcceptDialog;
class ConfirmationDialog;
class EditorFileDialog;
class Tree;
class TreeItem;

// One difference between a prefab instance and its source scene.
struct PrefabOverride {
	enum Kind {
		PROPERTY, // A property value differs.
		ADDED, // A node exists in the scene but not in the prefab.
		REMOVED, // A node exists in the prefab but not in the scene.
	};
	Kind kind = PROPERTY;
	NodePath path; // Relative to the instance root, "." for the root itself.
	StringName property;
	Variant value;
};

// Prefab-style helpers on top of Godot's scene instancing and scene inheritance:
// create a variant (inherited scene) of a prefab, and revert or apply the property
// overrides of an instanced scene's root node.
class PrefabToolsPlugin : public EditorPlugin {
	GDCLASS(PrefabToolsPlugin, EditorPlugin);

	EditorFileDialog *variant_dialog = nullptr;
	ConfirmationDialog *apply_dialog = nullptr;
	String variant_source;
	Node *apply_target = nullptr;

	AcceptDialog *overrides_dialog = nullptr;
	Tree *overrides_tree = nullptr;
	Node *overrides_instance = nullptr;
	Vector<PrefabOverride> overrides_entries;

	static PrefabToolsPlugin *singleton;

	void _fill_overrides_dialog();
	void _overrides_button_pressed(Object *p_item, int p_column, int p_id, int p_mouse_button);
	void _overrides_custom_action(const String &p_action);
	void _run_entries(const Vector<PrefabOverride> &p_entries, bool p_apply);
	void _open_overrides_dialog();

	static Node *_get_selected_instance();
	void _create_variant();
	void _variant_path_selected(const String &p_path);
	void _revert_overrides();
	void _apply_overrides();
	void _apply_confirmed();

public:
	// Opens the list of all overrides of the selected prefab instance, with Apply and Revert per entry.
	static void show_overrides_dialog();

	virtual String get_plugin_name() const override { return "GodotNoaPrefabTools"; }
	PrefabToolsPlugin();
	~PrefabToolsPlugin();
};

#endif // TOOLS_ENABLED
