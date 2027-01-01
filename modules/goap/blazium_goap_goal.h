/**************************************************************************/
/*  blazium_goap_goal.h                                                   */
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

#include "blazium_goap_world_state.h"

#include "scene/main/node.h"

class BlaziumGoapAgent;

// What an agent wants: a set of facts and values (desired_state) and how important that is (priority).
class BlaziumGoapGoal : public Node {
	GDCLASS(BlaziumGoapGoal, Node);

	Ref<BlaziumGoapWorldState> world_state;
	Node *actor = nullptr;
	BlaziumGoapAgent *agent = nullptr;

	Dictionary desired_state;
	int cost = 0;
	int priority = 0;
	bool enabled = true;
	bool default_valid_state = true;
	bool performing = false;

protected:
	static void _bind_methods();

	GDVIRTUAL0(_enter)
	GDVIRTUAL0(_exit)
	GDVIRTUAL1RC(int, _get_cost, Dictionary)
	GDVIRTUAL0RC(int, _get_priority)
	GDVIRTUAL0RC(bool, _is_valid)
	GDVIRTUAL0(_on_goal_achieved)
	GDVIRTUAL0(_on_goal_failed)
	GDVIRTUAL1(_perform, double)
	GDVIRTUAL0(_prepare)

public:
	void init(Node *p_actor, const Ref<BlaziumGoapWorldState> &p_world_state);

	StringName get_action_name() const { return get_name(); }
	BlaziumGoapAgent *get_agent() const { return agent; }
	void set_agent(BlaziumGoapAgent *p_agent) { agent = p_agent; }

	Dictionary get_desired_state() const { return desired_state; }
	void set_desired_state(const Dictionary &p_state) { desired_state = p_state; }
	int get_base_cost() const { return cost; }
	void set_base_cost(int p_cost) { cost = p_cost; }
	int get_base_priority() const { return priority; }
	void set_base_priority(int p_priority) { priority = p_priority; }
	bool is_enabled() const { return enabled; }
	void set_enabled(bool p_enabled) { enabled = p_enabled; }
	bool get_default_valid_state() const { return default_valid_state; }
	void set_default_valid_state(bool p_valid) { default_valid_state = p_valid; }

	int get_cost(const Dictionary &p_blackboard) const;
	int get_priority() const;
	bool is_valid() const;
	bool is_performing() const { return performing; }

	void prepare();
	void enter();
	void exit();
	void perform(double p_delta);
	void on_goal_achieved();
	void on_goal_failed();
};
