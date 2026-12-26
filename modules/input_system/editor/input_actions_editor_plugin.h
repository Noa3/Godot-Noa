/**************************************************************************/
/*  input_actions_editor_plugin.h                                         */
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

#include "../input_actions.h"
#include "../input_rebinding.h"

#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"

class Button;
class CheckBox;
class EditorInspector;
class Label;
class MenuButton;
class OptionButton;
class Tree;
class TreeItem;

// Editor for ".inputactions" assets, laid out like the Input Actions editor of Unity: action maps on the left,
// actions with their bindings in the middle, the properties of the selection on the right.
class InputActionsEditor : public EditorDock {
	GDCLASS(InputActionsEditor, EditorDock);

	enum CompositeKind {
		COMPOSITE_1D_AXIS,
		COMPOSITE_2D_VECTOR,
		COMPOSITE_ONE_MODIFIER,
		COMPOSITE_TWO_MODIFIERS,
	};

	Ref<InputActionSet> set;

	Label *asset_label = nullptr;
	Button *save_button = nullptr;
	CheckBox *auto_save = nullptr;
	Tree *maps_tree = nullptr;
	Tree *actions_tree = nullptr;
	EditorInspector *inspector = nullptr;
	OptionButton *scheme_picker = nullptr;
	Button *add_map_button = nullptr;
	Button *remove_map_button = nullptr;
	Button *add_action_button = nullptr;
	Button *add_binding_button = nullptr;
	MenuButton *add_composite_button = nullptr;
	Button *listen_button = nullptr;
	Button *remove_button = nullptr;
	Button *add_scheme_button = nullptr;
	Button *remove_scheme_button = nullptr;
	Button *edit_scheme_button = nullptr;

	Ref<InputRebindOperation> listening;
	bool dirty = false;
	bool rebuilding = false;
	String selected_map_id;
	String selected_item_id;
	String scheme_filter;

	Ref<InputActionMap> _get_current_map() const;
	Ref<InputAction> _get_selected_action() const;
	Ref<InputBinding> _get_selected_binding() const;
	String _unique_name(const Vector<String> &p_taken, const String &p_base) const;
	String _binding_text(const Ref<InputBinding> &p_binding) const;
	static String _composite_title(const String &p_path);

	template <typename F>
	void _change(const String &p_name, F p_change);
	void _apply_snapshot(const String &p_json);
	void _after_change();
	void _set_dirty(bool p_dirty);
	void _save();

	void _rebuild();
	void _rebuild_maps();
	void _rebuild_actions();
	void _rebuild_schemes();
	void _update_buttons();
	void _inspect(Object *p_object);

	void _maps_selected();
	void _actions_selected();
	void _item_edited_maps();
	void _item_edited_actions();
	void _scheme_picked(int p_index);
	void _property_edited(const String &p_property);

	void _add_map();
	void _remove_map();
	void _add_action();
	void _add_binding();
	void _add_composite(int p_kind);
	void _remove_selected();
	void _add_scheme();
	void _remove_scheme();
	void _edit_scheme();

	void _listen();
	void _listen_completed(const String &p_path);
	void _listen_stopped();

protected:
	void _notification(int p_what);
	void input(const Ref<InputEvent> &p_event) override;
	static void _bind_methods();

public:
	void edit(const Ref<InputActionSet> &p_set);
	Ref<InputActionSet> get_edited_set() const { return set; }

	InputActionsEditor();
};

class InputActionsEditorPlugin : public EditorPlugin {
	GDCLASS(InputActionsEditorPlugin, EditorPlugin);

	InputActionsEditor *editor = nullptr;

protected:
	void _notification(int p_what);

public:
	virtual String get_plugin_name() const override { return "InputActions"; }
	virtual void edit(Object *p_object) override;
	virtual bool handles(Object *p_object) const override;
	virtual void make_visible(bool p_visible) override;
};
