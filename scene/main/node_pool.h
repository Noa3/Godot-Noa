/**************************************************************************/
/*  node_pool.h                                                           */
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

#include "core/object/ref_counted.h"
#include "core/templates/local_vector.h"
#include "scene/resources/packed_scene.h"

class Node;

// Keeps finished nodes around so they can be used again instead of being freed and instantiated anew.
// Nothing is freed while the game runs, so there are no free spikes and no garbage for the C# collector.
class NodePool : public RefCounted {
	GDCLASS(NodePool, RefCounted);

	Ref<PackedScene> scene;
	int max_idle = 64;
	LocalVector<ObjectID> idle;
	int64_t created = 0;
	int64_t reused = 0;

	Node *_instantiate();
	void _free_idle_node(Node *p_node);

protected:
	static void _bind_methods();

public:
	void set_scene(const Ref<PackedScene> &p_scene);
	Ref<PackedScene> get_scene() const;
	void set_max_idle(int p_max_idle);
	int get_max_idle() const;

	int get_idle_count() const;
	int64_t get_created_count() const;
	int64_t get_reused_count() const;

	void prewarm(int p_count);
	Node *acquire(Node *p_parent = nullptr);
	void release(Node *p_node);
	void clear();

	~NodePool();
};
