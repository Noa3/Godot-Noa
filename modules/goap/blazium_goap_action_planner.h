/**************************************************************************/
/*  blazium_goap_action_planner.h                                         */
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
#include "blazium_goap_goal.h"

#include "core/object/ref_counted.h"
#include "core/variant/typed_array.h"

// Finds the cheapest list of actions that turns a set of facts into a goal's desired state.
// The search runs backwards from the goal: what is still missing, and which action would deliver it.
class BlaziumGoapActionPlanner : public RefCounted {
	GDCLASS(BlaziumGoapActionPlanner, RefCounted);

	Vector<ObjectID> actions; // ids, so an action that was freed meanwhile is skipped

	// Safety limits so a hopeless search ends.
	static constexpr int MAX_EXPANSIONS = 5000;
	static constexpr int MAX_NODES = 20000; // memory bound: every node holds a copy of the open needs
	static constexpr int MAX_PLAN_LENGTH = 64;

protected:
	static void _bind_methods();

public:
	void set_actions(const TypedArray<BlaziumGoapAction> &p_actions);
	// Actions in the order they are to be performed. Empty when the goal needs no action or cannot be reached.
	TypedArray<BlaziumGoapAction> get_plan(BlaziumGoapGoal *p_goal, const Dictionary &p_blackboard = Dictionary());
};
