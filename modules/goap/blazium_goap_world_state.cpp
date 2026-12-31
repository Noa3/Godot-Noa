/**************************************************************************/
/*  blazium_goap_world_state.cpp                                          */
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

#include "blazium_goap_world_state.h"

#include "core/object/class_db.h"

bool BlaziumGoapWorldState::is_satisfied(const Variant &p_blackboard_value, const Variant &p_desired_value) {
	const Variant::Type a = p_blackboard_value.get_type();
	const Variant::Type b = p_desired_value.get_type();
	const bool a_number = a == Variant::INT || a == Variant::FLOAT;
	const bool b_number = b == Variant::INT || b == Variant::FLOAT;
	if (a_number && b_number) {
		const double x = p_blackboard_value;
		const double y = p_desired_value;
		return x == y || Math::is_equal_approx(x, y);
	}
	if (a != b) {
		return false;
	}
	return p_blackboard_value == p_desired_value;
}

bool BlaziumGoapWorldState::all_satisfied(const Dictionary &p_blackboard, const Dictionary &p_wanted) {
	for (const Variant &key : p_wanted.keys()) {
		if (!is_satisfied(p_blackboard.get(key, Variant()), p_wanted[key])) {
			return false;
		}
	}
	return true;
}

Array BlaziumGoapWorldState::get_elements() const {
	Array out;
	for (const Variant &key : facts.keys()) {
		Dictionary entry;
		entry["name"] = key;
		entry["value"] = facts[key];
		out.push_back(entry);
	}
	return out;
}

Variant BlaziumGoapWorldState::get_state(const StringName &p_name, const Variant &p_default) const {
	return facts.get(p_name, p_default);
}

void BlaziumGoapWorldState::set_state(const StringName &p_name, const Variant &p_value) {
	if (facts.has(p_name) && facts[p_name].get_type() == p_value.get_type() && facts[p_name] == p_value) {
		return; // nothing changed
	}
	facts[p_name] = p_value;
	emit_signal(SNAME("state_updated"));
}

void BlaziumGoapWorldState::erase_state(const StringName &p_name) {
	if (facts.erase(p_name)) {
		emit_signal(SNAME("state_updated"));
	}
}

void BlaziumGoapWorldState::clear_state() {
	if (!facts.is_empty()) {
		facts.clear();
		emit_signal(SNAME("state_updated"));
	}
}

void BlaziumGoapWorldState::set_state_dictionary(const Dictionary &p_state) {
	facts = p_state.duplicate();
	emit_signal(SNAME("state_updated"));
}

void BlaziumGoapWorldState::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_elements"), &BlaziumGoapWorldState::get_elements);
	ClassDB::bind_method(D_METHOD("get_state", "state_name", "default"), &BlaziumGoapWorldState::get_state, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("set_state", "state_name", "value"), &BlaziumGoapWorldState::set_state);
	ClassDB::bind_method(D_METHOD("erase_state", "state_name"), &BlaziumGoapWorldState::erase_state);
	ClassDB::bind_method(D_METHOD("clear_state"), &BlaziumGoapWorldState::clear_state);
	ClassDB::bind_method(D_METHOD("set_state_dictionary", "state"), &BlaziumGoapWorldState::set_state_dictionary);
	ClassDB::bind_method(D_METHOD("get_state_dictionary"), &BlaziumGoapWorldState::get_state_dictionary);
	ClassDB::bind_static_method("BlaziumGoapWorldState", D_METHOD("is_satisfied", "blackboard_value", "desired_value"), &BlaziumGoapWorldState::is_satisfied);

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "state"), "set_state_dictionary", "get_state_dictionary");
	ADD_SIGNAL(MethodInfo("state_updated"));
}
