/**************************************************************************/
/*  test_goap.h                                                           */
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

#include "core/object/callable_mp.h"
#include "tests/test_macros.h"

#include "modules/gdscript/gdscript.h"
#include "modules/goap/blazium_goap_action.h"
#include "modules/goap/blazium_goap_action_planner.h"
#include "modules/goap/blazium_goap_agent.h"
#include "modules/goap/blazium_goap_goal.h"
#include "modules/goap/blazium_goap_world_state.h"

namespace TestGoap {

static BlaziumGoapAction *make_action(const String &p_name, const Dictionary &p_pre, const Dictionary &p_effects, int p_cost = 1) {
	BlaziumGoapAction *a = memnew(BlaziumGoapAction);
	a->set_name(p_name);
	a->set_preconditions(p_pre);
	a->set_effects(p_effects);
	a->set_base_cost(p_cost);
	return a;
}

static BlaziumGoapGoal *make_goal(const String &p_name, const Dictionary &p_wanted, int p_priority = 0) {
	BlaziumGoapGoal *g = memnew(BlaziumGoapGoal);
	g->set_name(p_name);
	g->set_desired_state(p_wanted);
	g->set_base_priority(p_priority);
	return g;
}

static Dictionary dict(const String &p_key, const Variant &p_value) {
	Dictionary d;
	d[p_key] = p_value;
	return d;
}

static Dictionary dict2(const String &p_k1, const Variant &p_v1, const String &p_k2, const Variant &p_v2) {
	Dictionary d = dict(p_k1, p_v1);
	d[p_k2] = p_v2;
	return d;
}

static String names(const TypedArray<BlaziumGoapAction> &p_plan) {
	Vector<String> out;
	for (int i = 0; i < p_plan.size(); i++) {
		out.push_back(String(Object::cast_to<BlaziumGoapAction>(p_plan[i].operator Object *())->get_name()));
	}
	return String(",").join(out);
}

// Owns nodes made in a test and frees them at the end.
struct Garbage {
	Vector<Node *> nodes;
	template <typename T>
	T *add(T *p_node) {
		nodes.push_back(p_node);
		return p_node;
	}
	~Garbage() {
		for (Node *n : nodes) {
			memdelete(n);
		}
	}
};

static TypedArray<BlaziumGoapAction> plan_for(const Vector<BlaziumGoapAction *> &p_actions, BlaziumGoapGoal *p_goal, const Dictionary &p_state = Dictionary()) {
	TypedArray<BlaziumGoapAction> list;
	for (BlaziumGoapAction *a : p_actions) {
		list.push_back(a);
	}
	Ref<BlaziumGoapActionPlanner> planner;
	planner.instantiate();
	planner->set_actions(list);
	return planner->get_plan(p_goal, p_state);
}

// ---- world state ----

TEST_CASE("[GOAP][WorldState] values can be set, read, erased and cleared") {
	Ref<BlaziumGoapWorldState> ws;
	ws.instantiate();
	CHECK(ws->get_state("hp").get_type() == Variant::NIL);
	CHECK(int(ws->get_state("hp", 7)) == 7);
	ws->set_state("hp", 10);
	CHECK(int(ws->get_state("hp")) == 10);
	ws->set_state("armed", true);
	CHECK(ws->get_elements().size() == 2);
	ws->erase_state("hp");
	CHECK(int(ws->get_state("hp", -1)) == -1);
	ws->erase_state("never_there"); // harmless
	ws->clear_state();
	CHECK(ws->get_elements().size() == 0);
}

TEST_CASE("[GOAP][WorldState] elements list name and value") {
	Ref<BlaziumGoapWorldState> ws;
	ws.instantiate();
	ws->set_state("a", 1);
	ws->set_state("b", "x");
	Array elements = ws->get_elements();
	REQUIRE(elements.size() == 2);
	Dictionary first = elements[0];
	CHECK(String(first["name"]) == "a");
	CHECK(int(first["value"]) == 1);
	Dictionary second = elements[1];
	CHECK(String(second["name"]) == "b");
	CHECK(String(second["value"]) == "x");
}

TEST_CASE("[GOAP][WorldState] a signal fires only when something changed") {
	struct Counter : public Object {
		int count = 0;
		void bump() { count++; }
	};
	Counter counter;
	Ref<BlaziumGoapWorldState> ws;
	ws.instantiate();
	ws->connect("state_updated", callable_mp(&counter, &Counter::bump));
	ws->set_state("a", 1);
	CHECK(counter.count == 1);
	ws->set_state("a", 1); // same value
	CHECK(counter.count == 1);
	ws->set_state("a", 2);
	CHECK(counter.count == 2);
	ws->erase_state("missing");
	CHECK(counter.count == 2);
	ws->erase_state("a");
	CHECK(counter.count == 3);
	ws->clear_state(); // already empty
	CHECK(counter.count == 3);
}

TEST_CASE("[GOAP][WorldState] state property is a copy") {
	Ref<BlaziumGoapWorldState> ws;
	ws.instantiate();
	Dictionary source = dict("x", 1);
	ws->set_state_dictionary(source);
	source["x"] = 2;
	CHECK(int(ws->get_state("x")) == 1);
}

TEST_CASE("[GOAP][WorldState] is_satisfied compares numbers by value and the rest by type") {
	CHECK(BlaziumGoapWorldState::is_satisfied(5, 5));
	CHECK(BlaziumGoapWorldState::is_satisfied(5, 5.0));
	CHECK(BlaziumGoapWorldState::is_satisfied(5.0, 5));
	CHECK_FALSE(BlaziumGoapWorldState::is_satisfied(5, 6));
	CHECK(BlaziumGoapWorldState::is_satisfied(true, true));
	CHECK_FALSE(BlaziumGoapWorldState::is_satisfied(true, false));
	CHECK_FALSE(BlaziumGoapWorldState::is_satisfied(1, true)); // a number is not a bool
	CHECK_FALSE(BlaziumGoapWorldState::is_satisfied(true, 1));
	CHECK_FALSE(BlaziumGoapWorldState::is_satisfied("1", 1));
	CHECK(BlaziumGoapWorldState::is_satisfied("a", "a"));
	CHECK(BlaziumGoapWorldState::is_satisfied(Variant(), Variant())); // a missing fact is null
	CHECK_FALSE(BlaziumGoapWorldState::is_satisfied(Variant(), 0));
	CHECK_FALSE(BlaziumGoapWorldState::is_satisfied(Variant(), false));
	CHECK(BlaziumGoapWorldState::is_satisfied(Vector2(1, 2), Vector2(1, 2)));
}

// ---- planner ----

TEST_CASE("[GOAP][Planner] a goal that is already true needs no actions") {
	Garbage g;
	BlaziumGoapAction *a = g.add(make_action("A", Dictionary(), dict("x", true)));
	BlaziumGoapGoal *goal = g.add(make_goal("G", dict("x", true)));
	CHECK(plan_for({ a }, goal, dict("x", true)).size() == 0);
	BlaziumGoapGoal *empty = g.add(make_goal("Empty", Dictionary()));
	CHECK(plan_for({ a }, empty).size() == 0);
}

TEST_CASE("[GOAP][Planner] steps come out in the order they run") {
	Garbage g;
	BlaziumGoapAction *build = g.add(make_action("Build", dict("wood", true), dict("fire", true)));
	BlaziumGoapAction *chop = g.add(make_action("Chop", dict("axe", true), dict("wood", true)));
	BlaziumGoapAction *axe = g.add(make_action("GetAxe", Dictionary(), dict("axe", true)));
	BlaziumGoapGoal *goal = g.add(make_goal("Fire", dict("fire", true)));
	CHECK(names(plan_for({ build, chop, axe }, goal)) == "GetAxe,Chop,Build");
	CHECK(names(plan_for({ axe, chop, build }, goal)) == "GetAxe,Chop,Build");
	// Facts that already hold shorten the plan.
	CHECK(names(plan_for({ build, chop, axe }, goal, dict("axe", true))) == "Chop,Build");
	CHECK(names(plan_for({ build, chop, axe }, goal, dict("wood", true))) == "Build");
}

TEST_CASE("[GOAP][Planner] the cheapest total wins, not the shortest") {
	Garbage g;
	BlaziumGoapAction *direct = g.add(make_action("Direct", Dictionary(), dict("goal", true), 10));
	BlaziumGoapAction *step1 = g.add(make_action("Step1", Dictionary(), dict("mid", true), 2));
	BlaziumGoapAction *step2 = g.add(make_action("Step2", dict("mid", true), dict("goal", true), 3));
	BlaziumGoapGoal *goal = g.add(make_goal("G", dict("goal", true)));
	CHECK(names(plan_for({ direct, step1, step2 }, goal)) == "Step1,Step2");
	direct->set_base_cost(4);
	CHECK(names(plan_for({ direct, step1, step2 }, goal)) == "Direct");
}

TEST_CASE("[GOAP][Planner] an action with several effects can serve several needs") {
	Garbage g;
	BlaziumGoapAction *both = g.add(make_action("Both", Dictionary(), dict2("a", true, "b", true), 5));
	CHECK(plan_for({ both }, g.add(make_goal("AB", dict2("a", true, "b", true)))).size() == 1);
	BlaziumGoapAction *only_a = g.add(make_action("A", Dictionary(), dict("a", true), 2));
	BlaziumGoapAction *only_b = g.add(make_action("B", Dictionary(), dict("b", true), 2));
	BlaziumGoapGoal *goal = g.add(make_goal("G", dict2("a", true, "b", true)));
	both->set_base_cost(3); // cheaper than A and B together (4)
	CHECK(names(plan_for({ both, only_a, only_b }, goal)) == "Both");
	both->set_base_cost(9);
	CHECK(plan_for({ both, only_a, only_b }, goal).size() == 2);
}

TEST_CASE("[GOAP][Planner] no way means an empty plan") {
	Garbage g;
	BlaziumGoapAction *a = g.add(make_action("A", dict("never", true), dict("x", true)));
	BlaziumGoapGoal *goal = g.add(make_goal("G", dict("x", true)));
	CHECK(plan_for({ a }, goal).size() == 0);
	CHECK(plan_for({}, goal).size() == 0);
}

TEST_CASE("[GOAP][Planner] circular needs end") {
	Garbage g;
	BlaziumGoapAction *a = g.add(make_action("A", dict("b", true), dict("a", true)));
	BlaziumGoapAction *b = g.add(make_action("B", dict("a", true), dict("b", true)));
	BlaziumGoapGoal *goal = g.add(make_goal("G", dict("a", true)));
	CHECK(plan_for({ a, b }, goal).size() == 0);
}

TEST_CASE("[GOAP][Planner] disabled actions are not used") {
	Garbage g;
	BlaziumGoapAction *a = g.add(make_action("A", Dictionary(), dict("x", true)));
	BlaziumGoapGoal *goal = g.add(make_goal("G", dict("x", true)));
	a->set_enabled(false);
	CHECK(plan_for({ a }, goal).size() == 0);
	a->set_enabled(true);
	CHECK(plan_for({ a }, goal).size() == 1);
}

TEST_CASE("[GOAP][Planner] an action that sets a needed fact to another value is not used") {
	Garbage g;
	BlaziumGoapAction *spoils = g.add(make_action("Spoils", dict("x", true), dict2("y", true, "z", false)));
	BlaziumGoapGoal *goal = g.add(make_goal("G", dict2("y", true, "z", true)));
	CHECK(plan_for({ spoils }, goal, dict("x", true)).size() == 0);
}

TEST_CASE("[GOAP][Planner] numbers match across int and float, other types do not") {
	Garbage g;
	BlaziumGoapAction *a = g.add(make_action("A", Dictionary(), dict("n", 5)));
	BlaziumGoapGoal *float_goal = g.add(make_goal("F", dict("n", 5.0)));
	CHECK(plan_for({ a }, float_goal).size() == 1);
	CHECK(plan_for({ a }, float_goal, dict("n", 5)).size() == 0);
	BlaziumGoapGoal *bool_goal = g.add(make_goal("B", dict("n", true)));
	CHECK(plan_for({ a }, bool_goal).size() == 0);
}

TEST_CASE("[GOAP][Planner] bad input does not crash") {
	Garbage g;
	Ref<BlaziumGoapActionPlanner> planner;
	planner.instantiate();
	TypedArray<BlaziumGoapAction> list;
	list.push_back(Variant()); // null entry
	ERR_PRINT_OFF;
	list.push_back(g.add(memnew(Node))); // not an action: the typed array refuses it
	ERR_PRINT_ON;
	BlaziumGoapAction *a = g.add(make_action("A", Dictionary(), dict("x", true)));
	list.push_back(a);
	planner->set_actions(list);
	BlaziumGoapGoal *goal = g.add(make_goal("G", dict("x", true)));
	CHECK(planner->get_plan(goal).size() == 1);
	ERR_PRINT_OFF;
	CHECK(planner->get_plan(nullptr).size() == 0);
	ERR_PRINT_ON;
}

TEST_CASE("[GOAP][Planner] an action freed after set_actions is skipped") {
	Garbage g;
	Ref<BlaziumGoapActionPlanner> planner;
	planner.instantiate();
	BlaziumGoapAction *keep = g.add(make_action("Keep", Dictionary(), dict("x", true), 5));
	BlaziumGoapAction *gone = memnew(BlaziumGoapAction);
	gone->set_name("Gone");
	gone->set_effects(dict("x", true));
	gone->set_base_cost(1);
	TypedArray<BlaziumGoapAction> list;
	list.push_back(keep);
	list.push_back(gone);
	planner->set_actions(list);
	memdelete(gone);
	BlaziumGoapGoal *goal = g.add(make_goal("G", dict("x", true)));
	CHECK(names(planner->get_plan(goal)) == "Keep");
}

TEST_CASE("[GOAP][Planner] a long chain and many actions stay fast") {
	Garbage g;
	Vector<BlaziumGoapAction *> actions;
	const int n = 40;
	for (int i = 0; i < n; i++) {
		Dictionary pre;
		if (i > 0) {
			pre = dict("s" + itos(i - 1), true);
		}
		actions.push_back(g.add(make_action("Step" + itos(i), pre, dict("s" + itos(i), true))));
	}
	// Unhelpful actions around it.
	for (int i = 0; i < 200; i++) {
		actions.push_back(g.add(make_action("Noise" + itos(i), dict("q" + itos(i), true), dict("r" + itos(i), true))));
	}
	BlaziumGoapGoal *goal = g.add(make_goal("G", dict("s" + itos(n - 1), true)));
	const uint64_t start = OS::get_singleton()->get_ticks_msec();
	TypedArray<BlaziumGoapAction> plan = plan_for(actions, goal);
	const uint64_t took = OS::get_singleton()->get_ticks_msec() - start;
	REQUIRE(plan.size() == n);
	CHECK(String(Object::cast_to<BlaziumGoapAction>(plan[0].operator Object *())->get_name()) == "Step0");
	CHECK(String(Object::cast_to<BlaziumGoapAction>(plan[n - 1].operator Object *())->get_name()) == "Step39");
	CHECK(took < 2000);
}

TEST_CASE("[GOAP][Planner] a search that explodes ends without a plan") {
	Garbage g;
	Vector<BlaziumGoapAction *> actions;
	// Many independent needs, each reachable, but the plan would be longer than the limit.
	Dictionary wanted;
	for (int i = 0; i < 80; i++) {
		actions.push_back(g.add(make_action("A" + itos(i), Dictionary(), dict("k" + itos(i), true))));
		wanted["k" + itos(i)] = true;
	}
	BlaziumGoapGoal *goal = g.add(make_goal("G", wanted));
	CHECK(plan_for(actions, goal).size() == 0);
}

// ---- virtual methods through a script ----

static Node *scripted(const String &p_base, const String &p_body) {
	// The test runner starts GDScript before the module classes exist, so it does not know them yet.
	if (!GDScriptLanguage::get_singleton()->has_any_global_constant(p_base)) {
		GDScriptLanguage::get_singleton()->init(); // repeating it adds the classes registered since and replaces the rest by the same values
	}
	Ref<GDScript> script;
	script.instantiate();
	script->set_source_code("extends " + p_base + "\n" + p_body);
	script->reload();
	Object *obj = ClassDB::instantiate(p_base);
	obj->set_script(script);
	return Object::cast_to<Node>(obj);
}

TEST_CASE("[GOAP][Script] a script can change cost, validity and priority") {
	Garbage g;
	BlaziumGoapAction *dear = Object::cast_to<BlaziumGoapAction>(scripted("BlaziumGoapAction", "func _get_cost(blackboard):\n\treturn 50 if blackboard.get('rain', false) else 1\n"));
	g.add(dear);
	dear->set_name("Walk");
	dear->set_effects(dict("there", true));
	BlaziumGoapAction *ride = g.add(make_action("Ride", Dictionary(), dict("there", true), 10));
	BlaziumGoapGoal *goal = g.add(make_goal("G", dict("there", true)));
	CHECK(names(plan_for({ dear, ride }, goal)) == "Walk");
	CHECK(names(plan_for({ dear, ride }, goal, dict("rain", true))) == "Ride");

	BlaziumGoapAction *broken = Object::cast_to<BlaziumGoapAction>(scripted("BlaziumGoapAction", "func _is_valid():\n\treturn false\n"));
	g.add(broken);
	broken->set_effects(dict("there", true));
	broken->set_base_cost(0);
	CHECK(names(plan_for({ broken, ride }, goal)) == "Ride");

	BlaziumGoapGoal *urgent = Object::cast_to<BlaziumGoapGoal>(scripted("BlaziumGoapGoal", "func _get_priority():\n\treturn 99\nfunc _is_valid():\n\treturn false\n"));
	g.add(urgent);
	urgent->set_base_priority(1);
	CHECK(urgent->get_priority() == 99);
	CHECK_FALSE(urgent->is_valid());
	BlaziumGoapGoal *plain = g.add(make_goal("Plain", Dictionary(), 4));
	CHECK(plain->get_priority() == 4);
	CHECK(plain->is_valid());
	plain->set_default_valid_state(false);
	CHECK_FALSE(plain->is_valid());
}

// ---- agent ----

struct Setup {
	Garbage garbage;
	Node *actor = nullptr;
	BlaziumGoapAgent *agent = nullptr;
	Node *goals = nullptr;
	Node *actions = nullptr;

	Setup() {
		actor = garbage.add(memnew(Node));
		agent = memnew(BlaziumGoapAgent);
		actor->add_child(agent);
		goals = memnew(Node);
		goals->set_name("Goals");
		agent->add_child(goals);
		actions = memnew(Node);
		actions->set_name("Actions");
		agent->add_child(actions);
		agent->set_goals_path(NodePath("Goals"));
		agent->set_actions_path(NodePath("Actions"));
	}
	BlaziumGoapAction *add_action(BlaziumGoapAction *p_action) {
		actions->add_child(p_action);
		return p_action;
	}
	BlaziumGoapGoal *add_goal(BlaziumGoapGoal *p_goal) {
		goals->add_child(p_goal);
		return p_goal;
	}
	void run(int p_ticks, double p_delta = 0.1) {
		for (int i = 0; i < p_ticks; i++) {
			agent->tick(p_delta);
		}
	}
};

struct Recorder : public Object {
	Vector<String> log;
	void on_goal(Object *p_goal) { log.push_back("goal:" + (p_goal ? String(Object::cast_to<Node>(p_goal)->get_name()) : String("none"))); }
	void on_action(Object *p_action) { log.push_back("action:" + String(Object::cast_to<Node>(p_action)->get_name())); }
	void on_plan(const Array &p_plan) { log.push_back("plan:" + itos(p_plan.size())); }
};

TEST_CASE("[GOAP][Agent] runs a plan to the end and applies the effects") {
	Setup s;
	s.add_action(make_action("GetAxe", Dictionary(), dict("axe", true)));
	s.add_action(make_action("Chop", dict("axe", true), dict("wood", true)));
	s.add_action(make_action("Build", dict("wood", true), dict("fire", true)));
	s.add_goal(make_goal("Warm", dict("fire", true)));
	Recorder rec;
	s.agent->connect("goal_changed", callable_mp(&rec, &Recorder::on_goal));
	s.agent->connect("action_changed", callable_mp(&rec, &Recorder::on_action));
	s.agent->connect("plan_changed", callable_mp(&rec, &Recorder::on_plan));

	s.agent->init(s.actor);
	CHECK(s.agent->get_current_goal() == nullptr);
	s.run(10);
	Ref<BlaziumGoapWorldState> ws = s.agent->get_world_state();
	CHECK(bool(ws->get_state("fire", false)));
	CHECK(bool(ws->get_state("wood", false)));
	CHECK(bool(ws->get_state("axe", false)));
	CHECK(rec.log.size() >= 5);
	CHECK(rec.log[0] == "goal:Warm");
	CHECK(rec.log[1] == "plan:3");
	CHECK(rec.log[2] == "action:GetAxe");
	CHECK(rec.log[3] == "action:Chop");
	CHECK(rec.log[4] == "action:Build");
	// Done: the goal is true, so the agent idles with no goal.
	CHECK(s.agent->get_current_goal() == nullptr);
	CHECK(s.agent->get_current_plan().size() == 0);
	CHECK(rec.log[rec.log.size() - 1] == "goal:none");
}

TEST_CASE("[GOAP][Agent] the goal with the highest priority that is still untrue goes first") {
	Setup s;
	s.add_action(make_action("Eat", Dictionary(), dict("fed", true)));
	s.add_action(make_action("Sleep", Dictionary(), dict("rested", true)));
	BlaziumGoapGoal *hungry = s.add_goal(make_goal("Hungry", dict("fed", true), 5));
	BlaziumGoapGoal *tired = s.add_goal(make_goal("Tired", dict("rested", true), 9));
	s.agent->init(s.actor);
	s.agent->tick(0.1);
	CHECK(s.agent->get_current_goal() == tired);
	CHECK(bool(s.agent->get_world_state()->get_state("rested", false)));
	CHECK_FALSE(bool(s.agent->get_world_state()->get_state("fed", false)));
	s.agent->tick(0.1);
	CHECK(s.agent->get_current_goal() == hungry);
	CHECK(bool(s.agent->get_world_state()->get_state("fed", false)));
	s.agent->tick(0.1);
	CHECK(s.agent->get_current_goal() == nullptr);

	// A disabled goal is never chosen, an invalid one neither.
	s.agent->get_world_state()->clear_state();
	tired->set_enabled(false);
	s.agent->tick(0.1);
	CHECK(s.agent->get_current_goal() == hungry);
	hungry->set_default_valid_state(false);
	s.agent->tick(0.1);
	CHECK(s.agent->get_current_goal() == nullptr);
}

TEST_CASE("[GOAP][Agent] a more important goal interrupts the current one") {
	Setup s;
	s.add_action(make_action("Eat", Dictionary(), dict("fed", true)));
	s.add_action(make_action("Flee", Dictionary(), dict("safe", true)));
	BlaziumGoapGoal *hungry = s.add_goal(make_goal("Hungry", dict("fed", true), 5));
	BlaziumGoapGoal *safe = s.add_goal(make_goal("Safe", dict("safe", true), 1));
	s.agent->init(s.actor);
	s.agent->tick(0.1);
	CHECK(s.agent->get_current_goal() == hungry);
	hungry->set_base_priority(0);
	safe->set_base_priority(8);
	s.agent->tick(0.1);
	CHECK(s.agent->get_current_goal() == safe);
}

TEST_CASE("[GOAP][Agent] a goal nobody can reach is retried, not spun on") {
	Setup s;
	s.add_action(make_action("Needs", dict("key", true), dict("door", true)));
	BlaziumGoapGoal *open_door = s.add_goal(make_goal("Open", dict("door", true)));
	s.agent->init(s.actor);
	s.run(3, 0.1);
	CHECK(s.agent->get_current_goal() == open_door);
	CHECK(s.agent->get_current_plan().size() == 0);
	// A new fact makes it reachable: add an action that provides the key.
	s.add_action(make_action("FindKey", Dictionary(), dict("key", true)));
	s.agent->init(s.actor); // rescan the children
	s.run(10, 0.1);
	CHECK(bool(s.agent->get_world_state()->get_state("door", false)));
}

TEST_CASE("[GOAP][Agent] facts changed from outside make it plan again") {
	Setup s;
	s.add_action(make_action("Chop", Dictionary(), dict("wood", true)));
	s.add_action(make_action("Build", dict("wood", true), dict("fire", true)));
	s.add_goal(make_goal("Warm", dict("fire", true)));
	s.agent->init(s.actor);
	s.agent->tick(0.1); // plan made, Chop done
	Ref<BlaziumGoapWorldState> ws = s.agent->get_world_state();
	CHECK(bool(ws->get_state("wood", false)));
	ws->set_state("fire", true); // someone else lit it
	s.agent->tick(0.1);
	CHECK(s.agent->get_current_goal() == nullptr);
}

TEST_CASE("[GOAP][Agent] an action that needs time keeps control until it says it is done") {
	Setup s;
	BlaziumGoapAction *slow = Object::cast_to<BlaziumGoapAction>(scripted("BlaziumGoapAction", "var t := 0.0\nfunc _perform(delta):\n\tt += delta\n\treturn t >= 0.35\n"));
	slow->set_name("Slow");
	slow->set_effects(dict("done", true));
	s.add_action(slow);
	s.add_goal(make_goal("Finish", dict("done", true)));
	s.agent->init(s.actor);
	s.agent->tick(0.1);
	CHECK(s.agent->get_current_action() == slow);
	s.agent->tick(0.1);
	s.agent->tick(0.1);
	CHECK_FALSE(bool(s.agent->get_world_state()->get_state("done", false)));
	s.agent->tick(0.1);
	CHECK(bool(s.agent->get_world_state()->get_state("done", false)));
	CHECK(s.agent->get_current_action() == nullptr);
}

TEST_CASE("[GOAP][Agent] a goal's script is told about enter, achieved and failed") {
	Setup s;
	BlaziumGoapGoal *goal = Object::cast_to<BlaziumGoapGoal>(scripted("BlaziumGoapGoal", "var log := []\nfunc _enter():\n\tlog.append('enter')\nfunc _exit():\n\tlog.append('exit')\nfunc _on_goal_achieved():\n\tlog.append('achieved')\nfunc _on_goal_failed():\n\tlog.append('failed')\n"));
	goal->set_name("Scripted");
	goal->set_desired_state(dict("x", true));
	s.add_goal(goal);
	s.add_action(make_action("Do", Dictionary(), dict("x", true)));
	s.agent->init(s.actor);
	s.run(4);
	Array log = goal->get("log");
	REQUIRE(log.size() == 3);
	CHECK(String(log[0]) == "enter");
	CHECK(String(log[1]) == "achieved");
	CHECK(String(log[2]) == "exit");
	CHECK_FALSE(goal->is_performing());

	// A goal with no way: failed is reported.
	BlaziumGoapGoal *hopeless = Object::cast_to<BlaziumGoapGoal>(scripted("BlaziumGoapGoal", "var failed := 0\nfunc _on_goal_failed():\n\tfailed += 1\n"));
	hopeless->set_desired_state(dict("moon", true));
	s.add_goal(hopeless);
	s.agent->init(s.actor);
	s.run(3);
	CHECK(int(hopeless->get("failed")) >= 1);
}

TEST_CASE("[GOAP][Agent] bad setup does not crash") {
	Setup s;
	// Nothing to do at all.
	s.agent->init(s.actor);
	s.run(3);
	CHECK(s.agent->get_current_goal() == nullptr);
	// Tick before init does nothing.
	BlaziumGoapAgent lone;
	lone.tick(0.1);
	// Wrong paths.
	Setup t;
	t.agent->set_goals_path(NodePath("Nope"));
	ERR_PRINT_OFF;
	t.agent->init(t.actor);
	t.agent->init(nullptr);
	ERR_PRINT_ON;
	t.run(2);
	// Goal with an empty desired state is true at once.
	Setup u;
	u.add_goal(make_goal("Nothing", Dictionary(), 3));
	u.agent->init(u.actor);
	u.run(2);
	CHECK(u.agent->get_current_goal() == nullptr);
}

TEST_CASE("[GOAP][Agent] a freed action in the middle of a plan makes it plan again") {
	Setup s;
	BlaziumGoapAction *first = s.add_action(make_action("First", Dictionary(), dict("a", true)));
	BlaziumGoapAction *second = s.add_action(make_action("Second", dict("a", true), dict("b", true)));
	s.add_action(make_action("Other", Dictionary(), dict("b", true), 20));
	s.add_goal(make_goal("G", dict("b", true)));
	s.agent->init(s.actor);
	s.agent->tick(0.1); // First done
	CHECK(first->get_parent() == s.actions);
	s.actions->remove_child(second);
	memdelete(second);
	s.run(6);
	CHECK(bool(s.agent->get_world_state()->get_state("b", false)));
}

} // namespace TestGoap
