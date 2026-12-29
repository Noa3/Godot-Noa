/**************************************************************************/
/*  prefab_override_support.cpp                                         */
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

#include "prefab_override_support.h"

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/main/node.h"
#include "scene/property_utils.h"
#include "scene/resources/packed_scene.h"

bool PrefabOverrideSupport::is_prefab_node(Object *p_object) {
	Node *node = Object::cast_to<Node>(p_object);
	if (!node || !EditorNode::get_singleton()) {
		return false;
	}
	Node *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (!edited_scene || !edited_scene->is_ancestor_of(node)) {
		return false;
	}
	return PropertyUtils::get_node_states_stack(node, edited_scene).size() > 0;
}

String PrefabOverrideSupport::get_source_scene(Node *p_node, NodePath &r_node_path) {
	Node *edited_scene = EditorNode::get_singleton() ? EditorNode::get_singleton()->get_edited_scene() : nullptr;
	if (!p_node || !edited_scene || p_node == edited_scene || !edited_scene->is_ancestor_of(p_node)) {
		return String();
	}
	// The root of an instance: its scene file is the prefab.
	if (!p_node->get_scene_file_path().is_empty()) {
		r_node_path = NodePath(".");
		return p_node->get_scene_file_path();
	}
	// A child of an instance (Editable Children): it is defined in the scene file of its owner.
	Node *owner = p_node->get_owner();
	if (owner && owner != edited_scene && !owner->get_scene_file_path().is_empty() && owner->is_ancestor_of(p_node)) {
		r_node_path = owner->get_path_to(p_node);
		return owner->get_scene_file_path();
	}
	return String();
}

bool PrefabOverrideSupport::can_apply_to_prefab(Node *p_node, const StringName &p_property) {
	NodePath node_path;
	if (get_source_scene(p_node, node_path).is_empty()) {
		return false;
	}
	// The placement of an instance root stays in the scene that holds the instance. Children are part of the prefab.
	if (node_path == NodePath(".")) {
		const String name = p_property;
		return !(name == "transform" || name == "position" || name == "rotation" || name == "rotation_degrees" || name == "scale" || name == "global_transform" || name == "global_position" || name == "global_rotation" || name == "skew" || name == "name");
	}
	return String(p_property) != "name";
}

PrefabOverrideSupport *PrefabOverrideSupport::singleton = nullptr;

void PrefabOverrideSupport::_bind_methods() {
	ClassDB::bind_method(D_METHOD("write_value", "path", "node_path", "property", "from", "to", "skip_node"), &PrefabOverrideSupport::write_value);
}

static Ref<PackedScene> _load_source(const String &p_path) {
	// The cached resource is the one the instances in open scenes refer to, so it is updated in place.
	return ResourceLoader::load(p_path, "PackedScene");
}

void PrefabOverrideSupport::write_value(const String &p_path, const NodePath &p_node_path, const StringName &p_property, const Variant &p_from, const Variant &p_to, ObjectID p_skip_node) {
	Ref<PackedScene> source = _load_source(p_path);
	ERR_FAIL_COND(source.is_null());
	Node *root = source->instantiate(PackedScene::GEN_EDIT_STATE_MAIN);
	ERR_FAIL_NULL(root);
	Node *target = root->get_node_or_null(p_node_path);
	if (!target) {
		memdelete(root);
		ERR_FAIL_MSG(vformat("The node '%s' was not found in the prefab '%s'.", String(p_node_path), p_path));
	}
	target->set(p_property, p_to);
	Error err = source->pack(root);
	memdelete(root);
	ERR_FAIL_COND_MSG(err != OK, vformat("Could not pack the prefab '%s'.", p_path));
	err = ResourceSaver::save(source, p_path);
	ERR_FAIL_COND_MSG(err != OK, vformat("Could not save the prefab '%s'.", p_path));

	// Instances in the open scenes that did not override the value show the new one now.
	EditorData &data = EditorNode::get_editor_data();
	for (int i = 0; i < data.get_edited_scene_count(); i++) {
		Node *scene_root = data.get_edited_scene_root(i);
		if (!scene_root) {
			continue;
		}
		List<Node *> stack;
		stack.push_back(scene_root);
		while (!stack.is_empty()) {
			Node *node = stack.front()->get();
			stack.pop_front();
			for (int c = 0; c < node->get_child_count(); c++) {
				stack.push_back(node->get_child(c));
			}
			if (node != scene_root && node->get_scene_file_path() == p_path) {
				Node *instance_node = node->get_node_or_null(p_node_path);
				if (instance_node && instance_node->get_instance_id() != p_skip_node && instance_node->get(p_property) == p_from) {
					instance_node->set(p_property, p_to);
				}
			}
		}
	}

	// The override marks in the Inspector are checked again.
	if (InspectorDock::get_inspector_singleton()) {
		callable_mp(InspectorDock::get_inspector_singleton(), &EditorInspector::update_tree).call_deferred(); // Not now: the property that opened the menu is freed by it.
	}
}

String PrefabOverrideSupport::apply_to_prefab(Node *p_node, const StringName &p_property) {
	NodePath node_path;
	const String path = get_source_scene(p_node, node_path);
	if (path.is_empty()) {
		return TTR("This node does not belong to a prefab.");
	}
	EditorData &data = EditorNode::get_editor_data();
	for (int i = 0; i < data.get_edited_scene_count(); i++) {
		if (data.get_scene_path(i) == path && data.is_scene_changed(i)) {
			return vformat(TTR("'%s' is open with unsaved changes. Save or close it first, then apply again."), path.get_file());
		}
	}
	Ref<PackedScene> source = _load_source(path);
	if (source.is_null()) {
		return vformat(TTR("Could not load the prefab '%s'."), path);
	}
	Node *probe = source->instantiate(PackedScene::GEN_EDIT_STATE_MAIN);
	if (!probe) {
		return vformat(TTR("Could not open the prefab '%s'."), path);
	}
	Node *probe_target = probe->get_node_or_null(node_path);
	if (!probe_target) {
		memdelete(probe);
		return vformat(TTR("The node '%s' does not exist in the prefab '%s' (anymore)."), String(node_path), path.get_file());
	}
	const Variant old_value = probe_target->get(p_property);
	memdelete(probe);
	const Variant new_value = p_node->get(p_property);

	if (!singleton) {
		singleton = memnew(PrefabOverrideSupport); // Lives as long as the editor: the undo history refers to it.
	}
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Apply to Prefab"), UndoRedo::MERGE_DISABLE, p_node, false, false);
	ur->add_do_method(singleton, "write_value", path, node_path, p_property, old_value, new_value, p_node->get_instance_id());
	ur->add_undo_method(singleton, "write_value", path, node_path, p_property, new_value, old_value, p_node->get_instance_id());
	ur->commit_action();

	// A scene tab of the source scene (without changes, checked above) is reloaded so that it shows the new value.
	for (int i = 0; i < data.get_edited_scene_count(); i++) {
		if (data.get_scene_path(i) == path) {
			EditorNode::get_singleton()->reload_scene(path);
			break;
		}
	}
	return String();
}
