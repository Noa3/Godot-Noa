/**************************************************************************/
/*  particle_pool.h                                                       */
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

#include "core/object/object_id.h"
#include "core/templates/local_vector.h"
#include "scene/main/node.h"
#include "scene/resources/packed_scene.h"

class Node3D;

// Godot-Noa: reuses effect scenes instead of creating and freeing them every time (Unity: an object pool for prefabs).
//
// Every instance keeps its particle buffers and materials, so spawning an effect costs a restart instead of the
// allocation of new GPU particle systems. Instances are children of the pool and stay hidden while they are free. A
// spawned instance goes back by itself when all of its non-looping particle systems are finished.
class ParticlePool : public Node {
	GDCLASS(ParticlePool, Node);

	struct Item {
		ObjectID node;
		int pending = 0; // Particle systems that still run and will report "finished".
		bool active = false;
		bool manual = false; // Nothing will report: needs release() or auto_release_time.
		uint64_t order = 0;
	};

	Ref<PackedScene> scene;
	int size = 8;
	int max_size = 32;
	bool recycle_oldest = true;
	double auto_release_time = 0.0;

	LocalVector<Item> items;
	uint64_t counter = 0;

	static void _collect_particles(Node *p_node, Vector<Node *> &r_nodes);
	int _create_item();
	int _find_item(const Node *p_node) const;
	void _set_active(int p_index, bool p_active);
	void _on_finished_any(int p_index);
	void _on_timeout(int p_index, uint64_t p_order);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_scene(const Ref<PackedScene> &p_scene);
	Ref<PackedScene> get_scene() const { return scene; }
	void set_size(int p_size);
	int get_size() const { return size; }
	void set_max_size(int p_max);
	int get_max_size() const { return max_size; }
	void set_recycle_oldest(bool p_recycle) { recycle_oldest = p_recycle; }
	bool is_recycle_oldest() const { return recycle_oldest; }
	void set_auto_release_time(double p_time) { auto_release_time = MAX(p_time, 0.0); }
	double get_auto_release_time() const { return auto_release_time; }

	// Creates the instances up to size now (otherwise this happens when the pool enters the tree).
	void fill();
	Node3D *spawn(const Transform3D &p_transform = Transform3D());
	void release(Node3D *p_node);
	void release_all();
	int get_active_count() const;
	int get_free_count() const;
};
