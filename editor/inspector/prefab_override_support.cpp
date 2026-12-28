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
#include "editor/editor_node.h"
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

bool PrefabOverrideSupport::can_apply_to_prefab(Node *p_node, const StringName &p_property) {
	// Only the root of an instance: its scene file is the prefab. The root's own placement stays in the scene.
	if (!p_node || p_node->get_scene_file_path().is_empty() || p_node == EditorNode::get_singleton()->get_edited_scene()) {
		return false;
	}
	const String name = p_property;
	return !(name == "transform" || name == "position" || name == "rotation" || name == "rotation_degrees" || name == "scale" || name == "global_transform" || name == "global_position" || name == "global_rotation" || name == "skew" || name == "name");
}

String PrefabOverrideSupport::apply_to_prefab(Node *p_node, const StringName &p_property, const Variant &p_value) {
	const String path = p_node->get_scene_file_path();
	Ref<PackedScene> source = ResourceLoader::load(path, "PackedScene", ResourceFormatLoader::CACHE_MODE_REPLACE);
	if (source.is_null()) {
		return vformat(TTR("Could not load the prefab '%s'."), path);
	}
	Node *root = source->instantiate(PackedScene::GEN_EDIT_STATE_MAIN);
	if (!root) {
		return vformat(TTR("Could not open the prefab '%s'."), path);
	}
	root->set(p_property, p_value);
	Error err = source->pack(root);
	memdelete(root);
	if (err != OK) {
		return vformat(TTR("Could not pack the prefab '%s'."), path);
	}
	err = ResourceSaver::save(source, path);
	if (err != OK) {
		return vformat(TTR("Could not save the prefab '%s'."), path);
	}
	return String();
}
