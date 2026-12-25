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

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/gui/editor_file_dialog.h"
#include "scene/gui/dialogs.h"
#include "scene/resources/packed_scene.h"

namespace {

bool _is_override_candidate(const PropertyInfo &p_info) {
	if (!(p_info.usage & PROPERTY_USAGE_STORAGE) || !(p_info.usage & PROPERTY_USAGE_EDITOR)) {
		return false;
	}
	// Identity of the node in its own scene is not an override of the prefab.
	return p_info.name != "name" && p_info.name != "scene_file_path" && p_info.name != "owner";
}

// Properties of the instance root that differ from a fresh instance of its source scene.
Vector<Pair<StringName, Variant>> _find_overrides(Node *p_instance, Ref<PackedScene> *r_source = nullptr) {
	Vector<Pair<StringName, Variant>> result;
	Ref<PackedScene> source = ResourceLoader::load(p_instance->get_scene_file_path());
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
	List<PropertyInfo> props;
	p_instance->get_property_list(&props);
	for (const PropertyInfo &pi : props) {
		if (!_is_override_candidate(pi)) {
			continue;
		}
		bool valid = false;
		Variant fresh_value = fresh->get(pi.name, &valid);
		if (!valid) {
			continue;
		}
		Variant value = p_instance->get(pi.name);
		if (value != fresh_value) {
			result.push_back(Pair<StringName, Variant>(pi.name, value));
		}
	}
	memdelete(fresh);
	return result;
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
	Vector<Pair<StringName, Variant>> overrides = _find_overrides(instance, &source);
	if (source.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("Could not load the prefab of the selected instance."));
		return;
	}
	if (overrides.is_empty()) {
		return;
	}
	Node *fresh = source->instantiate();
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Revert Prefab Overrides"));
	for (const Pair<StringName, Variant> &o : overrides) {
		ur->add_do_property(instance, o.first, fresh->get(o.first));
		ur->add_undo_property(instance, o.first, o.second);
	}
	ur->commit_action();
	memdelete(fresh);
}

void PrefabToolsPlugin::_apply_overrides() {
	Node *instance = _get_selected_instance();
	if (!instance) {
		EditorNode::get_singleton()->show_warning(TTR("Select an instanced prefab in the scene tree first."));
		return;
	}
	apply_target = instance;
	apply_dialog->set_text(vformat(TTR("Write the property overrides of this instance's root node into \"%s\"?\nAll other instances of that prefab change too. This cannot be undone with Ctrl+Z."), instance->get_scene_file_path()));
	apply_dialog->popup_centered();
}

void PrefabToolsPlugin::_apply_confirmed() {
	Node *instance = apply_target;
	apply_target = nullptr;
	if (!instance || !instance->is_inside_tree()) {
		return;
	}
	Ref<PackedScene> source;
	Vector<Pair<StringName, Variant>> overrides = _find_overrides(instance, &source);
	if (source.is_null() || overrides.is_empty()) {
		return;
	}
	// Edit a state-preserving copy so inherited content of the prefab stays intact.
	Node *root = source->instantiate(PackedScene::GEN_EDIT_STATE_MAIN);
	if (!root) {
		return;
	}
	for (const Pair<StringName, Variant> &o : overrides) {
		root->set(o.first, o.second);
	}
	Ref<PackedScene> packed;
	packed.instantiate();
	Error err = packed->pack(root);
	memdelete(root);
	if (err == OK) {
		packed->set_path(instance->get_scene_file_path(), true);
		err = ResourceSaver::save(packed, instance->get_scene_file_path());
	}
	if (err != OK) {
		EditorNode::get_singleton()->show_warning(TTR("Could not write the prefab."));
	}
}

PrefabToolsPlugin::PrefabToolsPlugin() {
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

	add_tool_menu_item(TTRC("Prefab: Create Variant..."), callable_mp(this, &PrefabToolsPlugin::_create_variant));
	add_tool_menu_item(TTRC("Prefab: Revert Instance Overrides"), callable_mp(this, &PrefabToolsPlugin::_revert_overrides));
	add_tool_menu_item(TTRC("Prefab: Apply Instance Overrides..."), callable_mp(this, &PrefabToolsPlugin::_apply_overrides));
}

PrefabToolsPlugin::~PrefabToolsPlugin() {
	remove_tool_menu_item(TTRC("Prefab: Create Variant..."));
	remove_tool_menu_item(TTRC("Prefab: Revert Instance Overrides"));
	remove_tool_menu_item(TTRC("Prefab: Apply Instance Overrides..."));
}

#endif // TOOLS_ENABLED
