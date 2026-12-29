/**************************************************************************/
/*  prefab_tools.cpp                                                      */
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

#include "prefab_tools.h"

#include "prefab_header_plugin.h"

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "editor/docks/scene_tree_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/gui/editor_file_dialog.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/tree.h"
#include "scene/resources/packed_scene.h"

namespace {

bool _is_override_candidate(const PropertyInfo &p_info) {
	if (!(p_info.usage & PROPERTY_USAGE_STORAGE) || !(p_info.usage & PROPERTY_USAGE_EDITOR)) {
		return false;
	}
	// Identity of the node in its own scene is not an override of the prefab.
	return p_info.name != "name" && p_info.name != "scene_file_path" && p_info.name != "owner";
}

static void _diff_node(Node *p_instance, Node *p_fresh, Node *p_node, Vector<PrefabOverride> &r_result) {
	NodePath rel = p_instance->get_path_to(p_node);
	Node *other = p_fresh->get_node_or_null(rel);
	if (!other || other->get_class() != p_node->get_class()) {
		return;
	}
	List<PropertyInfo> props;
	p_node->get_property_list(&props);
	for (const PropertyInfo &pi : props) {
		if (!_is_override_candidate(pi)) {
			continue;
		}
		bool valid = false;
		Variant fresh_value = other->get(pi.name, &valid);
		if (!valid) {
			continue;
		}
		Variant value = p_node->get(pi.name);
		if (value != fresh_value) {
			PrefabOverride o;
			o.path = rel;
			o.property = pi.name;
			o.value = value;
			r_result.push_back(o);
		}
	}
}

static void _diff_subtree(Node *p_instance, Node *p_fresh, Node *p_node, Vector<PrefabOverride> &r_result) {
	_diff_node(p_instance, p_fresh, p_node, r_result);
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		// Only nodes that belong to the prefab; nodes added in the scene are not overrides.
		if (child->get_owner() == p_instance) {
			_diff_subtree(p_instance, p_fresh, child, r_result);
		}
	}
}

// Nodes below the instance that the edited scene added (their owner is the scene, not the prefab).
void _find_added(Node *p_instance, Node *p_node, Vector<PrefabOverride> &r_result) {
	Node *scene_owner = p_instance->get_owner();
	if (!scene_owner) {
		return;
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		if (child->get_owner() == scene_owner) {
			PrefabOverride o;
			o.kind = PrefabOverride::ADDED;
			o.path = p_instance->get_path_to(child);
			r_result.push_back(o);
		} else if (child->get_owner() == p_instance) {
			_find_added(p_instance, child, r_result);
		}
	}
}

// Prefab nodes that are missing in the instance.
void _find_removed(Node *p_instance, Node *p_fresh, Node *p_node, Vector<PrefabOverride> &r_result) {
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		if (child->get_owner() != p_fresh) {
			continue;
		}
		const NodePath rel = p_fresh->get_path_to(child);
		if (!p_instance->has_node(rel)) {
			PrefabOverride o;
			o.kind = PrefabOverride::REMOVED;
			o.path = rel;
			r_result.push_back(o);
		} else {
			_find_removed(p_instance, p_fresh, child, r_result);
		}
	}
}

// Properties of the instance and its prefab-owned children that differ from a fresh instance of its source scene.
// True for the root of an opened prefab variant (an inherited scene): its "prefab" is the base scene.
bool _is_variant_root(Node *p_node) {
	if (!p_node || p_node != EditorNode::get_singleton()->get_edited_scene()) {
		return false;
	}
	Ref<SceneState> base = p_node->get_scene_inherited_state();
	return base.is_valid() && !base->get_path().is_empty();
}

// The scene file the overrides of this node are measured against and written to: the prefab of an
// instance, or the base scene of a variant.
String _source_path(Node *p_node) {
	if (_is_variant_root(p_node)) {
		return p_node->get_scene_inherited_state()->get_path();
	}
	return p_node->get_scene_file_path();
}

// Nodes the variant added: they have no counterpart in the base but their parent has one.
void _find_added_in_variant(Node *p_root, Node *p_fresh, Node *p_node, Vector<PrefabOverride> &r_result) {
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		if (child->get_owner() != p_root) {
			continue;
		}
		const NodePath rel = p_root->get_path_to(child);
		if (!p_fresh->has_node(rel)) {
			PrefabOverride o;
			o.kind = PrefabOverride::ADDED;
			o.path = rel;
			r_result.push_back(o);
		} else {
			_find_added_in_variant(p_root, p_fresh, child, r_result);
		}
	}
}

Vector<PrefabOverride> _find_overrides(Node *p_instance, Ref<PackedScene> *r_source = nullptr) {
	Vector<PrefabOverride> result;
	Ref<PackedScene> source = ResourceLoader::load(_source_path(p_instance));
	if (source.is_null()) {
		return result;
	}
	if (r_source) {
		*r_source = source;
	}
	Node *fresh = source->instantiate();
	if (!fresh) {
		return result;
	}
	_diff_subtree(p_instance, fresh, p_instance, result);
	if (_is_variant_root(p_instance)) {
		// Inherited nodes cannot be deleted in a variant, so there is nothing "removed" to list.
		_find_added_in_variant(p_instance, fresh, p_instance, result);
	} else {
		_find_added(p_instance, p_instance, result);
		_find_removed(p_instance, fresh, fresh, result);
	}
	memdelete(fresh);
	return result;
}

void _collect_nodes(Node *p_node, Array &r_nodes) {
	r_nodes.push_back(p_node);
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_nodes(p_node->get_child(i), r_nodes);
	}
}

// Writes the given overrides into the source scene file of the instance. Not undoable.
Error _apply_to_prefab(Node *p_instance, Ref<PackedScene> p_source, const Vector<PrefabOverride> &p_entries, Ref<PackedScene> *r_saved = nullptr) {
	// Edit a state-preserving copy so inherited content of the prefab stays intact.
	Node *root = p_source->instantiate(PackedScene::GEN_EDIT_STATE_MAIN);
	ERR_FAIL_NULL_V(root, ERR_CANT_CREATE);
	for (const PrefabOverride &o : p_entries) {
		switch (o.kind) {
			case PrefabOverride::PROPERTY: {
				Node *target = root->get_node_or_null(o.path);
				if (target) {
					target->set(o.property, o.value);
				}
			} break;
			case PrefabOverride::ADDED: {
				Node *added = p_instance->get_node_or_null(o.path);
				Node *parent = added ? root->get_node_or_null(p_instance->get_path_to(added->get_parent())) : nullptr;
				if (parent) {
					Node *copy = added->duplicate();
					parent->add_child(copy, true);
					Array nodes;
					_collect_nodes(copy, nodes);
					for (int i = 0; i < nodes.size(); i++) {
						Object::cast_to<Node>(nodes[i])->set_owner(root);
					}
				}
			} break;
			case PrefabOverride::REMOVED: {
				Node *target = root->get_node_or_null(o.path);
				if (target && target != root && target->get_parent()) {
					target->get_parent()->remove_child(target);
					memdelete(target);
				}
			} break;
		}
	}
	Ref<PackedScene> packed;
	packed.instantiate();
	Error err = packed->pack(root);
	memdelete(root);
	if (err == OK) {
		const String path = _source_path(p_instance);
		packed->set_path(path, true);
		err = ResourceSaver::save(packed, path);
	}
	if (err == OK && r_saved) {
		*r_saved = packed;
	}
	return err;
}

// Forgets removed-node paths ("_removed_nodes" metadata on the instance) once the nodes are back in the
// instance or gone from the prefab. Adds its steps to the action that is currently being created.
void _forget_removed_paths(Node *p_instance, const Vector<PrefabOverride> &p_entries) {
	const Array old_removed = p_instance->get_meta(SNAME("_removed_nodes"), Array());
	Array new_removed = old_removed.duplicate();
	for (const PrefabOverride &o : p_entries) {
		if (o.kind == PrefabOverride::REMOVED) {
			new_removed.erase(o.path);
		}
	}
	if (new_removed.size() == old_removed.size()) {
		return;
	}
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	if (new_removed.is_empty()) {
		ur->add_do_method(p_instance, "remove_meta", SNAME("_removed_nodes"));
	} else {
		ur->add_do_method(p_instance, "set_meta", SNAME("_removed_nodes"), new_removed);
	}
	ur->add_undo_method(p_instance, "set_meta", SNAME("_removed_nodes"), old_removed);
}

// Puts the instance back to the state of its prefab for the given overrides (one undo step).
void _revert_in_scene(Node *p_instance, Ref<PackedScene> p_source, const Vector<PrefabOverride> &p_entries) {
	Node *fresh = p_source->instantiate();
	ERR_FAIL_NULL(fresh);
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Revert Prefab Overrides"));
	for (const PrefabOverride &o : p_entries) {
		Node *target = p_instance->get_node_or_null(o.path);
		Node *original = fresh->get_node_or_null(o.path);
		switch (o.kind) {
			case PrefabOverride::PROPERTY: {
				if (target && original) {
					ur->add_do_property(target, o.property, original->get(o.property));
					ur->add_undo_property(target, o.property, o.value);
				}
			} break;
			case PrefabOverride::ADDED: {
				if (!target || target == p_instance) {
					break;
				}
				Node *parent = target->get_parent();
				ur->add_do_method(parent, "remove_child", target);
				ur->add_undo_method(parent, "add_child", target, true);
				ur->add_undo_method(parent, "move_child", target, target->get_index());
				List<Node *> owned;
				target->get_owned_by(target->get_owner(), &owned);
				Array owners;
				for (Node *n : owned) {
					owners.push_back(n);
				}
				ur->add_undo_method(SceneTreeDock::get_singleton(), "_set_owners", target->get_owner(), owners);
				ur->add_undo_reference(target);
			} break;
			case PrefabOverride::REMOVED: {
				if (!original || original == fresh) {
					break;
				}
				Node *parent = p_instance->get_node_or_null(fresh->get_path_to(original->get_parent()));
				if (!parent) {
					break;
				}
				Node *copy = original->duplicate();
				Array nodes;
				_collect_nodes(copy, nodes);
				ur->add_do_method(parent, "add_child", copy, true);
				ur->add_do_method(parent, "move_child", copy, MIN(original->get_index(), parent->get_child_count()));
				ur->add_do_method(SceneTreeDock::get_singleton(), "_set_owners", p_instance, nodes);
				ur->add_undo_method(parent, "remove_child", copy);
				ur->add_do_reference(copy);
			} break;
		}
	}
	_forget_removed_paths(p_instance, p_entries);
	ur->commit_action();
	memdelete(fresh);
}

} // namespace

Node *PrefabToolsPlugin::_get_selected_instance() {
	TypedArray<Node> selected = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_nodes();
	Node *edited_root = EditorNode::get_singleton()->get_edited_scene();
	for (int i = 0; i < selected.size(); i++) {
		Node *n = Object::cast_to<Node>(selected[i]);
		if (n && n != edited_root && !n->get_scene_file_path().is_empty()) {
			return n;
		}
	}
	return nullptr;
}

void PrefabToolsPlugin::_create_variant() {
	Node *instance = _get_selected_instance();
	if (instance) {
		variant_source = instance->get_scene_file_path();
	} else {
		Node *root = EditorNode::get_singleton()->get_edited_scene();
		variant_source = root ? root->get_scene_file_path() : String();
	}
	if (variant_source.is_empty()) {
		EditorNode::get_singleton()->show_warning(TTR("Select an instanced prefab in the scene tree, or open a saved scene, to create a variant of it."));
		return;
	}
	variant_dialog->set_current_path(variant_source.get_basename() + "_variant.tscn");
	variant_dialog->popup_file_dialog();
}

void PrefabToolsPlugin::_variant_path_selected(const String &p_path) {
	Ref<PackedScene> source = ResourceLoader::load(variant_source);
	if (source.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("Could not load the source scene."));
		return;
	}
	// Instancing with the "main inherited" state makes the packed result an inherited scene.
	Node *inherited = source->instantiate(PackedScene::GEN_EDIT_STATE_MAIN_INHERITED);
	if (!inherited) {
		EditorNode::get_singleton()->show_warning(TTR("Could not instantiate the source scene."));
		return;
	}
	// Same steps the editor takes for "New Inherited Scene".
	Ref<SceneState> state = source->get_state();
	state->set_path(variant_source);
	inherited->set_scene_inherited_state(state);
	inherited->set_scene_file_path(String());
	inherited->set_scene_instance_state(Ref<SceneState>());

	Ref<PackedScene> variant;
	variant.instantiate();
	Error err = variant->pack(inherited);
	memdelete(inherited);
	if (err == OK) {
		err = ResourceSaver::save(variant, p_path);
	}
	if (err != OK) {
		EditorNode::get_singleton()->show_warning(TTR("Could not save the prefab variant."));
		return;
	}
	EditorNode::get_singleton()->load_scene(p_path);
}

void PrefabToolsPlugin::_revert_overrides() {
	Node *instance = _get_selected_instance();
	if (!instance) {
		EditorNode::get_singleton()->show_warning(TTR("Select an instanced prefab in the scene tree first."));
		return;
	}
	Ref<PackedScene> source;
	Vector<PrefabOverride> overrides = _find_overrides(instance, &source);
	if (source.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("Could not load the prefab of the selected instance."));
		return;
	}
	if (!overrides.is_empty()) {
		_revert_in_scene(instance, source, overrides);
	}
}

void PrefabToolsPlugin::_apply_overrides() {
	Node *instance = _get_selected_instance();
	if (!instance) {
		EditorNode::get_singleton()->show_warning(TTR("Select an instanced prefab in the scene tree first."));
		return;
	}
	apply_target = instance;
	apply_dialog->set_text(vformat(TTR("Write the overrides of this instance and its prefab nodes into \"%s\"?\nAll other instances of that prefab change too. This cannot be undone with Ctrl+Z."), instance->get_scene_file_path()));
	apply_dialog->popup_centered();
}

void PrefabToolsPlugin::_apply_confirmed() {
	Node *instance = apply_target;
	apply_target = nullptr;
	if (!instance || !instance->is_inside_tree()) {
		return;
	}
	Ref<PackedScene> source;
	Vector<PrefabOverride> overrides = _find_overrides(instance, &source);
	if (source.is_null() || overrides.is_empty()) {
		return;
	}
	_run_entries(overrides, true);
}

// Applies or reverts the given entries on the instance shown in the overrides dialog (or the selected one).
void PrefabToolsPlugin::_run_entries(const Vector<PrefabOverride> &p_entries, bool p_apply) {
	Node *instance = overrides_instance ? overrides_instance : _get_selected_instance();
	if (!instance || !instance->is_inside_tree() || p_entries.is_empty()) {
		return;
	}
	Ref<PackedScene> source = ResourceLoader::load(_source_path(instance));
	if (source.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("Could not load the prefab of the selected instance."));
		return;
	}
	if (!p_apply) {
		_revert_in_scene(instance, source, p_entries);
		return;
	}
	Ref<PackedScene> saved;
	if (_apply_to_prefab(instance, source, p_entries, &saved) != OK) {
		EditorNode::get_singleton()->show_warning(TTR("Could not write the prefab."));
		return;
	}
	// The instance still points at the prefab state from before the write. Without this, properties that
	// now equal the prefab would keep being saved as overrides in the scene.
	if (saved.is_valid()) {
		if (_is_variant_root(instance)) {
			instance->set_scene_inherited_state(saved->get_state());
		} else {
			instance->set_scene_instance_state(saved->get_state());
		}
	}
	{
		// Nodes that the prefab no longer has do not need to be listed as removed on the instance.
		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		ur->create_action(TTR("Update Removed Prefab Nodes"));
		_forget_removed_paths(instance, p_entries);
		ur->commit_action();
	}
	// Nodes that were added in the scene now belong to the prefab; take them out of the instance so they do not appear twice after the prefab reloads.
	Vector<PrefabOverride> added;
	for (const PrefabOverride &o : p_entries) {
		if (o.kind == PrefabOverride::ADDED) {
			added.push_back(o);
		}
	}
	if (!added.is_empty()) {
		_revert_in_scene(instance, source, added);
	}
}

PrefabToolsPlugin *PrefabToolsPlugin::singleton = nullptr;

void PrefabToolsPlugin::show_overrides_dialog() {
	if (singleton) {
		singleton->_open_overrides_dialog();
	}
}

void PrefabToolsPlugin::_open_overrides_dialog() {
	Node *instance = _get_selected_instance();
	if (!instance && _is_variant_root(EditorNode::get_singleton()->get_edited_scene())) {
		// A variant is open and no instance is selected: show the variant's overrides against its base.
		instance = EditorNode::get_singleton()->get_edited_scene();
	}
	if (!instance) {
		EditorNode::get_singleton()->show_warning(TTR("Select an instanced prefab in the scene tree first, or open a prefab variant."));
		return;
	}
	int instance_count = 0;
	{
		TypedArray<Node> selected = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_nodes();
		Node *edited_root = EditorNode::get_singleton()->get_edited_scene();
		for (int i = 0; i < selected.size(); i++) {
			Node *n = Object::cast_to<Node>(selected[i]);
			if (n && n != edited_root && !n->get_scene_file_path().is_empty()) {
				instance_count++;
			}
		}
	}
	if (instance_count > 1) {
		EditorNode::get_singleton()->show_warning(TTR("Several prefab instances are selected. Select only one to see its overrides."));
		return;
	}
	overrides_instance = instance;
	_fill_overrides_dialog();
	overrides_dialog->popup_centered(Size2(560, 420) * EDSCALE);
}

void PrefabToolsPlugin::_fill_overrides_dialog() {
	overrides_tree->clear();
	overrides_entries.clear();
	if (!overrides_instance || !overrides_instance->is_inside_tree()) {
		return;
	}
	const bool variant = _is_variant_root(overrides_instance);
	overrides_dialog->set_title(variant ? vformat(TTR("Variant overrides: %s (base: %s)"), overrides_instance->get_name(), _source_path(overrides_instance).get_file()) : vformat(TTR("Overrides: %s"), overrides_instance->get_name()));
	overrides_entries = _find_overrides(overrides_instance);
	TreeItem *root = overrides_tree->create_item();
	// Unnamed nodes have internal names like "@Node2D@1234": show the type instead.
	auto display_path = [&](const NodePath &p_path) {
		String result;
		Node *current = overrides_instance;
		for (int n = 0; n < p_path.get_name_count(); n++) {
			String part = p_path.get_name(n);
			current = current ? current->get_node_or_null(NodePath(part)) : nullptr;
			if (part.begins_with("@") && current) {
				part = current->get_class();
			}
			result += (result.is_empty() ? "" : "/") + part;
		}
		return result.is_empty() ? String(p_path) : result;
	};
	for (int i = 0; i < overrides_entries.size(); i++) {
		const PrefabOverride &o = overrides_entries[i];
		TreeItem *item = overrides_tree->create_item(root);
		String text;
		switch (o.kind) {
			case PrefabOverride::PROPERTY:
				text = vformat("%s: %s", display_path(o.path), String(o.property));
				break;
			case PrefabOverride::ADDED:
				text = vformat(TTR("Added node: %s"), display_path(o.path));
				break;
			case PrefabOverride::REMOVED:
				text = vformat(TTR("Removed node: %s"), String(o.path));
				break;
		}
		item->set_text(0, text);
		item->set_tooltip_text(0, text);
		item->set_metadata(0, i);
		item->add_button(1, overrides_tree->get_editor_theme_icon(SNAME("Reload")), 0, false, variant ? TTR("Revert this override to the base") : TTR("Revert this override"));
		item->add_button(2, overrides_tree->get_editor_theme_icon(SNAME("Save")), 1, false, variant ? TTR("Apply this override to the base prefab (changes all variants and instances of the base)") : TTR("Apply this override to the prefab"));
	}
	if (overrides_entries.is_empty()) {
		TreeItem *item = overrides_tree->create_item(root);
		item->set_text(0, TTR("No overrides."));
		item->set_selectable(0, false);
	}
}

void PrefabToolsPlugin::_overrides_button_pressed(Object *p_item, int p_column, int p_id, int p_mouse_button) {
	TreeItem *item = Object::cast_to<TreeItem>(p_item);
	if (!item) {
		return;
	}
	const int index = item->get_metadata(0);
	if (index < 0 || index >= overrides_entries.size()) {
		return;
	}
	Vector<PrefabOverride> one;
	one.push_back(overrides_entries[index]);
	_run_entries(one, p_id == 1);
	callable_mp(this, &PrefabToolsPlugin::_fill_overrides_dialog).call_deferred();
}

void PrefabToolsPlugin::_overrides_custom_action(const String &p_action) {
	_run_entries(overrides_entries, p_action == "apply_all");
	callable_mp(this, &PrefabToolsPlugin::_fill_overrides_dialog).call_deferred();
}

PrefabToolsPlugin::PrefabToolsPlugin() {
	singleton = this;
	Ref<PrefabHeaderInspectorPlugin> prefab_header;
	prefab_header.instantiate();
	add_inspector_plugin(prefab_header);
	variant_dialog = memnew(EditorFileDialog);
	variant_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	variant_dialog->set_title(TTR("Create Prefab Variant"));
	variant_dialog->add_filter("*.tscn", TTR("Scene"));
	variant_dialog->connect("file_selected", callable_mp(this, &PrefabToolsPlugin::_variant_path_selected));
	EditorNode::get_singleton()->get_gui_base()->add_child(variant_dialog);

	apply_dialog = memnew(ConfirmationDialog);
	apply_dialog->set_title(TTR("Apply Overrides to Prefab"));
	apply_dialog->connect(SceneStringName(confirmed), callable_mp(this, &PrefabToolsPlugin::_apply_confirmed));
	EditorNode::get_singleton()->get_gui_base()->add_child(apply_dialog);

	overrides_dialog = memnew(AcceptDialog);
	overrides_dialog->set_ok_button_text(TTR("Close"));
	overrides_tree = memnew(Tree);
	overrides_tree->set_columns(3);
	overrides_tree->set_hide_root(true);
	overrides_tree->set_column_expand(0, true);
	overrides_tree->set_column_expand(1, false);
	overrides_tree->set_column_expand(2, false);
	overrides_tree->set_column_custom_minimum_width(1, 32 * EDSCALE);
	overrides_tree->set_column_custom_minimum_width(2, 32 * EDSCALE);
	overrides_tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	overrides_tree->connect("button_clicked", callable_mp(this, &PrefabToolsPlugin::_overrides_button_pressed));
	overrides_dialog->add_child(overrides_tree);
	overrides_dialog->add_button(TTR("Revert All"), false, "revert_all");
	overrides_dialog->add_button(TTR("Apply All"), false, "apply_all");
	overrides_dialog->connect("custom_action", callable_mp(this, &PrefabToolsPlugin::_overrides_custom_action));
	EditorNode::get_singleton()->get_gui_base()->add_child(overrides_dialog);

	add_tool_menu_item(TTRC("Prefab: Create Variant..."), callable_mp(this, &PrefabToolsPlugin::_create_variant));
	add_tool_menu_item(TTRC("Prefab: Overrides..."), callable_mp(this, &PrefabToolsPlugin::_open_overrides_dialog));
	add_tool_menu_item(TTRC("Prefab: Revert Instance Overrides"), callable_mp(this, &PrefabToolsPlugin::_revert_overrides));
	add_tool_menu_item(TTRC("Prefab: Apply Instance Overrides..."), callable_mp(this, &PrefabToolsPlugin::_apply_overrides));
}

PrefabToolsPlugin::~PrefabToolsPlugin() {
	if (singleton == this) {
		singleton = nullptr;
	}
	remove_tool_menu_item(TTRC("Prefab: Overrides..."));
	remove_tool_menu_item(TTRC("Prefab: Create Variant..."));
	remove_tool_menu_item(TTRC("Prefab: Revert Instance Overrides"));
	remove_tool_menu_item(TTRC("Prefab: Apply Instance Overrides..."));
}

#endif // TOOLS_ENABLED
