/**************************************************************************/
/*  input_actions_editor_plugin.cpp                                       */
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

#include "input_actions_editor_plugin.h"

#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/label.h"
#include "scene/gui/menu_button.h"
#include "scene/gui/option_button.h"
#include "scene/gui/popup_menu.h"
#include "scene/gui/separator.h"
#include "scene/gui/split_container.h"
#include "scene/gui/tree.h"
#include "scene/main/viewport.h"

// Bindings of one action in file order: a plain binding, or a composite followed by its parts.
static bool _is_part(const Ref<InputBinding> &p_binding) {
	return p_binding->is_part_of_composite();
}

String InputActionsEditor::_composite_title(const String &p_path) {
	const String lower = p_path.to_lower();
	if (lower == "1daxis" || lower == "axis") {
		return TTR("1D Axis Composite");
	}
	if (lower == "2dvector" || lower == "dpad") {
		return TTR("2D Vector Composite");
	}
	if (lower == "buttonwithonemodifier") {
		return TTR("Button With One Modifier Composite");
	}
	if (lower == "buttonwithtwomodifiers") {
		return TTR("Button With Two Modifiers Composite");
	}
	return p_path + " " + TTR("Composite");
}

String InputActionsEditor::_binding_text(const Ref<InputBinding> &p_binding) const {
	const String path = p_binding->get_control_path();
	if (p_binding->is_composite()) {
		return _composite_title(path);
	}
	String shown = path.is_empty() ? TTR("<No Binding>") : path;
	if (p_binding->is_part_of_composite()) {
		shown = p_binding->get_binding_name().capitalize() + ": " + shown;
	} else if (scheme_filter.is_empty() && !p_binding->get_groups().is_empty()) {
		shown += "   [" + p_binding->get_groups() + "]";
	}
	return shown;
}

Ref<InputActionMap> InputActionsEditor::_get_current_map() const {
	if (set.is_null()) {
		return Ref<InputActionMap>();
	}
	for (const Ref<InputActionMap> &m : set->get_map_list()) {
		if (m->get_id() == selected_map_id) {
			return m;
		}
	}
	return set->get_map_list().is_empty() ? Ref<InputActionMap>() : set->get_map_list()[0];
}

Ref<InputAction> InputActionsEditor::_get_selected_action() const {
	Ref<InputActionMap> map = _get_current_map();
	if (map.is_null()) {
		return Ref<InputAction>();
	}
	TreeItem *item = actions_tree->get_selected();
	while (item && item->get_parent() && item->get_parent() != actions_tree->get_root()) {
		item = item->get_parent();
	}
	if (!item) {
		return Ref<InputAction>();
	}
	return Ref<InputAction>(item->get_metadata(0));
}

Ref<InputBinding> InputActionsEditor::_get_selected_binding() const {
	TreeItem *item = actions_tree->get_selected();
	if (!item) {
		return Ref<InputBinding>();
	}
	return Ref<InputBinding>(item->get_metadata(0));
}

String InputActionsEditor::_unique_name(const Vector<String> &p_taken, const String &p_base) const {
	String name = p_base;
	int n = 1;
	while (p_taken.has(name)) {
		n++;
		name = p_base + " " + itos(n);
	}
	return name;
}

template <typename F>
void InputActionsEditor::_change(const String &p_name, F p_change) {
	ERR_FAIL_COND(set.is_null());
	const String before = set->to_json();
	p_change();
	const String after = set->to_json();
	if (before == after) {
		return;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(p_name, UndoRedo::MERGE_DISABLE, set.ptr());
	undo_redo->add_do_method(this, "_apply_snapshot", after);
	undo_redo->add_undo_method(this, "_apply_snapshot", before);
	undo_redo->commit_action(false);
	_after_change();
}

void InputActionsEditor::_apply_snapshot(const String &p_json) {
	ERR_FAIL_COND(set.is_null());
	Ref<InputActionSet> copy = InputActionSet::from_json(p_json);
	ERR_FAIL_COND(copy.is_null());
	set->_set_maps(copy->_get_maps());
	set->_set_schemes(copy->_get_schemes());
	set->set_set_name(copy->get_set_name());
	_after_change();
}

void InputActionsEditor::_after_change() {
	_set_dirty(true);
	if (auto_save->is_pressed()) {
		_save();
	}
	_rebuild();
}

void InputActionsEditor::_set_dirty(bool p_dirty) {
	dirty = p_dirty;
	String text = set.is_valid() ? set->get_path() : String();
	if (text.is_empty()) {
		text = TTR("(not saved)");
	}
	asset_label->set_text(dirty ? text + " (*)" : text);
	save_button->set_disabled(set.is_null() || !dirty);
}

void InputActionsEditor::_save() {
	ERR_FAIL_COND(set.is_null());
	if (set->get_path().is_empty() || set->get_path().contains("::")) {
		return;
	}
	const Error err = ResourceSaver::save(set, set->get_path());
	ERR_FAIL_COND_MSG(err != OK, vformat("Could not save \"%s\".", set->get_path()));
	if (EditorFileSystem::get_singleton()) {
		EditorFileSystem::get_singleton()->update_file(set->get_path());
	}
	_set_dirty(false);
}

void InputActionsEditor::_inspect(Object *p_object) {
	inspector->edit(p_object);
}

void InputActionsEditor::_rebuild() {
	rebuilding = true;
	_rebuild_schemes();
	_rebuild_maps();
	_rebuild_actions();
	rebuilding = false;
	_update_buttons();
}

void InputActionsEditor::_rebuild_schemes() {
	scheme_picker->clear();
	scheme_picker->add_item(TTR("All Control Schemes"));
	scheme_picker->set_item_metadata(0, String());
	if (set.is_null()) {
		return;
	}
	int select = 0;
	Ref<InputControlScheme> scheme;
	for (int i = 0; i < set->get_scheme_list().size(); i++) {
		scheme = set->get_scheme_list()[i];
		scheme_picker->add_item(scheme->get_scheme_name());
		scheme_picker->set_item_metadata(i + 1, scheme->get_binding_group());
		if (!scheme_filter.is_empty() && scheme->get_binding_group() == scheme_filter) {
			select = i + 1;
		}
	}
	if (select == 0) {
		scheme_filter = String();
	}
	scheme_picker->select(select);
}

void InputActionsEditor::_rebuild_maps() {
	maps_tree->clear();
	TreeItem *root = maps_tree->create_item();
	if (set.is_null()) {
		return;
	}
	Ref<InputActionMap> current = _get_current_map();
	for (const Ref<InputActionMap> &m : set->get_map_list()) {
		TreeItem *item = maps_tree->create_item(root);
		item->set_text(0, m->get_map_name());
		item->set_editable(0, true);
		item->set_metadata(0, m);
		if (m == current) {
			item->select(0);
			selected_map_id = m->get_id();
		}
	}
}

void InputActionsEditor::_rebuild_actions() {
	actions_tree->clear();
	TreeItem *root = actions_tree->create_item();
	Ref<InputActionMap> map = _get_current_map();
	if (map.is_null()) {
		return;
	}
	TreeItem *to_select = nullptr;
	for (const Ref<InputAction> &action : map->get_action_list()) {
		static const char *type_names[] = { "Value", "Button", "Pass Through" };
		TreeItem *action_item = actions_tree->create_item(root);
		action_item->set_text(0, action->get_action_name());
		action_item->set_tooltip_text(0, vformat(TTR("Action type: %s"), type_names[CLAMP((int)action->get_type(), 0, 2)]));
		action_item->set_editable(0, true);
		action_item->set_metadata(0, action);
		action_item->set_custom_color(0, get_theme_color(SNAME("font_color"), SNAME("Label")));
		if (action->get_id() == selected_item_id) {
			to_select = action_item;
		}
		TreeItem *last_composite = nullptr;
		for (const Ref<InputBinding> &b : map->get_binding_list()) {
			if (b->get_action() != action->get_action_name()) {
				continue;
			}
			TreeItem *parent = action_item;
			if (_is_part(b)) {
				if (!last_composite) {
					continue;
				}
				parent = last_composite;
			} else {
				last_composite = nullptr;
				if (!scheme_filter.is_empty() && !b->matches_group(scheme_filter)) {
					continue;
				}
			}
			TreeItem *item = actions_tree->create_item(parent);
			item->set_text(0, _binding_text(b));
			item->set_metadata(0, b);
			if (b->is_composite()) {
				last_composite = item;
			}
			if (b->get_id() == selected_item_id) {
				to_select = item;
			}
		}
		action_item->set_collapsed(false);
	}
	if (to_select) {
		to_select->select(0);
		TreeItem *p = to_select->get_parent();
		while (p) {
			p->set_collapsed(false);
			p = p->get_parent();
		}
	} else {
		selected_item_id = String();
	}
}

void InputActionsEditor::_update_buttons() {
	const bool has_set = set.is_valid();
	const bool has_map = _get_current_map().is_valid();
	Ref<InputBinding> binding = _get_selected_binding();
	Ref<InputAction> action = _get_selected_action();
	const bool binding_selected = binding.is_valid();
	add_map_button->set_disabled(!has_set);
	remove_map_button->set_disabled(!has_map);
	add_action_button->set_disabled(!has_map);
	add_binding_button->set_disabled(action.is_null());
	add_composite_button->set_disabled(action.is_null());
	remove_button->set_disabled(action.is_null() || (binding_selected && binding->is_part_of_composite()));
	listen_button->set_disabled(!binding_selected || binding->is_composite());
	add_scheme_button->set_disabled(!has_set);
	remove_scheme_button->set_disabled(scheme_filter.is_empty());
	edit_scheme_button->set_disabled(scheme_filter.is_empty());
	scheme_picker->set_disabled(!has_set);
	auto_save->set_disabled(!has_set);
}

void InputActionsEditor::_maps_selected() {
	if (rebuilding) {
		return;
	}
	TreeItem *item = maps_tree->get_selected();
	if (!item) {
		return;
	}
	Ref<InputActionMap> map = item->get_metadata(0);
	selected_map_id = map->get_id();
	selected_item_id = String();
	rebuilding = true;
	_rebuild_actions();
	rebuilding = false;
	_inspect(map.ptr());
	_update_buttons();
}

void InputActionsEditor::_actions_selected() {
	if (rebuilding) {
		return;
	}
	TreeItem *item = actions_tree->get_selected();
	if (!item) {
		return;
	}
	Ref<Resource> res = item->get_metadata(0);
	Ref<InputAction> action = res;
	Ref<InputBinding> binding = res;
	selected_item_id = action.is_valid() ? action->get_id() : (binding.is_valid() ? binding->get_id() : String());
	_inspect(res.ptr());
	_update_buttons();
}

void InputActionsEditor::_item_edited_maps() {
	if (rebuilding) {
		return;
	}
	TreeItem *item = maps_tree->get_edited();
	if (!item) {
		return;
	}
	Ref<InputActionMap> map = item->get_metadata(0);
	const String text = item->get_text(0).strip_edges();
	if (text.is_empty() || text == map->get_map_name()) {
		_rebuild();
		return;
	}
	Vector<String> taken;
	for (const Ref<InputActionMap> &m : set->get_map_list()) {
		if (m != map) {
			taken.push_back(m->get_map_name());
		}
	}
	const String name = _unique_name(taken, text);
	_change(TTR("Rename Action Map"), [&]() { map->set_map_name(name); });
}

void InputActionsEditor::_item_edited_actions() {
	if (rebuilding) {
		return;
	}
	TreeItem *item = actions_tree->get_edited();
	if (!item) {
		return;
	}
	Ref<InputAction> action = item->get_metadata(0);
	if (action.is_null()) {
		_rebuild();
		return;
	}
	Ref<InputActionMap> map = _get_current_map();
	const String text = item->get_text(0).strip_edges();
	if (text.is_empty() || text == action->get_action_name()) {
		_rebuild();
		return;
	}
	Vector<String> taken;
	for (const Ref<InputAction> &a : map->get_action_list()) {
		if (a != action) {
			taken.push_back(a->get_action_name());
		}
	}
	const String name = _unique_name(taken, text);
	_change(TTR("Rename Action"), [&]() { action->set_action_name(name); });
}

void InputActionsEditor::_scheme_picked(int p_index) {
	scheme_filter = String(scheme_picker->get_item_metadata(p_index));
	rebuilding = true;
	_rebuild_actions();
	rebuilding = false;
	_update_buttons();
}

void InputActionsEditor::_property_edited(const String &p_property) {
	// A property of the selected map, action, binding or scheme changed in the inspector.
	_set_dirty(true);
	if (auto_save->is_pressed()) {
		_save();
	}
	_rebuild();
}

void InputActionsEditor::_add_map() {
	ERR_FAIL_COND(set.is_null());
	Vector<String> taken;
	for (const Ref<InputActionMap> &m : set->get_map_list()) {
		taken.push_back(m->get_map_name());
	}
	const String name = _unique_name(taken, "New action map");
	_change(TTR("Add Action Map"), [&]() {
		Ref<InputActionMap> map = set->add_action_map(name);
		selected_map_id = map->get_id();
		selected_item_id = String();
	});
}

void InputActionsEditor::_remove_map() {
	Ref<InputActionMap> map = _get_current_map();
	ERR_FAIL_COND(map.is_null());
	_change(TTR("Remove Action Map"), [&]() {
		TypedArray<InputActionMap> maps = set->_get_maps();
		maps.erase(map);
		set->_set_maps(maps);
		selected_map_id = String();
		selected_item_id = String();
	});
}

void InputActionsEditor::_add_action() {
	Ref<InputActionMap> map = _get_current_map();
	ERR_FAIL_COND(map.is_null());
	Vector<String> taken;
	for (const Ref<InputAction> &a : map->get_action_list()) {
		taken.push_back(a->get_action_name());
	}
	const String name = _unique_name(taken, "New action");
	_change(TTR("Add Action"), [&]() {
		Ref<InputAction> action = map->add_action(name, InputAction::TYPE_VALUE);
		selected_item_id = action->get_id();
	});
	_inspect(map->find_action(name).ptr());
}

void InputActionsEditor::_add_binding() {
	Ref<InputActionMap> map = _get_current_map();
	Ref<InputAction> action = _get_selected_action();
	ERR_FAIL_COND(map.is_null() || action.is_null());
	Ref<InputBinding> created;
	_change(TTR("Add Binding"), [&]() {
		created = map->add_binding(action->get_action_name(), String(), scheme_filter);
		selected_item_id = created->get_id();
	});
	_inspect(created.ptr());
}

void InputActionsEditor::_add_composite(int p_kind) {
	Ref<InputActionMap> map = _get_current_map();
	Ref<InputAction> action = _get_selected_action();
	ERR_FAIL_COND(map.is_null() || action.is_null());
	Dictionary parts;
	String type;
	String control_type;
	switch (p_kind) {
		case COMPOSITE_1D_AXIS: {
			type = "1DAxis";
			control_type = "Axis";
			parts["negative"] = "";
			parts["positive"] = "";
		} break;
		case COMPOSITE_2D_VECTOR: {
			type = "2DVector";
			control_type = "Vector2";
			parts["up"] = "";
			parts["down"] = "";
			parts["left"] = "";
			parts["right"] = "";
		} break;
		case COMPOSITE_ONE_MODIFIER: {
			type = "ButtonWithOneModifier";
			parts["modifier"] = "";
			parts["button"] = "";
		} break;
		default: {
			type = "ButtonWithTwoModifiers";
			parts["modifier1"] = "";
			parts["modifier2"] = "";
			parts["button"] = "";
		} break;
	}
	Ref<InputBinding> created;
	_change(TTR("Add Composite"), [&]() {
		created = map->add_composite(action->get_action_name(), type, parts, scheme_filter);
		if (!control_type.is_empty() && action->get_expected_control_type().is_empty()) {
			action->set_expected_control_type(control_type);
		}
		selected_item_id = created->get_id();
	});
	_inspect(created.ptr());
}

void InputActionsEditor::_remove_selected() {
	Ref<InputActionMap> map = _get_current_map();
	Ref<InputAction> action = _get_selected_action();
	Ref<InputBinding> binding = _get_selected_binding();
	ERR_FAIL_COND(map.is_null() || action.is_null());
	if (binding.is_valid() && binding->is_part_of_composite()) {
		return;
	}
	_change(binding.is_valid() ? TTR("Remove Binding") : TTR("Remove Action"), [&]() {
		TypedArray<InputBinding> bindings = map->_get_bindings();
		TypedArray<InputBinding> kept;
		bool removing_parts = false;
		for (int i = 0; i < bindings.size(); i++) {
			Ref<InputBinding> b = bindings[i];
			bool remove = false;
			if (binding.is_valid()) {
				if (b == binding) {
					remove = true;
					removing_parts = binding->is_composite();
				} else if (removing_parts && b->is_part_of_composite()) {
					remove = true;
				} else {
					removing_parts = false;
				}
			} else {
				remove = b->get_action() == action->get_action_name();
			}
			if (!remove) {
				kept.push_back(b);
			}
		}
		map->_set_bindings(kept);
		if (!binding.is_valid()) {
			TypedArray<InputAction> actions = map->_get_actions();
			actions.erase(action);
			map->_set_actions(actions);
		}
		selected_item_id = String();
	});
	_inspect(map.ptr());
}

void InputActionsEditor::_add_scheme() {
	ERR_FAIL_COND(set.is_null());
	Vector<String> taken;
	for (int i = 0; i < set->get_scheme_list().size(); i++) {
		Ref<InputControlScheme> s = set->get_scheme_list()[i];
		taken.push_back(s->get_scheme_name());
	}
	const String name = _unique_name(taken, "New control scheme");
	Ref<InputControlScheme> created;
	_change(TTR("Add Control Scheme"), [&]() {
		created = set->add_control_scheme(name);
		scheme_filter = created->get_binding_group();
	});
	_inspect(created.ptr());
}

void InputActionsEditor::_remove_scheme() {
	ERR_FAIL_COND(set.is_null() || scheme_filter.is_empty());
	const String group = scheme_filter;
	_change(TTR("Remove Control Scheme"), [&]() {
		TypedArray<InputControlScheme> kept;
		for (int i = 0; i < set->get_scheme_list().size(); i++) {
			Ref<InputControlScheme> s = set->get_scheme_list()[i];
			if (s->get_binding_group() != group) {
				kept.push_back(s);
			}
		}
		set->_set_schemes(kept);
		// The group is also taken away from the bindings that used it.
		for (const Ref<InputActionMap> &m : set->get_map_list()) {
			for (const Ref<InputBinding> &b : m->get_binding_list()) {
				PackedStringArray groups = b->get_groups().split(";", false);
				if (groups.has(group)) {
					PackedStringArray rest;
					for (const String &g : groups) {
						if (g != group) {
							rest.push_back(g);
						}
					}
					b->set_groups(String(";").join(rest));
				}
			}
		}
		scheme_filter = String();
	});
}

void InputActionsEditor::_edit_scheme() {
	ERR_FAIL_COND(set.is_null() || scheme_filter.is_empty());
	for (int i = 0; i < set->get_scheme_list().size(); i++) {
		Ref<InputControlScheme> s = set->get_scheme_list()[i];
		if (s->get_binding_group() == scheme_filter) {
			_inspect(s.ptr());
			return;
		}
	}
}

void InputActionsEditor::_listen() {
	Ref<InputBinding> binding = _get_selected_binding();
	ERR_FAIL_COND(binding.is_null() || binding->is_composite());
	if (listening.is_valid() && listening->is_running()) {
		listening->cancel();
		return;
	}
	listening.instantiate();
	listening->set_binding(binding);
	listening->set_apply_automatically(false);
	listening->connect(SNAME("completed"), callable_mp(this, &InputActionsEditor::_listen_completed));
	listening->connect(SNAME("canceled"), callable_mp(this, &InputActionsEditor::_listen_stopped));
	listening->start();
	listen_button->set_text(TTR("Press a key or button... (Esc cancels)"));
	set_process_input(true);
}

void InputActionsEditor::_listen_completed(const String &p_path) {
	Ref<InputBinding> binding = listening.is_valid() ? listening->get_binding() : Ref<InputBinding>();
	_listen_stopped();
	if (binding.is_valid()) {
		_change(TTR("Set Binding Path"), [&]() { binding->set_control_path(p_path); });
		_inspect(binding.ptr());
	}
}

void InputActionsEditor::_listen_stopped() {
	set_process_input(false);
	listening.unref();
	listen_button->set_text(TTR("Listen"));
}

void InputActionsEditor::input(const Ref<InputEvent> &p_event) {
	if (listening.is_valid() && listening->is_running()) {
		if (InputRebindOperation::_dispatch(p_event)) {
			get_viewport()->set_input_as_handled();
		}
	}
}

void InputActionsEditor::edit(const Ref<InputActionSet> &p_set) {
	if (listening.is_valid() && listening->is_running()) {
		listening->cancel();
	}
	set = p_set;
	selected_map_id = String();
	selected_item_id = String();
	scheme_filter = String();
	_set_dirty(false);
	_rebuild();
	if (set.is_valid()) {
		Ref<InputActionMap> map = _get_current_map();
		_inspect(map.is_valid() ? (Object *)map.ptr() : (Object *)set.ptr());
	} else {
		_inspect(nullptr);
	}
}

void InputActionsEditor::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_THEME_CHANGED: {
			save_button->set_button_icon(get_editor_theme_icon(SNAME("Save")));
			add_map_button->set_button_icon(get_editor_theme_icon(SNAME("Add")));
			remove_map_button->set_button_icon(get_editor_theme_icon(SNAME("Remove")));
			add_action_button->set_button_icon(get_editor_theme_icon(SNAME("Add")));
			add_binding_button->set_button_icon(get_editor_theme_icon(SNAME("Add")));
			add_composite_button->set_button_icon(get_editor_theme_icon(SNAME("Add")));
			remove_button->set_button_icon(get_editor_theme_icon(SNAME("Remove")));
			add_scheme_button->set_button_icon(get_editor_theme_icon(SNAME("Add")));
			remove_scheme_button->set_button_icon(get_editor_theme_icon(SNAME("Remove")));
			edit_scheme_button->set_button_icon(get_editor_theme_icon(SNAME("Edit")));
		} break;
	}
}

void InputActionsEditor::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_apply_snapshot", "json"), &InputActionsEditor::_apply_snapshot);
}

InputActionsEditor::InputActionsEditor() {
	set_name(TTRC("Input Actions"));
	set_icon_name("Edit");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_input_actions_bottom_panel", TTRC("Toggle Input Actions Dock")));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	set_global(false);
	set_transient(true);
	set_custom_minimum_size(Size2(0, 260 * EDSCALE));

	VBoxContainer *main = memnew(VBoxContainer);
	add_child(main);

	HBoxContainer *header = memnew(HBoxContainer);
	main->add_child(header);
	asset_label = memnew(Label);
	asset_label->set_h_size_flags(SIZE_EXPAND_FILL);
	asset_label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	header->add_child(asset_label);
	auto_save = memnew(CheckBox);
	auto_save->set_text(TTR("Auto-Save"));
	header->add_child(auto_save);
	save_button = memnew(Button);
	save_button->set_text(TTR("Save Asset"));
	save_button->connect(SceneStringName(pressed), callable_mp(this, &InputActionsEditor::_save));
	header->add_child(save_button);

	HSplitContainer *outer = memnew(HSplitContainer);
	outer->set_v_size_flags(SIZE_EXPAND_FILL);
	main->add_child(outer);

	// Action maps.
	VBoxContainer *maps_box = memnew(VBoxContainer);
	maps_box->set_custom_minimum_size(Size2(180 * EDSCALE, 0));
	outer->add_child(maps_box);
	HBoxContainer *maps_header = memnew(HBoxContainer);
	maps_box->add_child(maps_header);
	Label *maps_label = memnew(Label);
	maps_label->set_text(TTR("Action Maps"));
	maps_label->set_h_size_flags(SIZE_EXPAND_FILL);
	maps_header->add_child(maps_label);
	add_map_button = memnew(Button);
	add_map_button->set_flat(true);
	add_map_button->set_tooltip_text(TTR("Add Action Map"));
	add_map_button->connect(SceneStringName(pressed), callable_mp(this, &InputActionsEditor::_add_map));
	maps_header->add_child(add_map_button);
	remove_map_button = memnew(Button);
	remove_map_button->set_flat(true);
	remove_map_button->set_tooltip_text(TTR("Remove Action Map"));
	remove_map_button->connect(SceneStringName(pressed), callable_mp(this, &InputActionsEditor::_remove_map));
	maps_header->add_child(remove_map_button);
	maps_tree = memnew(Tree);
	maps_tree->set_hide_root(true);
	maps_tree->set_v_size_flags(SIZE_EXPAND_FILL);
	maps_tree->connect(SNAME("item_selected"), callable_mp(this, &InputActionsEditor::_maps_selected));
	maps_tree->connect(SNAME("item_edited"), callable_mp(this, &InputActionsEditor::_item_edited_maps));
	maps_box->add_child(maps_tree);

	HSplitContainer *inner = memnew(HSplitContainer);
	inner->set_h_size_flags(SIZE_EXPAND_FILL);
	outer->add_child(inner);

	// Actions and their bindings.
	VBoxContainer *actions_box = memnew(VBoxContainer);
	actions_box->set_custom_minimum_size(Size2(300 * EDSCALE, 0));
	actions_box->set_h_size_flags(SIZE_EXPAND_FILL);
	inner->add_child(actions_box);
	HBoxContainer *scheme_row = memnew(HBoxContainer);
	actions_box->add_child(scheme_row);
	Label *actions_label = memnew(Label);
	actions_label->set_text(TTR("Actions"));
	actions_label->set_h_size_flags(SIZE_EXPAND_FILL);
	scheme_row->add_child(actions_label);
	scheme_picker = memnew(OptionButton);
	scheme_picker->set_tooltip_text(TTR("Only show the bindings of one control scheme."));
	scheme_picker->connect(SNAME("item_selected"), callable_mp(this, &InputActionsEditor::_scheme_picked));
	scheme_row->add_child(scheme_picker);
	add_scheme_button = memnew(Button);
	add_scheme_button->set_flat(true);
	add_scheme_button->set_tooltip_text(TTR("Add Control Scheme"));
	add_scheme_button->connect(SceneStringName(pressed), callable_mp(this, &InputActionsEditor::_add_scheme));
	scheme_row->add_child(add_scheme_button);
	edit_scheme_button = memnew(Button);
	edit_scheme_button->set_flat(true);
	edit_scheme_button->set_tooltip_text(TTR("Edit Control Scheme"));
	edit_scheme_button->connect(SceneStringName(pressed), callable_mp(this, &InputActionsEditor::_edit_scheme));
	scheme_row->add_child(edit_scheme_button);
	remove_scheme_button = memnew(Button);
	remove_scheme_button->set_flat(true);
	remove_scheme_button->set_tooltip_text(TTR("Remove Control Scheme"));
	remove_scheme_button->connect(SceneStringName(pressed), callable_mp(this, &InputActionsEditor::_remove_scheme));
	scheme_row->add_child(remove_scheme_button);

	actions_tree = memnew(Tree);
	actions_tree->set_hide_root(true);
	actions_tree->set_v_size_flags(SIZE_EXPAND_FILL);
	actions_tree->connect(SNAME("item_selected"), callable_mp(this, &InputActionsEditor::_actions_selected));
	actions_tree->connect(SNAME("item_edited"), callable_mp(this, &InputActionsEditor::_item_edited_actions));
	actions_box->add_child(actions_tree);

	HBoxContainer *action_buttons = memnew(HBoxContainer);
	actions_box->add_child(action_buttons);
	add_action_button = memnew(Button);
	add_action_button->set_text(TTR("Add Action"));
	add_action_button->connect(SceneStringName(pressed), callable_mp(this, &InputActionsEditor::_add_action));
	action_buttons->add_child(add_action_button);
	add_binding_button = memnew(Button);
	add_binding_button->set_text(TTR("Add Binding"));
	add_binding_button->connect(SceneStringName(pressed), callable_mp(this, &InputActionsEditor::_add_binding));
	action_buttons->add_child(add_binding_button);
	add_composite_button = memnew(MenuButton);
	add_composite_button->set_text(TTR("Add Composite"));
	add_composite_button->set_flat(false);
	PopupMenu *composites = add_composite_button->get_popup();
	composites->add_item(TTR("1D Axis"), COMPOSITE_1D_AXIS);
	composites->add_item(TTR("2D Vector"), COMPOSITE_2D_VECTOR);
	composites->add_item(TTR("Button With One Modifier"), COMPOSITE_ONE_MODIFIER);
	composites->add_item(TTR("Button With Two Modifiers"), COMPOSITE_TWO_MODIFIERS);
	composites->connect("id_pressed", callable_mp(this, &InputActionsEditor::_add_composite));
	action_buttons->add_child(add_composite_button);
	listen_button = memnew(Button);
	listen_button->set_text(TTR("Listen"));
	listen_button->set_tooltip_text(TTR("Sets the path of the selected binding to the next key, mouse button or gamepad control that is pressed."));
	listen_button->connect(SceneStringName(pressed), callable_mp(this, &InputActionsEditor::_listen));
	action_buttons->add_child(listen_button);
	remove_button = memnew(Button);
	remove_button->set_text(TTR("Remove"));
	remove_button->connect(SceneStringName(pressed), callable_mp(this, &InputActionsEditor::_remove_selected));
	action_buttons->add_child(remove_button);

	// Properties of the selection.
	VBoxContainer *properties_box = memnew(VBoxContainer);
	properties_box->set_custom_minimum_size(Size2(260 * EDSCALE, 0));
	properties_box->set_h_size_flags(SIZE_EXPAND_FILL);
	inner->add_child(properties_box);
	Label *properties_label = memnew(Label);
	properties_label->set_text(TTR("Properties"));
	properties_box->add_child(properties_label);
	inspector = memnew(EditorInspector);
	inspector->set_v_size_flags(SIZE_EXPAND_FILL);
	inspector->set_use_doc_hints(false);
	inspector->set_autoclear(true);
	inspector->connect(SNAME("property_edited"), callable_mp(this, &InputActionsEditor::_property_edited));
	properties_box->add_child(inspector);

	_set_dirty(false);
	_update_buttons();
}

void InputActionsEditorPlugin::edit(Object *p_object) {
	ERR_FAIL_NULL(editor);
	editor->edit(Ref<InputActionSet>(Object::cast_to<InputActionSet>(p_object)));
}

bool InputActionsEditorPlugin::handles(Object *p_object) const {
	return Object::cast_to<InputActionSet>(p_object) != nullptr;
}

void InputActionsEditorPlugin::make_visible(bool p_visible) {
	ERR_FAIL_NULL(editor);
	if (p_visible) {
		editor->make_visible();
	} else {
		editor->close();
	}
}

void InputActionsEditorPlugin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			editor = memnew(InputActionsEditor);
			EditorDockManager::get_singleton()->add_dock(editor);
			editor->close();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			EditorDockManager::get_singleton()->remove_dock(editor);
			memdelete(editor);
			editor = nullptr;
		} break;
	}
}
