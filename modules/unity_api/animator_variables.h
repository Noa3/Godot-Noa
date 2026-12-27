/**************************************************************************/
/*  animator_variables.h                                                  */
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

#pragma once

#include "core/variant/dictionary.h"
#include "scene/main/node.h"

// The variables of an imported Unity Animator: parameters such as "speed" or "isGrounded" that the transition
// conditions of the AnimationTree read (as advance expressions) and that scripts set through
// Animators.set_float() and friends, or directly as properties of this node.
// Names are made safe for expressions ("Is Grounded" is stored as "Is_Grounded").
class AnimatorVariables : public Node {
	GDCLASS(AnimatorVariables, Node);

	Dictionary values;
	// Like Unity, a trigger stays set until a transition that uses it is taken (the state machine enters one of the
	// states such a transition leads to) or until reset_trigger(). A trigger no transition is registered for (a
	// hand-built tree) is consumed by the next state change.
	HashSet<String> pending;
	struct Edge {
		String from;
		String to;
		HashSet<String> triggers;
	};
	Vector<Edge> edges;
	String last_state;
	NodePath tree_path = NodePath("../AnimationTree");

	String _current_state() const;
	bool _consumed(const String &p_trigger, const String &p_from, const String &p_to) const;

protected:
	bool _set(const StringName &p_name, const Variant &p_value);
	bool _get(const StringName &p_name, Variant &r_ret) const;
	void _get_property_list(List<PropertyInfo> *p_list) const;
	void _notification(int p_what);
	static void _bind_methods();

public:
	static String sanitize(const String &p_name);

	void set_value(const String &p_name, const Variant &p_value);
	Variant get_value(const String &p_name) const;
	bool has_value(const String &p_name) const;
	PackedStringArray get_names() const;
	void set_trigger(const String &p_name);
	void reset_trigger(const String &p_name);
	// Registers a transition of the state machine and the triggers it uses (the import calls this).
	void add_transition_info(const String &p_from, const String &p_to, const PackedStringArray &p_triggers);

	void set_tree_path(const NodePath &p_path) { tree_path = p_path; }
	NodePath get_tree_path() const { return tree_path; }
};
