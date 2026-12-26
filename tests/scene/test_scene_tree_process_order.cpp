/**************************************************************************/
/*  test_scene_tree_process_order.cpp                                     */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_scene_tree_process_order)

#include "core/math/random_pcg.h"
#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "scene/main/node.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

// The scene tree keeps its process lists sorted by priority and tree order. These tests check the
// order of _process / _physics_process calls against an independent computation, and that nodes
// can be added, freed, moved and re-prioritized while the lists are being processed.

namespace TestSceneTreeProcessOrder {

class OrderNode : public Node {
	GDCLASS(OrderNode, Node);

	void _notification(int p_what) {
		switch (p_what) {
			case NOTIFICATION_PROCESS: {
				process_calls++;
				if (log) {
					log->push_back(this);
				}
				if (action) {
					action(this);
				}
			} break;
			case NOTIFICATION_PHYSICS_PROCESS: {
				physics_calls++;
				if (log) {
					log->push_back(this);
				}
				if (action) {
					action(this);
				}
			} break;
		}
	}

public:
	int process_calls = 0;
	int physics_calls = 0;
	LocalVector<Node *> *log = nullptr;
	void (*action)(OrderNode *) = nullptr;
};

// Position of each node in a depth first walk (parent before children, siblings in order).
static void _tree_positions(Node *p_node, HashMap<Node *, int> &r_positions) {
	r_positions.insert(p_node, r_positions.size());
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_tree_positions(p_node->get_child(i), r_positions);
	}
}

// Expected call order: lower priority first, then tree order.
static LocalVector<Node *> _expected_order(Node *p_root, const LocalVector<OrderNode *> &p_nodes, bool p_physics) {
	HashMap<Node *, int> positions;
	_tree_positions(p_root, positions);
	LocalVector<OrderNode *> active;
	for (OrderNode *n : p_nodes) {
		if (p_physics ? n->is_physics_processing() : n->is_processing()) {
			active.push_back(n);
		}
	}
	// Insertion sort, the lists are small and this keeps the reference simple.
	for (uint32_t i = 1; i < active.size(); i++) {
		OrderNode *n = active[i];
		int prio = p_physics ? n->get_physics_process_priority() : n->get_process_priority();
		int pos = positions[n];
		int j = i;
		while (j > 0) {
			OrderNode *m = active[j - 1];
			int mprio = p_physics ? m->get_physics_process_priority() : m->get_process_priority();
			if (mprio < prio || (mprio == prio && positions[m] < pos)) {
				break;
			}
			active[j] = m;
			j--;
		}
		active[j] = n;
	}
	LocalVector<Node *> result;
	for (OrderNode *n : active) {
		result.push_back(n);
	}
	return result;
}

static void _run_frame(bool p_physics) {
	if (p_physics) {
		SceneTree::get_singleton()->physics_process(0);
	} else {
		SceneTree::get_singleton()->process(0);
	}
}

static void _check_order(Node *p_root, LocalVector<OrderNode *> &p_nodes, LocalVector<Node *> &r_log, bool p_physics) {
	r_log.clear();
	_run_frame(p_physics);
	LocalVector<Node *> expected = _expected_order(p_root, p_nodes, p_physics);
	REQUIRE(r_log.size() == expected.size());
	for (uint32_t i = 0; i < expected.size(); i++) {
		CHECK(r_log[i] == expected[i]);
	}
}

static OrderNode *_spawn(Node *p_parent, RandomPCG &p_rng, LocalVector<OrderNode *> &r_nodes, LocalVector<Node *> *p_log, bool p_physics) {
	OrderNode *n = memnew(OrderNode);
	n->log = p_log;
	int prio = (int)(p_rng.rand() % 5) - 2;
	if (p_physics) {
		n->set_physics_process_priority(prio);
		n->set_physics_process(true);
	} else {
		n->set_process_priority(prio);
		n->set_process(true);
	}
	p_parent->add_child(n);
	r_nodes.push_back(n);
	return n;
}

TEST_CASE("[SceneTree][Node] Process order stays sorted when nodes are added, freed, moved and re-prioritized") {
	for (int physics = 0; physics < 2; physics++) {
		const bool is_physics = physics == 1;
		RandomPCG rng(1234 + physics);
		Node *root = memnew(Node);
		SceneTree::get_singleton()->get_root()->add_child(root);
		LocalVector<OrderNode *> nodes;
		LocalVector<Node *> log;

		// A big list first (more than the 64 nodes after which new ones are merged in, not sorted again).
		for (int i = 0; i < 400; i++) {
			Node *parent = root;
			if (!nodes.is_empty() && rng.rand() % 10 < 7) {
				parent = nodes[rng.rand() % nodes.size()];
			}
			_spawn(parent, rng, nodes, &log, is_physics);
		}
		_check_order(root, nodes, log, is_physics);

		for (int round = 0; round < 40; round++) {
			int changes = rng.rand() % 12;
			for (int c = 0; c < changes; c++) {
				switch (rng.rand() % 5) {
					case 0:
					case 1: {
						Node *parent = root;
						if (rng.rand() % 10 < 7) {
							parent = nodes[rng.rand() % nodes.size()];
						}
						_spawn(parent, rng, nodes, &log, is_physics);
					} break;
					case 2: {
						if (nodes.size() > 300) {
							OrderNode *victim = nodes[rng.rand() % nodes.size()];
							LocalVector<OrderNode *> kept;
							for (OrderNode *n : nodes) {
								if (n != victim && !victim->is_ancestor_of(n)) {
									kept.push_back(n);
								}
							}
							nodes = kept;
							memdelete(victim);
						}
					} break;
					case 3: {
						OrderNode *n = nodes[rng.rand() % nodes.size()];
						OrderNode *p = nodes[rng.rand() % nodes.size()];
						if (n != p && !n->is_ancestor_of(p) && n->get_parent() != p) {
							n->reparent(p);
						}
					} break;
					case 4: {
						OrderNode *n = nodes[rng.rand() % nodes.size()];
						int prio = (int)(rng.rand() % 5) - 2;
						if (is_physics) {
							n->set_physics_process_priority(prio);
							n->set_physics_process(rng.rand() % 5 != 0);
						} else {
							n->set_process_priority(prio);
							n->set_process(rng.rand() % 5 != 0);
						}
					} break;
				}
			}
			_check_order(root, nodes, log, is_physics);
		}

		memdelete(root);
	}
}

// Actions that run while the scene tree is walking its process list.
static OrderNode *action_victim = nullptr;
static OrderNode *action_added = nullptr;
static Node *action_root = nullptr;

TEST_CASE("[SceneTree][Node] Nodes can be added, freed, moved and re-prioritized during processing") {
	Node *root = memnew(Node);
	SceneTree::get_singleton()->get_root()->add_child(root);
	LocalVector<OrderNode *> nodes;
	LocalVector<Node *> log;
	RandomPCG rng(99);
	for (int i = 0; i < 100; i++) {
		_spawn(root, rng, nodes, &log, false);
	}
	// Make the actors the first and the later nodes known victims. Priority -10 runs before all others.
	OrderNode *actor = _spawn(root, rng, nodes, &log, false);
	actor->set_process_priority(-10);
	OrderNode *victim = nodes[50];
	victim->set_process_priority(5); // Runs late, after the actor.
	OrderNode *mover = nodes[60];
	mover->set_process_priority(5);

	SUBCASE("Free a node that has not run yet") {
		action_victim = victim;
		actor->action = [](OrderNode *p_actor) {
			p_actor->action = nullptr;
			memdelete(action_victim);
		};
		log.clear();
		SceneTree::get_singleton()->process(0);
		bool victim_seen = false;
		for (Node *n : log) {
			if (n == victim) {
				victim_seen = true;
			}
		}
		// Not a dangling pointer: the freed node must not be called any more.
		CHECK_FALSE(victim_seen);
		nodes.erase(victim);
		_check_order(root, nodes, log, false);
	}

	SUBCASE("Add a node: runs from the next frame on") {
		action_added = nullptr;
		action_root = root;
		actor->action = [](OrderNode *p_actor) {
			p_actor->action = nullptr;
			action_added = memnew(OrderNode);
			action_added->set_process_priority(-20);
			action_added->set_process(true);
			action_root->add_child(action_added);
		};
		log.clear();
		SceneTree::get_singleton()->process(0);
		REQUIRE(action_added != nullptr);
		CHECK(action_added->process_calls == 0);
		action_added->log = &log;
		nodes.push_back(action_added);
		_check_order(root, nodes, log, false);
		CHECK(action_added->process_calls == 1);
		CHECK(log[0] == action_added);
	}

	SUBCASE("Move and re-prioritize a node that has not run yet") {
		action_victim = mover;
		actor->action = [](OrderNode *p_actor) {
			p_actor->action = nullptr;
			action_victim->set_process_priority(-50);
			action_victim->reparent(p_actor);
		};
		log.clear();
		SceneTree::get_singleton()->process(0);
		// Leaving the tree skips it for the rest of this frame, but it must never run twice.
		CHECK(mover->process_calls <= 1);
		_check_order(root, nodes, log, false);
		CHECK(log[0] == mover);
	}

	SUBCASE("Stop processing a node that has not run yet") {
		action_victim = victim;
		actor->action = [](OrderNode *p_actor) {
			p_actor->action = nullptr;
			action_victim->set_process(false);
		};
		log.clear();
		SceneTree::get_singleton()->process(0);
		CHECK(victim->process_calls == 0);
		_check_order(root, nodes, log, false);
	}

	memdelete(root);
}

TEST_CASE("[SceneTree][Node] Process thread groups keep their own order and handle changes") {
	Node *root = memnew(Node);
	SceneTree::get_singleton()->get_root()->add_child(root);
	RandomPCG rng(7);

	// Two groups processed on worker threads, one on the main thread. Each group logs into its own list.
	Node *group_a = memnew(Node);
	Node *group_b = memnew(Node);
	Node *group_main = memnew(Node);
	group_a->set_process_thread_group(Node::PROCESS_THREAD_GROUP_SUB_THREAD);
	group_b->set_process_thread_group(Node::PROCESS_THREAD_GROUP_SUB_THREAD);
	group_main->set_process_thread_group(Node::PROCESS_THREAD_GROUP_MAIN_THREAD);
	root->add_child(group_a);
	root->add_child(group_b);
	root->add_child(group_main);

	Node *groups[3] = { group_a, group_b, group_main };
	LocalVector<OrderNode *> nodes[3];
	LocalVector<Node *> logs[3];
	for (int g = 0; g < 3; g++) {
		for (int i = 0; i < 150; i++) {
			Node *parent = groups[g];
			if (!nodes[g].is_empty() && rng.rand() % 10 < 6) {
				parent = nodes[g][rng.rand() % nodes[g].size()];
			}
			_spawn(parent, rng, nodes[g], &logs[g], false);
		}
	}

	for (int round = 0; round < 20; round++) {
		for (int g = 0; g < 3; g++) {
			int adds = rng.rand() % 8;
			for (int i = 0; i < adds; i++) {
				_spawn(groups[g], rng, nodes[g], &logs[g], false);
			}
			if (nodes[g].size() > 100 && rng.rand() % 2 == 0) {
				OrderNode *victim = nodes[g][rng.rand() % nodes[g].size()];
				LocalVector<OrderNode *> kept;
				for (OrderNode *n : nodes[g]) {
					if (n != victim && !victim->is_ancestor_of(n)) {
						kept.push_back(n);
					}
				}
				nodes[g] = kept;
				memdelete(victim);
			}
			if (rng.rand() % 2 == 0) {
				OrderNode *n = nodes[g][rng.rand() % nodes[g].size()];
				n->set_process_priority((int)(rng.rand() % 5) - 2);
			}
			logs[g].clear();
		}
		SceneTree::get_singleton()->process(0);
		for (int g = 0; g < 3; g++) {
			LocalVector<Node *> expected = _expected_order(groups[g], nodes[g], false);
			REQUIRE(logs[g].size() == expected.size());
			for (uint32_t i = 0; i < expected.size(); i++) {
				CHECK(logs[g][i] == expected[i]);
			}
		}
	}

	memdelete(root);
}

} // namespace TestSceneTreeProcessOrder
