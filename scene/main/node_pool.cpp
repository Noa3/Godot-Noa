/**************************************************************************/
/*  node_pool.cpp                                                         */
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

#include "node_pool.h"

#include "core/object/class_db.h"
#include "scene/main/node.h"
#include "scene/main/scene_tree.h"

static const StringName &_acquire_method() {
	static const StringName name = StringName("_pool_acquire");
	return name;
}

static const StringName &_release_method() {
	static const StringName name = StringName("_pool_release");
	return name;
}

void NodePool::set_scene(const Ref<PackedScene> &p_scene) {
	if (scene == p_scene) {
		return;
	}
	// Idle nodes of the old scene can't be handed out for the new one.
	clear();
	scene = p_scene;
}

Ref<PackedScene> NodePool::get_scene() const {
	return scene;
}

void NodePool::set_max_idle(int p_max_idle) {
	max_idle = MAX(p_max_idle, 0);
	while ((int)idle.size() > max_idle) {
		Node *node = ObjectDB::get_instance<Node>(idle[idle.size() - 1]);
		idle.resize(idle.size() - 1);
		_free_idle_node(node);
	}
}

int NodePool::get_max_idle() const {
	return max_idle;
}

int NodePool::get_idle_count() const {
	return idle.size();
}

int64_t NodePool::get_created_count() const {
	return created;
}

int64_t NodePool::get_reused_count() const {
	return reused;
}

Node *NodePool::_instantiate() {
	ERR_FAIL_COND_V_MSG(scene.is_null(), nullptr, "NodePool has no scene.");
	Node *node = scene->instantiate();
	ERR_FAIL_NULL_V(node, nullptr);
	created++;
	return node;
}

void NodePool::_free_idle_node(Node *p_node) {
	if (!p_node) {
		return;
	}
	SceneTree *tree = SceneTree::get_singleton();
	if (tree && Thread::is_main_thread() && p_node->get_child_count() > 8) {
		// Big trees are taken apart over several frames, see SceneTree::free_gradually().
		tree->free_gradually(p_node);
	} else {
		memdelete(p_node);
	}
}

void NodePool::prewarm(int p_count) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), "NodePool can only be used from the main thread.");
	ERR_FAIL_COND_MSG(scene.is_null(), "NodePool has no scene.");
	while ((int)idle.size() < MIN(p_count, max_idle)) {
		Node *node = _instantiate();
		ERR_FAIL_NULL(node);
		idle.push_back(node->get_instance_id());
	}
}

Node *NodePool::acquire(Node *p_parent) {
	ERR_FAIL_COND_V_MSG(!Thread::is_main_thread(), nullptr, "NodePool can only be used from the main thread.");
	Node *node = nullptr;
	while (!idle.is_empty() && !node) {
		node = ObjectDB::get_instance<Node>(idle[idle.size() - 1]);
		idle.resize(idle.size() - 1);
		if (node) {
			reused++;
		}
	}
	if (!node) {
		node = _instantiate();
		ERR_FAIL_NULL_V(node, nullptr);
	}
	if (p_parent) {
		p_parent->add_child(node);
	}
	// The node (or its script) puts itself in its start state here: position, health, particles, ...
	if (node->has_method(_acquire_method())) {
		node->call(_acquire_method());
	}
	return node;
}

void NodePool::release(Node *p_node) {
	ERR_FAIL_COND_MSG(!Thread::is_main_thread(), "NodePool can only be used from the main thread.");
	ERR_FAIL_NULL(p_node);
	ERR_FAIL_COND_MSG(idle.find(p_node->get_instance_id()) >= 0, "The node is already in the pool.");
	if (p_node->has_method(_release_method())) {
		p_node->call(_release_method());
	}
	if (p_node->get_parent()) {
		p_node->get_parent()->remove_child(p_node);
	}
	if ((int)idle.size() < max_idle) {
		idle.push_back(p_node->get_instance_id());
	} else {
		_free_idle_node(p_node);
	}
}

void NodePool::clear() {
	for (ObjectID id : idle) {
		_free_idle_node(ObjectDB::get_instance<Node>(id));
	}
	idle.clear();
}

void NodePool::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_scene", "scene"), &NodePool::set_scene);
	ClassDB::bind_method(D_METHOD("get_scene"), &NodePool::get_scene);
	ClassDB::bind_method(D_METHOD("set_max_idle", "max_idle"), &NodePool::set_max_idle);
	ClassDB::bind_method(D_METHOD("get_max_idle"), &NodePool::get_max_idle);
	ClassDB::bind_method(D_METHOD("get_idle_count"), &NodePool::get_idle_count);
	ClassDB::bind_method(D_METHOD("get_created_count"), &NodePool::get_created_count);
	ClassDB::bind_method(D_METHOD("get_reused_count"), &NodePool::get_reused_count);
	ClassDB::bind_method(D_METHOD("prewarm", "count"), &NodePool::prewarm);
	ClassDB::bind_method(D_METHOD("acquire", "parent"), &NodePool::acquire, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("release", "node"), &NodePool::release);
	ClassDB::bind_method(D_METHOD("clear"), &NodePool::clear);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "scene", PROPERTY_HINT_RESOURCE_TYPE, "PackedScene"), "set_scene", "get_scene");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_idle", PROPERTY_HINT_RANGE, "0,100000,1,or_greater"), "set_max_idle", "get_max_idle");
}

NodePool::~NodePool() {
	// Idle nodes are not in the tree, nobody else would free them.
	for (ObjectID id : idle) {
		Node *node = ObjectDB::get_instance<Node>(id);
		if (node) {
			memdelete(node);
		}
	}
}
