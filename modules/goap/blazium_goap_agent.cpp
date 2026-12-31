/**************************************************************************/
/*  blazium_goap_agent.cpp                                                */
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

#include "blazium_goap_agent.h"

#include "core/config/engine.h"
#ifdef DEBUG_ENABLED
#include "core/debugger/engine_debugger.h"
#endif
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"

BlaziumGoapGoal *BlaziumGoapAgent::_goal_from_id(ObjectID p_id) const {
	return p_id.is_valid() ? Object::cast_to<BlaziumGoapGoal>(ObjectDB::get_instance(p_id)) : nullptr;
}

BlaziumGoapAction *BlaziumGoapAgent::_action_from_id(ObjectID p_id) const {
	return p_id.is_valid() ? Object::cast_to<BlaziumGoapAction>(ObjectDB::get_instance(p_id)) : nullptr;
}

void BlaziumGoapAgent::init(Node *p_actor) {
	ERR_FAIL_NULL(p_actor);
	if (initialized && world_state.is_valid()) {
		world_state->disconnect(SNAME("state_updated"), callable_mp(this, &BlaziumGoapAgent::_on_state_updated));
	}
	actor = p_actor;
	if (world_state.is_null()) {
		world_state.instantiate();
	}
	if (planner.is_null()) {
		planner.instantiate();
	}
	world_state->connect(SNAME("state_updated"), callable_mp(this, &BlaziumGoapAgent::_on_state_updated));

	goals.clear();
	action_ids.clear();
	TypedArray<BlaziumGoapAction> found_actions;

	Node *goal_parent = goals_path.is_empty() ? nullptr : get_node_or_null(goals_path);
	if (goal_parent) {
		for (int i = 0; i < goal_parent->get_child_count(); i++) {
			BlaziumGoapGoal *goal = Object::cast_to<BlaziumGoapGoal>(goal_parent->get_child(i));
			if (goal) {
				goal->init(actor, world_state);
				goal->set_agent(this);
				goals.push_back(goal->get_instance_id());
			}
		}
	} else {
		WARN_PRINT("BlaziumGoapAgent: goals_node does not point to a node.");
	}
	Node *action_parent = actions_path.is_empty() ? nullptr : get_node_or_null(actions_path);
	if (action_parent) {
		for (int i = 0; i < action_parent->get_child_count(); i++) {
			BlaziumGoapAction *action = Object::cast_to<BlaziumGoapAction>(action_parent->get_child(i));
			if (action) {
				action->init(actor, world_state);
				action->set_agent(this);
				action_ids.push_back(action->get_instance_id());
				found_actions.push_back(action);
			}
		}
	} else {
		WARN_PRINT("BlaziumGoapAgent: actions_node does not point to a node.");
	}
	planner->set_actions(found_actions);

	plan.clear();
	step = 0;
	current_goal_id = ObjectID();
	current_action_id = ObjectID();
	action_entered = false;
	needs_plan = true;
	retry_timer = 0.0;
	initialized = true;
	set_process(true);

	if (_debug_active()) {
		_debug_send_registry();
		_debug_send_state();
	}
}

BlaziumGoapGoal *BlaziumGoapAgent::_pick_goal() {
	BlaziumGoapGoal *best = nullptr;
	int best_priority = 0;
	for (const ObjectID &id : goals) {
		BlaziumGoapGoal *goal = _goal_from_id(id);
		if (goal == nullptr || !goal->is_enabled()) {
			continue;
		}
		goal->prepare();
		if (!goal->is_valid()) {
			continue;
		}
		if (BlaziumGoapWorldState::all_satisfied(world_state->get_state_dictionary(), goal->get_desired_state())) {
			continue; // already true
		}
		const int priority = goal->get_priority();
		if (best == nullptr || priority > best_priority) {
			best = goal;
			best_priority = priority;
		}
	}
	return best;
}

void BlaziumGoapAgent::_leave_action() {
	BlaziumGoapAction *action = get_current_action();
	if (action && action_entered) {
		action->exit();
	}
	action_entered = false;
	current_action_id = ObjectID();
}

void BlaziumGoapAgent::_set_plan(const TypedArray<BlaziumGoapAction> &p_plan) {
	_leave_action();
	plan = p_plan;
	step = 0;
	needs_plan = false;
	emit_signal(SNAME("plan_changed"), plan);
	if (_debug_active()) {
		_debug_send_plan();
		_debug_send_step();
	}
}

void BlaziumGoapAgent::_set_goal(BlaziumGoapGoal *p_goal) {
	BlaziumGoapGoal *old = get_current_goal();
	if (old == p_goal) {
		return;
	}
	_leave_action();
	if (old) {
		old->exit();
	}
	current_goal_id = p_goal ? p_goal->get_instance_id() : ObjectID();
	plan.clear();
	step = 0;
	needs_plan = true;
	retry_timer = 0.0;
	if (p_goal) {
		p_goal->enter();
	}
	emit_signal(SNAME("goal_changed"), p_goal);
	if (_debug_active()) {
		_debug_send_goal();
		_debug_send_plan();
		_debug_send_step();
	}
}

void BlaziumGoapAgent::tick(double p_delta) {
	if (retry_timer > 0.0) {
		retry_timer -= p_delta;
	}

	// 1. Which goal is the most important one that is not yet true?
	BlaziumGoapGoal *wanted = _pick_goal();
	BlaziumGoapGoal *goal = get_current_goal();
	if (goal != nullptr && wanted != goal) {
		// The old goal ended: it became true, was switched off, or something more important appeared.
		const bool achieved = BlaziumGoapWorldState::all_satisfied(world_state->get_state_dictionary(), goal->get_desired_state());
		if (achieved) {
			goal->on_goal_achieved();
		}
	}
	if (wanted != goal) {
		_set_goal(wanted);
		goal = wanted;
	}
	if (goal == nullptr) {
		return;
	}
	goal->perform(p_delta);

	// 2. Plan if there is no plan.
	if (needs_plan || plan.is_empty()) {
		if (retry_timer > 0.0) {
			return;
		}
		TypedArray<BlaziumGoapAction> found = planner->get_plan(goal, world_state->get_state_dictionary());
		if (found.is_empty()) {
			retry_timer = RETRY_INTERVAL;
			needs_plan = true;
			goal->on_goal_failed();
			return;
		}
		_set_plan(found);
	}

	// 3. Work on the current step.
	BlaziumGoapAction *action = Object::cast_to<BlaziumGoapAction>(step < plan.size() ? plan[step].operator Object *() : nullptr);
	if (action == nullptr || !action->is_enabled() || !action->is_valid()) {
		// The plan no longer holds (a node was freed, switched off or became invalid).
		_leave_action();
		plan.clear();
		needs_plan = true; // plan again at once; if that fails the retry wait starts
		goal->on_goal_failed();
		return;
	}
	if (!action_entered) {
		current_action_id = action->get_instance_id();
		action_entered = true;
		action->enter();
		emit_signal(SNAME("action_changed"), action);
		if (_debug_active()) {
			_debug_send_step();
			_debug_send("action", { String(action->get_name()) });
		}
	}
	if (action->perform(p_delta)) {
		action->apply_effects();
		_leave_action();
		step++;
		if (_debug_active()) {
			_debug_send_step();
		}
		if (step >= plan.size()) {
			plan.clear();
			step = 0;
			needs_plan = true; // if the goal is still not true after the plan, plan again
		}
	}
}

void BlaziumGoapAgent::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_PROCESS: {
			if (initialized && !Engine::get_singleton()->is_editor_hint()) {
				tick(get_process_delta_time());
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (initialized) {
				_leave_action();
				BlaziumGoapGoal *goal = get_current_goal();
				if (goal) {
					goal->exit();
				}
				current_goal_id = ObjectID();
			}
		} break;
	}
}

void BlaziumGoapAgent::set_debug_enabled(bool p_enabled) {
	debug_enabled = p_enabled;
	if (p_enabled && initialized && _debug_active()) {
		_debug_send_registry();
		_debug_send_goal();
		_debug_send_plan();
		_debug_send_step();
		_debug_send_state();
	}
}

void BlaziumGoapAgent::debug_select() {
	if (_debug_active()) {
		_debug_send("select", Array());
	}
}

bool BlaziumGoapAgent::_debug_active() const {
#ifdef DEBUG_ENABLED
	return debug_enabled && EngineDebugger::is_active() && is_inside_tree();
#else
	return false; // the debugger does not exist in release builds
#endif
}

void BlaziumGoapAgent::_debug_send(const String &p_what, const Array &p_data) const {
#ifdef DEBUG_ENABLED
	Array message;
	message.push_back(String(get_path())); // the first entry is always this agent's id
	message.append_array(p_data);
	EngineDebugger::get_singleton()->send_message(debug_prefix + ":" + p_what, message);
#else
	(void)p_what;
	(void)p_data;
#endif
}

void BlaziumGoapAgent::_debug_send_registry() const {
	Array goal_list;
	for (const ObjectID &id : goals) {
		BlaziumGoapGoal *goal = _goal_from_id(id);
		if (goal) {
			Dictionary entry;
			entry["name"] = String(goal->get_name());
			entry["priority"] = goal->get_priority();
			goal_list.push_back(entry);
		}
	}
	Array action_list;
	for (const ObjectID &id : action_ids) {
		BlaziumGoapAction *action = _action_from_id(id);
		if (action) {
			Dictionary entry;
			entry["name"] = String(action->get_name());
			entry["cost"] = action->get_base_cost();
			action_list.push_back(entry);
		}
	}
	_debug_send("registry", { goal_list, action_list });
}

void BlaziumGoapAgent::_debug_send_goal() const {
	BlaziumGoapGoal *goal = get_current_goal();
	if (goal) {
		_debug_send("goal", { String(goal->get_name()), goal->get_priority(), goal->get_desired_state() });
	} else {
		_debug_send("goal", { String(), 0, Dictionary() });
	}
}

void BlaziumGoapAgent::_debug_send_plan() const {
	Array names;
	for (int i = 0; i < plan.size(); i++) {
		BlaziumGoapAction *action = Object::cast_to<BlaziumGoapAction>(plan[i].operator Object *());
		if (action) {
			Dictionary entry;
			entry["name"] = String(action->get_name());
			names.push_back(entry);
		}
	}
	_debug_send("plan", { names });
}

void BlaziumGoapAgent::_debug_send_step() const {
	_debug_send("step", { step, plan.size() });
}

void BlaziumGoapAgent::_debug_send_state() const {
	_debug_send("world_state", { world_state->get_state_dictionary() });
}

void BlaziumGoapAgent::_on_state_updated() {
	if (_debug_active()) {
		_debug_send_state();
	}
}

void BlaziumGoapAgent::_bind_methods() {
	ClassDB::bind_method(D_METHOD("init", "actor"), &BlaziumGoapAgent::init);
	ClassDB::bind_method(D_METHOD("get_world_state"), &BlaziumGoapAgent::get_world_state);
	ClassDB::bind_method(D_METHOD("get_current_action"), &BlaziumGoapAgent::get_current_action);
	ClassDB::bind_method(D_METHOD("get_current_goal"), &BlaziumGoapAgent::get_current_goal);
	ClassDB::bind_method(D_METHOD("get_current_plan"), &BlaziumGoapAgent::get_current_plan);
	ClassDB::bind_method(D_METHOD("debug_select"), &BlaziumGoapAgent::debug_select);

	ClassDB::bind_method(D_METHOD("set_goals_path", "path"), &BlaziumGoapAgent::set_goals_path);
	ClassDB::bind_method(D_METHOD("get_goals_path"), &BlaziumGoapAgent::get_goals_path);
	ClassDB::bind_method(D_METHOD("set_actions_path", "path"), &BlaziumGoapAgent::set_actions_path);
	ClassDB::bind_method(D_METHOD("get_actions_path"), &BlaziumGoapAgent::get_actions_path);
	ClassDB::bind_method(D_METHOD("set_debug_enabled", "enabled"), &BlaziumGoapAgent::set_debug_enabled);
	ClassDB::bind_method(D_METHOD("is_debug_enabled"), &BlaziumGoapAgent::is_debug_enabled);
	ClassDB::bind_method(D_METHOD("set_debug_prefix", "prefix"), &BlaziumGoapAgent::set_debug_prefix);
	ClassDB::bind_method(D_METHOD("get_debug_prefix"), &BlaziumGoapAgent::get_debug_prefix);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "goals_node", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_goals_path", "get_goals_path");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "actions_node", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_actions_path", "get_actions_path");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "current_goal", PROPERTY_HINT_NODE_TYPE, "BlaziumGoapGoal", PROPERTY_USAGE_NONE), "", "get_current_goal");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "current_plan", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_current_plan");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "debug_enabled"), "set_debug_enabled", "is_debug_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "debug_prefix"), "set_debug_prefix", "get_debug_prefix");

	ADD_SIGNAL(MethodInfo("plan_changed", PropertyInfo(Variant::ARRAY, "plan")));
	ADD_SIGNAL(MethodInfo("goal_changed", PropertyInfo(Variant::OBJECT, "goal", PROPERTY_HINT_RESOURCE_TYPE, "BlaziumGoapGoal")));
	ADD_SIGNAL(MethodInfo("action_changed", PropertyInfo(Variant::OBJECT, "action", PROPERTY_HINT_RESOURCE_TYPE, "BlaziumGoapAction")));
}
