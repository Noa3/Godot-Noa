/**************************************************************************/
/*  blazium_goap_agent.h                                                  */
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

#include "blazium_goap_action.h"
#include "blazium_goap_action_planner.h"
#include "blazium_goap_goal.h"
#include "blazium_goap_world_state.h"

#include "core/variant/typed_array.h"
#include "scene/main/node.h"

// Runs goals and actions for one actor: picks the most important goal that is not yet true, plans the cheapest
// actions that make it true, and performs them one after another while watching that the plan still holds.
class BlaziumGoapAgent : public Node {
	GDCLASS(BlaziumGoapAgent, Node);

	// Seconds to wait before planning again after a goal could not be planned.
	static constexpr double RETRY_INTERVAL = 0.5;

	NodePath goals_path;
	NodePath actions_path;
	Node *actor = nullptr;
	bool initialized = false;

	Ref<BlaziumGoapWorldState> world_state;
	Ref<BlaziumGoapActionPlanner> planner;
	Vector<ObjectID> goals;
	Vector<ObjectID> action_ids;

	ObjectID current_goal_id;
	ObjectID current_action_id;
	TypedArray<BlaziumGoapAction> plan;
	int step = 0;
	bool action_entered = false;
	bool needs_plan = true;
	double retry_timer = 0.0;

	bool debug_enabled = false;
	String debug_prefix = "goap";

	BlaziumGoapGoal *_goal_from_id(ObjectID p_id) const;
	BlaziumGoapAction *_action_from_id(ObjectID p_id) const;
	BlaziumGoapGoal *_pick_goal();
	void _set_goal(BlaziumGoapGoal *p_goal);
	void _leave_action();
	void _set_plan(const TypedArray<BlaziumGoapAction> &p_plan);

	bool _debug_active() const;
	void _debug_send(const String &p_what, const Array &p_data) const;
	void _debug_send_registry() const;
	void _debug_send_goal() const;
	void _debug_send_plan() const;
	void _debug_send_step() const;
	void _debug_send_state() const;
	void _on_state_updated();

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void init(Node *p_actor);
	// One step of the agent loop, as run every frame. Public so tests can drive time by hand.
	void tick(double p_delta);

	NodePath get_goals_path() const { return goals_path; }
	void set_goals_path(const NodePath &p_path) { goals_path = p_path; }
	NodePath get_actions_path() const { return actions_path; }
	void set_actions_path(const NodePath &p_path) { actions_path = p_path; }

	Ref<BlaziumGoapWorldState> get_world_state() const { return world_state; }
	BlaziumGoapGoal *get_current_goal() const { return _goal_from_id(current_goal_id); }
	BlaziumGoapAction *get_current_action() const { return _action_from_id(current_action_id); }
	TypedArray<BlaziumGoapAction> get_current_plan() const { return plan; }

	bool is_debug_enabled() const { return debug_enabled; }
	void set_debug_enabled(bool p_enabled);
	String get_debug_prefix() const { return debug_prefix; }
	void set_debug_prefix(const String &p_prefix) { debug_prefix = p_prefix; }
	void debug_select();
};
