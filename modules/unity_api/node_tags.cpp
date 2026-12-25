/**************************************************************************/
/*  node_tags.cpp                                                         */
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

#include "node_tags.h"

#include "core/object/class_db.h"
#include "scene/main/node.h"
#include "scene/main/scene_tree.h"

const char *NodeTags::UNTAGGED = "Untagged";
const char *NodeTags::PREFIX = "tag:";

void NodeTags::set_tag(Node *p_node, const String &p_tag) {
	ERR_FAIL_NULL(p_node);
	String current = get_tag(p_node);
	if (current != UNTAGGED) {
		p_node->remove_from_group(String(PREFIX) + current);
	}
	if (!p_tag.is_empty() && p_tag != UNTAGGED) {
		p_node->add_to_group(String(PREFIX) + p_tag, true);
	}
}

String NodeTags::get_tag(const Node *p_node) {
	ERR_FAIL_NULL_V(p_node, UNTAGGED);
	List<Node::GroupInfo> groups;
	p_node->get_groups(&groups);
	for (const Node::GroupInfo &g : groups) {
		String name = g.name;
		if (name.begins_with(PREFIX)) {
			return name.substr(String(PREFIX).length());
		}
	}
	return UNTAGGED;
}

bool NodeTags::compare_tag(const Node *p_node, const String &p_tag) {
	ERR_FAIL_NULL_V(p_node, false);
	if (p_tag.is_empty() || p_tag == UNTAGGED) {
		return get_tag(p_node) == UNTAGGED;
	}
	return p_node->is_in_group(String(PREFIX) + p_tag);
}

Node *NodeTags::find_with_tag(SceneTree *p_tree, const String &p_tag) {
	ERR_FAIL_NULL_V(p_tree, nullptr);
	return p_tree->get_first_node_in_group(String(PREFIX) + p_tag);
}

TypedArray<Node> NodeTags::find_all_with_tag(SceneTree *p_tree, const String &p_tag) {
	ERR_FAIL_NULL_V(p_tree, TypedArray<Node>());
	TypedArray<Node> result;
	for (Node *n : p_tree->get_nodes_in_group(String(PREFIX) + p_tag)) {
		result.push_back(n);
	}
	return result;
}

void NodeTags::_bind_methods() {
	ClassDB::bind_static_method("NodeTags", D_METHOD("set_tag", "node", "tag"), &NodeTags::set_tag);
	ClassDB::bind_static_method("NodeTags", D_METHOD("get_tag", "node"), &NodeTags::get_tag);
	ClassDB::bind_static_method("NodeTags", D_METHOD("compare_tag", "node", "tag"), &NodeTags::compare_tag);
	ClassDB::bind_static_method("NodeTags", D_METHOD("find_with_tag", "tree", "tag"), &NodeTags::find_with_tag);
	ClassDB::bind_static_method("NodeTags", D_METHOD("find_all_with_tag", "tree", "tag"), &NodeTags::find_all_with_tag);
}
