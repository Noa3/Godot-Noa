/**************************************************************************/
/*  particle_pool.cpp                                                     */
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

#include "particle_pool.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/object/object.h"
#include "scene/3d/cpu_particles_3d.h"
#include "scene/3d/gpu_particles_3d.h"
#include "scene/3d/node_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/timer.h"

void ParticlePool::_collect_particles(Node *p_node, Vector<Node *> &r_nodes) {
	if (Object::cast_to<GPUParticles3D>(p_node) || Object::cast_to<CPUParticles3D>(p_node)) {
		r_nodes.push_back(p_node);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_particles(p_node->get_child(i), r_nodes);
	}
}

int ParticlePool::_create_item() {
	ERR_FAIL_COND_V(scene.is_null(), -1);
	Node3D *node = Object::cast_to<Node3D>(scene->instantiate());
	ERR_FAIL_NULL_V_MSG(node, -1, "ParticlePool: the scene must have a Node3D as root.");
	const int index = items.size();
	Item item;
	item.node = node->get_instance_id();
	items.push_back(item);
	add_child(node);

	// Connect once; the order number tells a late signal of an earlier use from the current one.
	Vector<Node *> particles;
	_collect_particles(node, particles);
	for (Node *p : particles) {
		p->connect("finished", callable_mp(this, &ParticlePool::_on_finished_any).bind(index));
	}
	_set_active(index, false);
	return index;
}

int ParticlePool::_find_item(const Node *p_node) const {
	if (!p_node) {
		return -1;
	}
	const ObjectID id = p_node->get_instance_id();
	for (uint32_t i = 0; i < items.size(); i++) {
		if (items[i].node == id) {
			return i;
		}
	}
	return -1;
}

void ParticlePool::_set_active(int p_index, bool p_active) {
	Item &item = items[p_index];
	Node3D *node = Object::cast_to<Node3D>(ObjectDB::get_instance(item.node));
	if (!node) {
		return;
	}
	Vector<Node *> particles;
	_collect_particles(node, particles);
	item.active = p_active;
	if (p_active) {
		item.order = ++counter;
		item.pending = 0;
		node->set_process_mode(Node::PROCESS_MODE_INHERIT);
		node->set_visible(true);
		for (Node *p : particles) {
			bool finishes = false;
			if (GPUParticles3D *gp = Object::cast_to<GPUParticles3D>(p)) {
				if (p->has_method("play")) {
					p->call("clear");
					p->call("play");
					finishes = !bool(p->call("is_looping"));
				} else {
					gp->restart();
					finishes = gp->get_one_shot();
				}
			} else if (CPUParticles3D *cp = Object::cast_to<CPUParticles3D>(p)) {
				cp->restart();
				finishes = cp->get_one_shot();
			}
			if (finishes) {
				item.pending++;
			}
		}
		item.manual = item.pending == 0;
		if (auto_release_time > 0.0 && is_inside_tree()) {
			get_tree()->create_timer(auto_release_time)->connect("timeout", callable_mp(this, &ParticlePool::_on_timeout).bind(p_index, item.order));
		}
	} else {
		for (Node *p : particles) {
			if (GPUParticles3D *gp = Object::cast_to<GPUParticles3D>(p)) {
				if (p->has_method("stop")) {
					p->call("stop", 1); // Stop emitting and clear.
				} else {
					gp->set_emitting(false);
				}
			} else if (CPUParticles3D *cp = Object::cast_to<CPUParticles3D>(p)) {
				cp->set_emitting(false);
			}
		}
		node->set_visible(false);
		node->set_process_mode(Node::PROCESS_MODE_DISABLED);
	}
}

void ParticlePool::_on_finished_any(int p_index) {
	if (p_index < 0 || p_index >= (int)items.size() || !items[p_index].active) {
		return;
	}
	Item &item = items[p_index];
	if (item.pending > 0) {
		item.pending--;
		if (item.pending == 0) {
			_set_active(p_index, false);
		}
	}
}

void ParticlePool::_on_timeout(int p_index, uint64_t p_order) {
	if (p_index < 0 || p_index >= (int)items.size()) {
		return;
	}
	if (items[p_index].active && items[p_index].order == p_order) {
		_set_active(p_index, false);
	}
}

void ParticlePool::fill() {
	while ((int)items.size() < MIN(size, max_size)) {
		if (_create_item() < 0) {
			break;
		}
	}
}

Node3D *ParticlePool::spawn(const Transform3D &p_transform) {
	ERR_FAIL_COND_V_MSG(!is_inside_tree(), nullptr, "ParticlePool: add the pool to the scene tree before calling spawn().");
	ERR_FAIL_COND_V_MSG(scene.is_null(), nullptr, "ParticlePool: no scene is set.");
	int index = -1;
	for (uint32_t i = 0; i < items.size(); i++) {
		if (!items[i].active) {
			index = i;
			break;
		}
	}
	if (index < 0 && (int)items.size() < max_size) {
		index = _create_item();
	}
	if (index < 0 && recycle_oldest) {
		uint64_t oldest = UINT64_MAX;
		for (uint32_t i = 0; i < items.size(); i++) {
			if (items[i].order < oldest) {
				oldest = items[i].order;
				index = i;
			}
		}
		if (index >= 0) {
			_set_active(index, false);
		}
	}
	if (index < 0) {
		return nullptr;
	}
	Node3D *node = Object::cast_to<Node3D>(ObjectDB::get_instance(items[index].node));
	ERR_FAIL_NULL_V(node, nullptr);
	node->set_global_transform(p_transform);
	_set_active(index, true);
	return node;
}

void ParticlePool::release(Node3D *p_node) {
	const int index = _find_item(p_node);
	ERR_FAIL_COND_MSG(index < 0, "ParticlePool: the node does not belong to this pool.");
	if (items[index].active) {
		_set_active(index, false);
	}
}

void ParticlePool::release_all() {
	for (uint32_t i = 0; i < items.size(); i++) {
		if (items[i].active) {
			_set_active(i, false);
		}
	}
}

int ParticlePool::get_active_count() const {
	int n = 0;
	for (const Item &item : items) {
		n += item.active ? 1 : 0;
	}
	return n;
}

int ParticlePool::get_free_count() const {
	return (int)items.size() - get_active_count();
}

void ParticlePool::set_scene(const Ref<PackedScene> &p_scene) {
	scene = p_scene;
}

void ParticlePool::set_size(int p_size) {
	size = MAX(p_size, 0);
	if (is_inside_tree() && !Engine::get_singleton()->is_editor_hint()) {
		fill();
	}
}

void ParticlePool::set_max_size(int p_max) {
	max_size = MAX(p_max, 1);
}

void ParticlePool::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			if (!Engine::get_singleton()->is_editor_hint() && scene.is_valid()) {
				fill();
			}
		} break;
	}
}

void ParticlePool::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_scene", "scene"), &ParticlePool::set_scene);
	ClassDB::bind_method(D_METHOD("get_scene"), &ParticlePool::get_scene);
	ClassDB::bind_method(D_METHOD("set_size", "size"), &ParticlePool::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &ParticlePool::get_size);
	ClassDB::bind_method(D_METHOD("set_max_size", "max_size"), &ParticlePool::set_max_size);
	ClassDB::bind_method(D_METHOD("get_max_size"), &ParticlePool::get_max_size);
	ClassDB::bind_method(D_METHOD("set_recycle_oldest", "recycle"), &ParticlePool::set_recycle_oldest);
	ClassDB::bind_method(D_METHOD("is_recycle_oldest"), &ParticlePool::is_recycle_oldest);
	ClassDB::bind_method(D_METHOD("set_auto_release_time", "seconds"), &ParticlePool::set_auto_release_time);
	ClassDB::bind_method(D_METHOD("get_auto_release_time"), &ParticlePool::get_auto_release_time);

	ClassDB::bind_method(D_METHOD("fill"), &ParticlePool::fill);
	ClassDB::bind_method(D_METHOD("spawn", "transform"), &ParticlePool::spawn, DEFVAL(Transform3D()));
	ClassDB::bind_method(D_METHOD("release", "node"), &ParticlePool::release);
	ClassDB::bind_method(D_METHOD("release_all"), &ParticlePool::release_all);
	ClassDB::bind_method(D_METHOD("get_active_count"), &ParticlePool::get_active_count);
	ClassDB::bind_method(D_METHOD("get_free_count"), &ParticlePool::get_free_count);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "scene", PROPERTY_HINT_RESOURCE_TYPE, "PackedScene"), "set_scene", "get_scene");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "size", PROPERTY_HINT_RANGE, "0,1024,1,or_greater"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_size", PROPERTY_HINT_RANGE, "1,4096,1,or_greater"), "set_max_size", "get_max_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "recycle_oldest"), "set_recycle_oldest", "is_recycle_oldest");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "auto_release_time", PROPERTY_HINT_RANGE, "0,600,0.1,or_greater,suffix:s"), "set_auto_release_time", "get_auto_release_time");
}
