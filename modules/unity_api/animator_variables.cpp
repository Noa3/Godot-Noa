/**************************************************************************/
/*  animator_variables.cpp                                                */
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

#include "animator_variables.h"

#include "core/object/class_db.h"
#include "scene/animation/animation_node_state_machine.h"
#include "scene/animation/animation_tree.h"

String AnimatorVariables::sanitize(const String &p_name) {
	String out;
	for (int i = 0; i < p_name.length(); i++) {
		const char32_t c = p_name[i];
		const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (i > 0 && c >= '0' && c <= '9');
		out += ok ? String::chr(c) : String("_");
	}
	return out.is_empty() ? String("_") : out;
}

bool AnimatorVariables::_set(const StringName &p_name, const Variant &p_value) {
	const String name = String(p_name);
	if (name.contains("/")) {
		return false;
	}
	values[name] = p_value;
	return true;
}

bool AnimatorVariables::_get(const StringName &p_name, Variant &r_ret) const {
	const String name = String(p_name);
	if (!values.has(name)) {
		return false;
	}
	r_ret = values[name];
	return true;
}

void AnimatorVariables::_get_property_list(List<PropertyInfo> *p_list) const {
	for (const Variant &k : values.get_key_list()) {
		p_list->push_back(PropertyInfo(values[k].get_type(), String(k), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
	}
}

void AnimatorVariables::set_value(const String &p_name, const Variant &p_value) {
	values[sanitize(p_name)] = p_value;
}

Variant AnimatorVariables::get_value(const String &p_name) const {
	const String name = sanitize(p_name);
	return values.has(name) ? values[name] : Variant();
}

bool AnimatorVariables::has_value(const String &p_name) const {
	return values.has(sanitize(p_name));
}

PackedStringArray AnimatorVariables::get_names() const {
	PackedStringArray names;
	for (const Variant &k : values.get_key_list()) {
		names.push_back(String(k));
	}
	return names;
}

String AnimatorVariables::_current_state() const {
	AnimationTree *tree = Object::cast_to<AnimationTree>(get_node_or_null(tree_path));
	if (!tree) {
		return String();
	}
	Ref<AnimationNodeStateMachinePlayback> playback = tree->get("parameters/playback");
	return playback.is_valid() ? String(playback->get_current_node()) : String();
}

void AnimatorVariables::set_trigger(const String &p_name) {
	const String name = sanitize(p_name);
	values[name] = true;
	pending.insert(name);
	last_state = _current_state();
	if (is_inside_tree()) {
		set_process(true);
	}
}

void AnimatorVariables::reset_trigger(const String &p_name) {
	const String name = sanitize(p_name);
	values[name] = false;
	pending.erase(name);
}

void AnimatorVariables::add_transition_info(const String &p_from, const String &p_to, const PackedStringArray &p_triggers) {
	Edge e;
	e.from = p_from;
	e.to = p_to;
	for (const String &t : p_triggers) {
		e.triggers.insert(sanitize(t));
	}
	edges.push_back(e);
}

// True if the state machine can get from p_from to p_to by a path that takes a transition using the trigger.
// (One tree update can take several transitions in a row, so the intermediate states are never seen.)
bool AnimatorVariables::_consumed(const String &p_trigger, const String &p_from, const String &p_to) const {
	// Search over (state, trigger already used on the way).
	HashSet<String> seen;
	Vector<Pair<String, bool>> stack;
	stack.push_back(Pair<String, bool>(p_from.is_empty() ? String("Start") : p_from, false));
	while (!stack.is_empty()) {
		Pair<String, bool> cur = stack[stack.size() - 1];
		stack.resize(stack.size() - 1);
		if (cur.first == p_to && cur.second) {
			return true;
		}
		const String key = cur.first + (cur.second ? "|1" : "|0");
		if (seen.has(key)) {
			continue;
		}
		seen.insert(key);
		for (const Edge &e : edges) {
			if (e.from == cur.first) {
				stack.push_back(Pair<String, bool>(e.to, cur.second || e.triggers.has(p_trigger)));
			}
		}
	}
	return false;
}

void AnimatorVariables::_notification(int p_what) {
	if (p_what != NOTIFICATION_PROCESS) {
		return;
	}
	const String state = _current_state();
	if (state == last_state) {
		return;
	}
	const String from = last_state.is_empty() ? String("Start") : last_state;
	last_state = state;
	Vector<String> done;
	for (const String &n : pending) {
		if (edges.is_empty() || _consumed(n, from, state)) {
			done.push_back(n);
		}
	}
	for (const String &n : done) {
		values[n] = false;
		pending.erase(n);
	}
	if (pending.is_empty()) {
		set_process(false);
	}
}

void AnimatorVariables::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_value", "name", "value"), &AnimatorVariables::set_value);
	ClassDB::bind_method(D_METHOD("get_value", "name"), &AnimatorVariables::get_value);
	ClassDB::bind_method(D_METHOD("has_value", "name"), &AnimatorVariables::has_value);
	ClassDB::bind_method(D_METHOD("get_names"), &AnimatorVariables::get_names);
	ClassDB::bind_method(D_METHOD("set_trigger", "name"), &AnimatorVariables::set_trigger);
	ClassDB::bind_method(D_METHOD("reset_trigger", "name"), &AnimatorVariables::reset_trigger);
	ClassDB::bind_method(D_METHOD("add_transition_info", "from", "to", "triggers"), &AnimatorVariables::add_transition_info);
	ClassDB::bind_method(D_METHOD("set_tree_path", "path"), &AnimatorVariables::set_tree_path);
	ClassDB::bind_method(D_METHOD("get_tree_path"), &AnimatorVariables::get_tree_path);
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "tree_path", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), "set_tree_path", "get_tree_path");
}
