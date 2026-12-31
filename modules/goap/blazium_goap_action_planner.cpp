/**************************************************************************/
/*  blazium_goap_action_planner.cpp                                       */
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

#include "blazium_goap_action_planner.h"

#include "core/object/class_db.h"

namespace {

struct SearchNode {
	Dictionary needs; // facts that still have to be made true, key -> wanted value
	int parent = -1;
	int action = -1; // index into the usable actions
	int64_t cost = 0;
	int length = 0;
};

struct QueueEntry {
	int64_t cost;
	int64_t order; // keeps equal costs in the order they were found
	int node;
};

inline bool entry_less(const QueueEntry &p_a, const QueueEntry &p_b) {
	return p_a.cost != p_b.cost ? p_a.cost < p_b.cost : p_a.order < p_b.order;
}

void heap_push(LocalVector<QueueEntry> &r_heap, const QueueEntry &p_entry) {
	r_heap.push_back(p_entry);
	uint32_t i = r_heap.size() - 1;
	while (i > 0) {
		uint32_t parent = (i - 1) / 2;
		if (!entry_less(r_heap[i], r_heap[parent])) {
			break;
		}
		SWAP(r_heap[i], r_heap[parent]);
		i = parent;
	}
}

QueueEntry heap_pop(LocalVector<QueueEntry> &r_heap) {
	QueueEntry top = r_heap[0];
	r_heap[0] = r_heap[r_heap.size() - 1];
	r_heap.resize(r_heap.size() - 1);
	uint32_t i = 0;
	const uint32_t n = r_heap.size();
	while (true) {
		uint32_t l = i * 2 + 1;
		uint32_t r = l + 1;
		uint32_t smallest = i;
		if (l < n && entry_less(r_heap[l], r_heap[smallest])) {
			smallest = l;
		}
		if (r < n && entry_less(r_heap[r], r_heap[smallest])) {
			smallest = r;
		}
		if (smallest == i) {
			break;
		}
		SWAP(r_heap[i], r_heap[smallest]);
		i = smallest;
	}
	return top;
}

// A text that is the same for equal sets of needs, whatever order they were added in.
String needs_key(const Dictionary &p_needs) {
	Vector<String> parts;
	for (const Variant &k : p_needs.keys()) {
		const Variant &v = p_needs[k];
		const bool number = v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT;
		parts.push_back(String(k) + "=" + (number ? String("n") : Variant::get_type_name(v.get_type())) + ":" + String(number ? Variant(double(v)) : v));
	}
	parts.sort();
	return String("|").join(parts);
}

} // namespace

void BlaziumGoapActionPlanner::set_actions(const TypedArray<BlaziumGoapAction> &p_actions) {
	actions.clear();
	for (int i = 0; i < p_actions.size(); i++) {
		BlaziumGoapAction *action = Object::cast_to<BlaziumGoapAction>(p_actions[i].operator Object *());
		if (action) {
			actions.push_back(action->get_instance_id());
		}
	}
}

TypedArray<BlaziumGoapAction> BlaziumGoapActionPlanner::get_plan(BlaziumGoapGoal *p_goal, const Dictionary &p_blackboard) {
	TypedArray<BlaziumGoapAction> plan;
	ERR_FAIL_NULL_V(p_goal, plan);

	Dictionary start;
	const Dictionary wanted = p_goal->get_desired_state();
	for (const Variant &key : wanted.keys()) {
		if (!BlaziumGoapWorldState::is_satisfied(p_blackboard.get(key, Variant()), wanted[key])) {
			start[key] = wanted[key];
		}
	}
	if (start.is_empty()) {
		return plan; // already true, nothing to do
	}

	// Only actions that may be used take part; their cost is fixed for this search.
	Vector<BlaziumGoapAction *> usable;
	Vector<int64_t> costs;
	for (const ObjectID &id : actions) {
		BlaziumGoapAction *action = Object::cast_to<BlaziumGoapAction>(ObjectDB::get_instance(id));
		if (action == nullptr || !action->is_enabled()) {
			continue;
		}
		action->prepare_action();
		if (!action->is_valid()) {
			continue;
		}
		usable.push_back(action);
		costs.push_back(MAX(0, action->get_cost(p_blackboard)));
	}

	LocalVector<SearchNode> nodes;
	LocalVector<QueueEntry> open;
	HashMap<String, int64_t> best_cost;
	int64_t order = 0;

	nodes.push_back({ start, -1, -1, 0, 0 });
	heap_push(open, { 0, order++, 0 });
	best_cost[needs_key(start)] = 0;

	int expansions = 0;
	while (!open.is_empty() && expansions < MAX_EXPANSIONS && nodes.size() < MAX_NODES) {
		const QueueEntry entry = heap_pop(open);
		const int index = entry.node;
		const SearchNode current = nodes[index]; // copy: the vector grows below
		const String key = needs_key(current.needs);
		if (best_cost.has(key) && best_cost[key] < current.cost) {
			continue; // a cheaper way to the same needs exists
		}

		if (current.needs.is_empty()) {
			// The search grew backwards from the goal, so the newest step is the one that runs first:
			// walking up the parents already lists the steps in the order they are performed.
			for (int i = index; nodes[i].parent != -1; i = nodes[i].parent) {
				plan.push_back(usable[nodes[i].action]);
			}
			return plan;
		}
		if (current.length >= MAX_PLAN_LENGTH) {
			continue;
		}
		expansions++;

		for (int a = 0; a < usable.size(); a++) {
			const Dictionary effects = usable[a]->get_effects();
			bool helps = false;
			bool clashes = false;
			for (const Variant &ek : effects.keys()) {
				if (!current.needs.has(ek)) {
					continue;
				}
				if (BlaziumGoapWorldState::is_satisfied(effects[ek], current.needs[ek])) {
					helps = true;
				} else {
					clashes = true; // would set a fact the goal needs differently
					break;
				}
			}
			if (!helps || clashes) {
				continue;
			}

			Dictionary next;
			for (const Variant &nk : current.needs.keys()) {
				if (!effects.has(nk)) {
					next[nk] = current.needs[nk];
				}
			}
			const Dictionary preconditions = usable[a]->get_preconditions();
			bool possible = true;
			for (const Variant &pk : preconditions.keys()) {
				const Variant &pv = preconditions[pk];
				if (effects.has(pk)) {
					// The action itself sets this fact: the precondition holds only if the effect agrees.
					if (!BlaziumGoapWorldState::is_satisfied(p_blackboard.get(pk, Variant()), pv) && !BlaziumGoapWorldState::is_satisfied(effects[pk], pv)) {
						possible = false;
						break;
					}
					continue;
				}
				if (BlaziumGoapWorldState::is_satisfied(p_blackboard.get(pk, Variant()), pv)) {
					continue;
				}
				if (next.has(pk) && !BlaziumGoapWorldState::is_satisfied(next[pk], pv)) {
					possible = false; // two steps would need the same fact to be different things
					break;
				}
				next[pk] = pv;
			}
			if (!possible) {
				continue;
			}

			const int64_t cost = current.cost + costs[a];
			const String next_key = needs_key(next);
			if (best_cost.has(next_key) && best_cost[next_key] <= cost) {
				continue;
			}
			best_cost[next_key] = cost;
			nodes.push_back({ next, index, a, cost, current.length + 1 });
			heap_push(open, { cost, order++, int(nodes.size() - 1) });
		}
	}
	return TypedArray<BlaziumGoapAction>();
}

void BlaziumGoapActionPlanner::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_actions", "actions"), &BlaziumGoapActionPlanner::set_actions);
	ClassDB::bind_method(D_METHOD("get_plan", "goal", "blackboard"), &BlaziumGoapActionPlanner::get_plan, DEFVAL(Dictionary()));
}
