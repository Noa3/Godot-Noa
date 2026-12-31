/**************************************************************************/
/*  animators.cpp                                                         */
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

#include "animators.h"

#include "animator_variables.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/animation/animation_node_state_machine.h"
#include "core/os/os.h"
#include "scene/animation/animation_tree.h"
#include "scene/main/scene_tree.h"

// Unity keeps a trigger set until a transition uses it. The tree here sees a trigger as a plain condition, so it is reset once the state
// machine has left the state it was in when the trigger was set (the transition took it), or after a long time as a safety net. Resetting after
// a fixed couple of frames dropped triggers that were set while the object had just been activated and the tree had not started to run yet.
// If the tree is not in the scene yet, the wait starts when it enters. Frees itself afterwards.
class AnimatorTriggerReset : public Object {
	GDCLASS(AnimatorTriggerReset, Object);

	ObjectID tree_id;
	StringName property;
	String initial;
	bool initial_known = false;
	int frames = 0;
	static constexpr int MAX_FRAMES = 600;

	static String _snapshot(AnimationTree *p_tree) {
		String r;
		List<PropertyInfo> props;
		p_tree->get_property_list(&props);
		for (const PropertyInfo &pi : props) {
			if (pi.name.ends_with("/playback")) {
				Ref<AnimationNodeStateMachinePlayback> pb = p_tree->get(pi.name);
				if (pb.is_valid()) {
					r += String(pb->get_current_node()) + "|";
				}
			}
		}
		return r.replace("|", "").is_empty() ? String() : r;
	}

	void _finish(AnimationTree *p_tree, const char *p_why) {
		if (p_tree) {
			p_tree->set(property, false);
			if (OS::get_singleton()->get_environment("GODOTN_UNITY_TRACE").contains("animator")) {
				print_line(vformat("[unity trace] [trigger] %s: %s reset after %d frames (%s)", String(p_tree->get_path()), String(property), frames, p_why));
			}
			SceneTree *st = p_tree->get_tree();
			if (st && st->is_connected("process_frame", Callable(this, "_tick"))) {
				st->disconnect("process_frame", Callable(this, "_tick"));
			}
		}
		memdelete(this);
	}

protected:
	static void _bind_methods() {
		ClassDB::bind_method(D_METHOD("_tick"), &AnimatorTriggerReset::_tick);
		ClassDB::bind_method(D_METHOD("_entered"), &AnimatorTriggerReset::_entered);
	}

public:
	void setup(AnimationTree *p_tree, const StringName &p_property) {
		tree_id = p_tree->get_instance_id();
		property = p_property;
		initial = _snapshot(p_tree);
		initial_known = !initial.is_empty();
		if (SceneTree *st = p_tree->get_tree()) {
			st->connect("process_frame", Callable(this, "_tick"));
		} else {
			p_tree->connect("tree_entered", Callable(this, "_entered"), CONNECT_ONE_SHOT);
		}
	}

	void _entered() {
		AnimationTree *tree = ObjectDB::get_instance<AnimationTree>(tree_id);
		if (tree && tree->get_tree()) {
			tree->get_tree()->connect("process_frame", Callable(this, "_tick"));
		} else {
			memdelete(this);
		}
	}

	void _tick() {
		AnimationTree *tree = ObjectDB::get_instance<AnimationTree>(tree_id);
		if (!tree) {
			memdelete(this);
			return;
		}
		frames++;
		const String now = _snapshot(tree);
		if (!initial_known) {
			initial = now;
			initial_known = !now.is_empty();
		} else if (now != initial && !now.is_empty()) {
			_finish(tree, "a transition took it");
			return;
		}
		if (frames >= MAX_FRAMES) {
			_finish(tree, "nothing took it");
		}
	}
};

void Animators::register_helper_classes() {
	GDREGISTER_CLASS(AnimatorTriggerReset);
}

// The variables node an imported Unity Animator uses as its expression base (parameters that are not tree parameters).
static AnimatorVariables *_variables(AnimationTree *p_tree, const String &p_name) {
	if (!p_tree) {
		return nullptr;
	}
	AnimatorVariables *v = Object::cast_to<AnimatorVariables>(p_tree->get_node_or_null(p_tree->get_advance_expression_base_node()));
	return v && v->has_value(p_name) ? v : nullptr;
}

String Animators::_find(AnimationTree *p_tree, const String &p_name) {
	ERR_FAIL_NULL_V(p_tree, String());
	const String candidates[2] = { "parameters/conditions/" + p_name, "parameters/" + p_name };
	for (const String &path : candidates) {
		bool valid = false;
		p_tree->get(path, &valid);
		if (valid) {
			return path;
		}
	}
	return String();
}

bool Animators::has_parameter(AnimationTree *p_tree, const String &p_name) {
	return !_find(p_tree, p_name).is_empty() || _variables(p_tree, p_name) != nullptr;
}

PackedStringArray Animators::get_parameter_names(AnimationTree *p_tree) {
	PackedStringArray names;
	ERR_FAIL_NULL_V(p_tree, names);
	List<PropertyInfo> props;
	p_tree->get_property_list(&props);
	for (const PropertyInfo &pi : props) {
		if (pi.name.begins_with("parameters/")) {
			names.push_back(pi.name.trim_prefix("parameters/"));
		}
	}
	AnimatorVariables *v = Object::cast_to<AnimatorVariables>(p_tree->get_node_or_null(p_tree->get_advance_expression_base_node()));
	if (v) {
		names.append_array(v->get_names());
	}
	return names;
}

#define FIND_OR_FAIL(m_ret) \
	const String path = _find(p_tree, p_name); \
	if (path.is_empty()) { \
		if (AnimatorVariables *v = _variables(p_tree, p_name)) { \
			return v->get_value(p_name); \
		} \
	} \
	ERR_FAIL_COND_V_MSG(path.is_empty(), m_ret, vformat("AnimationTree has no parameter \"%s\".", p_name));

#define SET_OR_FAIL(m_value) \
	const String path = _find(p_tree, p_name); \
	if (path.is_empty()) { \
		if (AnimatorVariables *v = _variables(p_tree, p_name)) { \
			v->set_value(p_name, m_value); \
			return; \
		} \
	} \
	ERR_FAIL_COND_MSG(path.is_empty(), vformat("AnimationTree has no parameter \"%s\".", p_name));

void Animators::set_bool(AnimationTree *p_tree, const String &p_name, bool p_value) {
	SET_OR_FAIL(p_value);
	p_tree->set(path, p_value);
}

bool Animators::get_bool(AnimationTree *p_tree, const String &p_name) {
	FIND_OR_FAIL(false);
	return p_tree->get(path);
}

// The blend positions of the blend trees of an imported controller follow the Animator parameters they are bound to.
static void _drive_blends(AnimationTree *p_tree, const String &p_name, double p_value) {
	if (!p_tree || !p_tree->has_meta("unity_blend_targets")) {
		return;
	}
	Array targets = p_tree->get_meta("unity_blend_targets");
	for (int i = 0; i < targets.size(); i++) {
		Dictionary t = targets[i];
		const bool is_x = String(t["x"]) == p_name;
		const bool is_y = !String(t["y"]).is_empty() && String(t["y"]) == p_name;
		if (!is_x && !is_y) {
			continue;
		}
		const String path = t["path"];
		bool valid = false;
		Variant current = p_tree->get(path, &valid);
		if (!valid) {
			continue;
		}
		if (current.get_type() == Variant::VECTOR2) {
			Vector2 v = current;
			if (is_x) {
				v.x = p_value;
			}
			if (is_y) {
				v.y = p_value;
			}
			p_tree->set(path, v);
		} else if (is_x) {
			p_tree->set(path, p_value);
		}
	}
}

void Animators::set_float(AnimationTree *p_tree, const String &p_name, double p_value) {
	_drive_blends(p_tree, p_name, p_value);
	SET_OR_FAIL(p_value);
	p_tree->set(path, p_value);
}

double Animators::get_float(AnimationTree *p_tree, const String &p_name) {
	FIND_OR_FAIL(0.0);
	return p_tree->get(path);
}

void Animators::set_integer(AnimationTree *p_tree, const String &p_name, int64_t p_value) {
	_drive_blends(p_tree, p_name, (double)p_value);
	SET_OR_FAIL(p_value);
	p_tree->set(path, p_value);
}

int64_t Animators::get_integer(AnimationTree *p_tree, const String &p_name) {
	FIND_OR_FAIL(0);
	return p_tree->get(path);
}

void Animators::set_trigger(AnimationTree *p_tree, const String &p_name) {
	const String path = _find(p_tree, p_name);
	if (path.is_empty()) {
		if (AnimatorVariables *v = _variables(p_tree, p_name)) {
			v->set_trigger(p_name);
			return;
		}
	}
	ERR_FAIL_COND_MSG(path.is_empty(), vformat("AnimationTree has no parameter \"%s\".", p_name));
	p_tree->set(path, true);
	AnimatorTriggerReset *reset = memnew(AnimatorTriggerReset);
	reset->setup(p_tree, path);
}

void Animators::reset_trigger(AnimationTree *p_tree, const String &p_name) {
	const String path = _find(p_tree, p_name);
	if (path.is_empty()) {
		if (AnimatorVariables *v = _variables(p_tree, p_name)) {
			v->reset_trigger(p_name);
			return;
		}
	}
	ERR_FAIL_COND_MSG(path.is_empty(), vformat("AnimationTree has no parameter \"%s\".", p_name));
	p_tree->set(path, false);
}

void Animators::_bind_methods() {
	ClassDB::bind_static_method("Animators", D_METHOD("has_parameter", "tree", "name"), &Animators::has_parameter);
	ClassDB::bind_static_method("Animators", D_METHOD("get_parameter_names", "tree"), &Animators::get_parameter_names);
	ClassDB::bind_static_method("Animators", D_METHOD("set_bool", "tree", "name", "value"), &Animators::set_bool);
	ClassDB::bind_static_method("Animators", D_METHOD("get_bool", "tree", "name"), &Animators::get_bool);
	ClassDB::bind_static_method("Animators", D_METHOD("set_float", "tree", "name", "value"), &Animators::set_float);
	ClassDB::bind_static_method("Animators", D_METHOD("get_float", "tree", "name"), &Animators::get_float);
	ClassDB::bind_static_method("Animators", D_METHOD("set_integer", "tree", "name", "value"), &Animators::set_integer);
	ClassDB::bind_static_method("Animators", D_METHOD("get_integer", "tree", "name"), &Animators::get_integer);
	ClassDB::bind_static_method("Animators", D_METHOD("set_trigger", "tree", "name"), &Animators::set_trigger);
	ClassDB::bind_static_method("Animators", D_METHOD("reset_trigger", "tree", "name"), &Animators::reset_trigger);
}
