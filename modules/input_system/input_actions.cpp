/**************************************************************************/
/*  input_actions.cpp                                                     */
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

#include "input_actions.h"

#include "input_glyphs.h"
#include "input_manager.h"

#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"

namespace {

const Vector<InputControl> &cached_controls(const String &p_path) {
	static HashMap<String, Vector<InputControl>> cache;
	HashMap<String, Vector<InputControl>>::Iterator it = cache.find(p_path);
	if (!it) {
		it = cache.insert(p_path, InputControl::parse(p_path));
	}
	return it->value;
}

InputValue read_path(const String &p_path, const InputDevices &p_devices) {
	InputValue best = InputValue::of_float(0);
	bool first = true;
	for (const InputControl &c : cached_controls(p_path)) {
		const InputValue v = c.read(p_devices);
		if (first || v.magnitude() > best.magnitude()) {
			best = v;
			first = false;
		}
	}
	return best;
}

String make_id() {
	return vformat("%08x-%04x-%04x-%04x-%08x%04x", Math::rand(), Math::rand() & 0xFFFF, Math::rand() & 0xFFFF, Math::rand() & 0xFFFF, Math::rand(), Math::rand() & 0xFFFF);
}

const float PRESS_POINT = 0.5f;
const float RELEASE_POINT = 0.375f;

} // namespace

// ---- InputActionContext ----------------------------------------------------------------------------------------

void InputActionContext::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_action"), &InputActionContext::get_action);
	ClassDB::bind_method(D_METHOD("get_phase"), &InputActionContext::get_phase);
	ClassDB::bind_method(D_METHOD("get_value"), &InputActionContext::get_value);
	ClassDB::bind_method(D_METHOD("get_value_as_bool"), &InputActionContext::get_value_as_bool);
	ClassDB::bind_method(D_METHOD("get_interaction"), &InputActionContext::get_interaction);
	ClassDB::bind_method(D_METHOD("get_time"), &InputActionContext::get_time);
	ClassDB::bind_method(D_METHOD("get_start_time"), &InputActionContext::get_start_time);
	ClassDB::bind_method(D_METHOD("get_duration"), &InputActionContext::get_duration);
	ClassDB::bind_method(D_METHOD("is_started"), &InputActionContext::is_started);
	ClassDB::bind_method(D_METHOD("is_performed"), &InputActionContext::is_performed);
	ClassDB::bind_method(D_METHOD("is_canceled"), &InputActionContext::is_canceled);
}

bool InputActionContext::is_started() const {
	return phase == InputAction::PHASE_STARTED;
}

bool InputActionContext::is_performed() const {
	return phase == InputAction::PHASE_PERFORMED;
}

bool InputActionContext::is_canceled() const {
	return phase == InputAction::PHASE_CANCELED;
}

bool InputActionContext::get_value_as_bool() const {
	if (value.get_type() == Variant::VECTOR2) {
		return Vector2(value).length() >= PRESS_POINT;
	}
	return Math::abs((float)value) >= PRESS_POINT;
}

// ---- InputBinding ----------------------------------------------------------------------------------------------

void InputBinding::_validate_property(PropertyInfo &p_property) const {
	// The structure is edited in the action editor; these stay in the file but are not shown in the inspector.
	if (p_property.name == "id" || p_property.name == "action" || p_property.name == "composite" || p_property.name == "part_of_composite") {
		p_property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

void InputBinding::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_id", "id"), &InputBinding::set_id);
	ClassDB::bind_method(D_METHOD("get_id"), &InputBinding::get_id);
	ClassDB::bind_method(D_METHOD("set_binding_name", "name"), &InputBinding::set_binding_name);
	ClassDB::bind_method(D_METHOD("get_binding_name"), &InputBinding::get_binding_name);
	ClassDB::bind_method(D_METHOD("set_control_path", "path"), &InputBinding::set_control_path);
	ClassDB::bind_method(D_METHOD("get_control_path"), &InputBinding::get_control_path);
	ClassDB::bind_method(D_METHOD("set_override_path", "path"), &InputBinding::set_override_path);
	ClassDB::bind_method(D_METHOD("get_override_path"), &InputBinding::get_override_path);
	ClassDB::bind_method(D_METHOD("get_effective_path"), &InputBinding::get_effective_path);
	ClassDB::bind_method(D_METHOD("remove_override"), &InputBinding::remove_override);
	ClassDB::bind_method(D_METHOD("set_interactions", "interactions"), &InputBinding::set_interactions);
	ClassDB::bind_method(D_METHOD("get_interactions"), &InputBinding::get_interactions);
	ClassDB::bind_method(D_METHOD("set_processors", "processors"), &InputBinding::set_processors);
	ClassDB::bind_method(D_METHOD("get_processors"), &InputBinding::get_processors);
	ClassDB::bind_method(D_METHOD("set_groups", "groups"), &InputBinding::set_groups);
	ClassDB::bind_method(D_METHOD("get_groups"), &InputBinding::get_groups);
	ClassDB::bind_method(D_METHOD("set_action", "action"), &InputBinding::set_action);
	ClassDB::bind_method(D_METHOD("get_action"), &InputBinding::get_action);
	ClassDB::bind_method(D_METHOD("set_composite", "composite"), &InputBinding::set_composite);
	ClassDB::bind_method(D_METHOD("is_composite"), &InputBinding::is_composite);
	ClassDB::bind_method(D_METHOD("set_part_of_composite", "part_of_composite"), &InputBinding::set_part_of_composite);
	ClassDB::bind_method(D_METHOD("is_part_of_composite"), &InputBinding::is_part_of_composite);
	ClassDB::bind_method(D_METHOD("matches_group", "group"), &InputBinding::matches_group);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "id"), "set_id", "get_id");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "name"), "set_binding_name", "get_binding_name");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "control_path"), "set_control_path", "get_control_path");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "action"), "set_action", "get_action");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "groups"), "set_groups", "get_groups");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "interactions"), "set_interactions", "get_interactions");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "processors"), "set_processors", "get_processors");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "composite"), "set_composite", "is_composite");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "part_of_composite"), "set_part_of_composite", "is_part_of_composite");
}

bool InputBinding::matches_group(const String &p_group) const {
	if (p_group.is_empty() || groups.is_empty()) {
		return true;
	}
	for (const String &g : groups.split(";", false)) {
		if (g.strip_edges() == p_group) {
			return true;
		}
	}
	return false;
}

const Vector<InputControl> &InputBinding::get_controls() const {
	return cached_controls(get_effective_path());
}

const Vector<InputSpec> &InputBinding::get_processor_specs() const {
	if (parsed_processors_text != processors) {
		parsed_processors_text = processors;
		parsed_processors = InputSpecs::parse_list(processors);
	}
	return parsed_processors;
}

InputValue InputBinding::read(const InputDevices &p_devices) const {
	return InputSpecs::apply_processors(read_path(get_effective_path(), p_devices), get_processor_specs());
}

// ---- InputAction -----------------------------------------------------------------------------------------------

void InputAction::_validate_property(PropertyInfo &p_property) const {
	if (p_property.name == "id") {
		p_property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

void InputAction::set_action_name(const String &p_name) {
	const String old_name = name;
	name = p_name;
	if (map && !old_name.is_empty() && old_name != p_name) {
		for (const Ref<InputBinding> &b : map->get_binding_list()) {
			if (b->get_action() == old_name) {
				b->set_action(p_name);
			}
		}
	}
}

void InputAction::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_id", "id"), &InputAction::set_id);
	ClassDB::bind_method(D_METHOD("get_id"), &InputAction::get_id);
	ClassDB::bind_method(D_METHOD("set_action_name", "name"), &InputAction::set_action_name);
	ClassDB::bind_method(D_METHOD("get_action_name"), &InputAction::get_action_name);
	ClassDB::bind_method(D_METHOD("set_type", "type"), &InputAction::set_type);
	ClassDB::bind_method(D_METHOD("get_type"), &InputAction::get_type);
	ClassDB::bind_method(D_METHOD("set_expected_control_type", "type"), &InputAction::set_expected_control_type);
	ClassDB::bind_method(D_METHOD("get_expected_control_type"), &InputAction::get_expected_control_type);
	ClassDB::bind_method(D_METHOD("set_interactions", "interactions"), &InputAction::set_interactions);
	ClassDB::bind_method(D_METHOD("get_interactions"), &InputAction::get_interactions);
	ClassDB::bind_method(D_METHOD("set_processors", "processors"), &InputAction::set_processors);
	ClassDB::bind_method(D_METHOD("get_processors"), &InputAction::get_processors);

	ClassDB::bind_method(D_METHOD("enable"), &InputAction::enable);
	ClassDB::bind_method(D_METHOD("disable"), &InputAction::disable);
	ClassDB::bind_method(D_METHOD("is_enabled"), &InputAction::is_enabled);
	ClassDB::bind_method(D_METHOD("get_phase"), &InputAction::get_phase);
	ClassDB::bind_method(D_METHOD("is_in_progress"), &InputAction::is_in_progress);
	ClassDB::bind_method(D_METHOD("read_value"), &InputAction::read_value);
	ClassDB::bind_method(D_METHOD("read_value_as_bool"), &InputAction::read_value_as_bool);
	ClassDB::bind_method(D_METHOD("is_pressed"), &InputAction::is_pressed);
	ClassDB::bind_method(D_METHOD("was_pressed_this_frame"), &InputAction::was_pressed_this_frame);
	ClassDB::bind_method(D_METHOD("was_released_this_frame"), &InputAction::was_released_this_frame);
	ClassDB::bind_method(D_METHOD("was_performed_this_frame"), &InputAction::was_performed_this_frame);
	ClassDB::bind_method(D_METHOD("was_started_this_frame"), &InputAction::was_started_this_frame);
	ClassDB::bind_method(D_METHOD("was_canceled_this_frame"), &InputAction::was_canceled_this_frame);
	ClassDB::bind_method(D_METHOD("get_action_map"), &InputAction::get_action_map);
	ClassDB::bind_method(D_METHOD("get_bindings"), &InputAction::get_bindings);
	ClassDB::bind_method(D_METHOD("get_display_string", "group", "style"), &InputAction::get_display_string, DEFVAL(String()), DEFVAL("xbox"));

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "id"), "set_id", "get_id");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "name"), "set_action_name", "get_action_name");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "type", PROPERTY_HINT_ENUM, "Value,Button,Pass Through"), "set_type", "get_type");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "expected_control_type"), "set_expected_control_type", "get_expected_control_type");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "interactions"), "set_interactions", "get_interactions");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "processors"), "set_processors", "get_processors");

	ADD_SIGNAL(MethodInfo("started", PropertyInfo(Variant::OBJECT, "context", PROPERTY_HINT_RESOURCE_TYPE, "InputActionContext")));
	ADD_SIGNAL(MethodInfo("performed", PropertyInfo(Variant::OBJECT, "context", PROPERTY_HINT_RESOURCE_TYPE, "InputActionContext")));
	ADD_SIGNAL(MethodInfo("canceled", PropertyInfo(Variant::OBJECT, "context", PROPERTY_HINT_RESOURCE_TYPE, "InputActionContext")));

	BIND_ENUM_CONSTANT(TYPE_VALUE);
	BIND_ENUM_CONSTANT(TYPE_BUTTON);
	BIND_ENUM_CONSTANT(TYPE_PASS_THROUGH);
	BIND_ENUM_CONSTANT(PHASE_DISABLED);
	BIND_ENUM_CONSTANT(PHASE_WAITING);
	BIND_ENUM_CONSTANT(PHASE_STARTED);
	BIND_ENUM_CONSTANT(PHASE_PERFORMED);
	BIND_ENUM_CONSTANT(PHASE_CANCELED);
}

void InputAction::enable() {
	if (enabled) {
		return;
	}
	enabled = true;
	phase = PHASE_WAITING;
	if (map && map->get_owner_set()) {
		InputActionRunner::add(map->get_owner_set());
	}
}

void InputAction::disable() {
	if (!enabled) {
		return;
	}
	if (in_progress) {
		_emit(PHASE_CANCELED, String(), true);
	}
	enabled = false;
	phase = PHASE_DISABLED;
	pressed = false;
	value = InputValue();
	previous_value = InputValue();
	running.clear();
	running_text = String();
}

Variant InputAction::read_value() const {
	if (!value.vec && expected_control_type.to_lower() == "vector2") {
		return Vector2();
	}
	return value.to_variant();
}

bool InputAction::read_value_as_bool() const {
	return value.magnitude() >= PRESS_POINT;
}

Ref<InputActionMap> InputAction::get_action_map() const {
	return Ref<InputActionMap>(map);
}

TypedArray<InputBinding> InputAction::get_bindings() const {
	return map ? map->get_bindings_for_action(name) : TypedArray<InputBinding>();
}

String InputAction::get_display_string(const String &p_group, const String &p_style) const {
	if (!map) {
		return String();
	}
	const Vector<Ref<InputBinding>> &all = map->get_binding_list();
	for (int i = 0; i < all.size(); i++) {
		const Ref<InputBinding> &b = all[i];
		if (b->get_action() != name || b->is_part_of_composite() || !b->matches_group(p_group)) {
			continue;
		}
		if (!b->is_composite()) {
			return InputGlyphs::get_display_name(b->get_effective_path(), p_style);
		}
		String text;
		for (int j = i + 1; j < all.size() && all[j]->is_part_of_composite() && all[j]->get_action() == name; j++) {
			if (j > i + 1) {
				text += "/";
			}
			text += InputGlyphs::get_display_name(all[j]->get_effective_path(), p_style);
		}
		return text;
	}
	return String();
}

void InputAction::_emit(Phase p_phase, const String &p_interaction, bool p_finishes) {
	phase = p_phase;
	switch (p_phase) {
		case PHASE_STARTED:
			in_progress = true;
			start_time = current_time;
			started_frame = current_frame;
			break;
		case PHASE_PERFORMED:
			performed_frame = current_frame;
			if (p_finishes) {
				in_progress = false;
			}
			break;
		case PHASE_CANCELED:
			in_progress = false;
			canceled_frame = current_frame;
			break;
		default:
			break;
	}
	Ref<InputActionContext> ctx;
	ctx.instantiate();
	ctx->action = Ref<InputAction>(this);
	ctx->phase = p_phase;
	ctx->value = read_value();
	ctx->interaction = p_interaction;
	ctx->time = current_time;
	ctx->start_time = start_time;
	switch (p_phase) {
		case PHASE_STARTED:
			emit_signal(SNAME("started"), ctx);
			break;
		case PHASE_PERFORMED:
			emit_signal(SNAME("performed"), ctx);
			break;
		default:
			emit_signal(SNAME("canceled"), ctx);
			break;
	}
}

InputValue InputAction::_read_composite(const Ref<InputBinding> &p_composite, const HashMap<String, String> &p_parts, const InputDevices &p_devices) {
	const InputSpec spec = InputSpecs::parse_one(p_composite->get_control_path());
	auto part = [&](const char *p_name) -> float {
		HashMap<String, String>::ConstIterator it = p_parts.find(p_name);
		return it ? read_path(it->value, p_devices).as_float() : 0.0f;
	};
	if (spec.name == "1daxis" || spec.name == "axis") {
		const float neg = part("negative");
		const float pos = part("positive");
		const float lo = spec.get_float("minvalue", -1);
		const float hi = spec.get_float("maxvalue", 1);
		// Both sides at once cancel out.
		if (pos > neg) {
			return InputValue::of_float(pos * hi);
		}
		if (neg > pos) {
			return InputValue::of_float(neg * lo);
		}
		return InputValue::of_float(0);
	}
	if (spec.name == "2dvector" || spec.name == "dpad") {
		float up = part("up");
		float down = part("down");
		float left = part("left");
		float right = part("right");
		// 0: digital, normalized; 1: digital; 2: analog.
		const int mode = spec.get_int("mode", 0);
		if (mode != 2) {
			up = up >= PRESS_POINT ? 1.0f : 0.0f;
			down = down >= PRESS_POINT ? 1.0f : 0.0f;
			left = left >= PRESS_POINT ? 1.0f : 0.0f;
			right = right >= PRESS_POINT ? 1.0f : 0.0f;
		}
		Vector2 v(right - left, up - down);
		if (mode == 0 && v.length_squared() > 0) {
			v = v.normalized();
		}
		return InputValue::of_vector(v);
	}
	if (spec.name == "buttonwithonemodifier") {
		const bool held = part("modifier") >= PRESS_POINT;
		return InputValue::of_float(held ? part("button") : 0.0f);
	}
	if (spec.name == "buttonwithtwomodifiers") {
		const bool held = part("modifier1") >= PRESS_POINT && part("modifier2") >= PRESS_POINT;
		return InputValue::of_float(held ? part("button") : 0.0f);
	}
	return InputValue::of_float(0);
}

bool InputAction::_read_bindings(const Vector<Ref<InputBinding>> &p_bindings, const InputDevices &p_devices, const String &p_group, InputValue &r_value) const {
	bool any = false;
	for (int i = 0; i < p_bindings.size(); i++) {
		const Ref<InputBinding> &b = p_bindings[i];
		if (b.is_null() || b->get_action() != name || b->is_part_of_composite() || !b->matches_group(p_group)) {
			continue;
		}
		InputValue v;
		if (b->is_composite()) {
			HashMap<String, String> parts;
			for (int j = i + 1; j < p_bindings.size() && p_bindings[j].is_valid() && p_bindings[j]->is_part_of_composite() && p_bindings[j]->get_action() == name; j++) {
				parts[p_bindings[j]->get_binding_name().to_lower()] = p_bindings[j]->get_effective_path();
			}
			v = InputSpecs::apply_processors(_read_composite(b, parts, p_devices), b->get_processor_specs());
		} else {
			v = b->read(p_devices);
		}
		if (!any || v.magnitude() > r_value.magnitude()) {
			r_value = v;
			any = true;
		}
	}
	return any;
}

String InputAction::_collect_interactions(const Vector<Ref<InputBinding>> &p_bindings) const {
	String text = interactions;
	for (const Ref<InputBinding> &b : p_bindings) {
		if (b.is_valid() && b->get_action() == name && !b->get_interactions().is_empty() && !text.contains(b->get_interactions())) {
			text += (text.is_empty() ? "" : ";") + b->get_interactions();
		}
	}
	return text;
}

void InputAction::_run_default(bool p_pressed, bool p_press_edge, bool p_release_edge) {
	switch (type) {
		case TYPE_BUTTON:
			if (p_press_edge) {
				_emit(PHASE_STARTED, String(), false);
				_emit(PHASE_PERFORMED, String(), false);
			} else if (p_release_edge && in_progress) {
				_emit(PHASE_CANCELED, String(), true);
			}
			break;
		case TYPE_PASS_THROUGH:
			if (value.v != previous_value.v) {
				_emit(PHASE_PERFORMED, String(), true);
			}
			break;
		default: {
			const bool actuated = value.magnitude() > 0.0001f;
			if (actuated) {
				if (!in_progress) {
					_emit(PHASE_STARTED, String(), false);
					_emit(PHASE_PERFORMED, String(), false);
				} else if (value.v != previous_value.v) {
					_emit(PHASE_PERFORMED, String(), false);
				}
			} else if (in_progress) {
				_emit(PHASE_CANCELED, String(), true);
			}
		} break;
	}
}

void InputAction::_run_interactions(bool p_pressed, bool p_press_edge, bool p_release_edge) {
	const double now = current_time;
	for (int idx = 0; idx < running.size(); idx++) {
		Interaction &it = running.write[idx];
		const String &kind = it.spec.name;
		const String label = it.spec.name;
		if (kind == "press") {
			// 0: on press, 1: on release, 2: both.
			const int behavior = it.spec.get_int("behavior", 0);
			if (p_press_edge) {
				_emit(PHASE_STARTED, label, false);
				if (behavior != 1) {
					_emit(PHASE_PERFORMED, label, false);
				}
			} else if (p_release_edge) {
				if (behavior != 0) {
					_emit(PHASE_PERFORMED, label, true);
				} else {
					_emit(PHASE_CANCELED, label, true);
				}
			}
		} else if (kind == "hold") {
			const double duration = it.spec.get_float("duration", 0.4f);
			if (p_press_edge) {
				it.press_time = now;
				it.performed = false;
				_emit(PHASE_STARTED, label, false);
			} else if (p_pressed && !it.performed && now - it.press_time >= duration) {
				it.performed = true;
				_emit(PHASE_PERFORMED, label, false);
			} else if (p_release_edge) {
				_emit(PHASE_CANCELED, label, true);
			}
		} else if (kind == "tap" || kind == "slowtap") {
			const bool slow = kind == "slowtap";
			const double duration = it.spec.get_float("duration", slow ? 0.5f : 0.2f);
			if (p_press_edge) {
				it.press_time = now;
				it.dead = false;
				_emit(PHASE_STARTED, label, false);
			} else if (p_pressed && !slow && !it.dead && now - it.press_time > duration) {
				// Held too long for a tap.
				it.dead = true;
				_emit(PHASE_CANCELED, label, true);
			} else if (p_release_edge && !it.dead) {
				const double held = now - it.press_time;
				if (slow ? held >= duration : held <= duration) {
					_emit(PHASE_PERFORMED, label, true);
				} else {
					_emit(PHASE_CANCELED, label, true);
				}
			}
		} else if (kind == "multitap") {
			const double tap_time = it.spec.get_float("taptime", 0.2f);
			const double tap_delay = it.spec.get_float("tapdelay", 0.2f);
			const int tap_count = MAX(1, it.spec.get_int("tapcount", 2));
			if (p_press_edge) {
				if (it.taps > 0 && now - it.last_release > tap_delay) {
					it.taps = 0;
					_emit(PHASE_CANCELED, label, true);
				}
				it.press_time = now;
				if (it.taps == 0) {
					_emit(PHASE_STARTED, label, false);
				}
			} else if (p_release_edge) {
				if (now - it.press_time > tap_time) {
					it.taps = 0;
					_emit(PHASE_CANCELED, label, true);
				} else {
					it.taps++;
					it.last_release = now;
					if (it.taps >= tap_count) {
						it.taps = 0;
						_emit(PHASE_PERFORMED, label, true);
					}
				}
			} else if (!p_pressed && it.taps > 0 && now - it.last_release > tap_delay) {
				it.taps = 0;
				_emit(PHASE_CANCELED, label, true);
			}
		}
	}
}

void InputAction::_update(const Vector<Ref<InputBinding>> &p_bindings, const InputDevices &p_devices, const String &p_group, double p_time, uint64_t p_frame) {
	if (!enabled) {
		return;
	}
	current_time = p_time;
	current_frame = p_frame;
	if (phase == PHASE_PERFORMED || phase == PHASE_CANCELED) {
		phase = in_progress ? PHASE_STARTED : PHASE_WAITING;
	}

	InputValue v;
	if (!_read_bindings(p_bindings, p_devices, p_group, v)) {
		v = expected_control_type.to_lower() == "vector2" ? InputValue::of_vector(Vector2()) : InputValue::of_float(0);
	}
	v = InputSpecs::apply_processors(v, InputSpecs::parse_list(processors));
	previous_value = value;
	value = v;

	const float magnitude = v.magnitude();
	const bool was_pressed = pressed;
	pressed = was_pressed ? magnitude >= RELEASE_POINT : magnitude >= PRESS_POINT;
	const bool press_edge = pressed && !was_pressed;
	const bool release_edge = !pressed && was_pressed;
	if (press_edge) {
		pressed_frame = p_frame;
	}
	if (release_edge) {
		released_frame = p_frame;
	}

	const String text = _collect_interactions(p_bindings);
	if (text.is_empty()) {
		running.clear();
		running_text = String();
		_run_default(pressed, press_edge, release_edge);
		return;
	}
	if (text != running_text) {
		running_text = text;
		running.clear();
		for (const InputSpec &spec : InputSpecs::parse_list(text)) {
			Interaction i;
			i.spec = spec;
			running.push_back(i);
		}
	}
	_run_interactions(pressed, press_edge, release_edge);
}

// ---- InputActionMap --------------------------------------------------------------------------------------------

void InputActionMap::_validate_property(PropertyInfo &p_property) const {
	if (p_property.name == "id" || p_property.name == "actions" || p_property.name == "bindings") {
		p_property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

void InputActionMap::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_id", "id"), &InputActionMap::set_id);
	ClassDB::bind_method(D_METHOD("get_id"), &InputActionMap::get_id);
	ClassDB::bind_method(D_METHOD("set_map_name", "name"), &InputActionMap::set_map_name);
	ClassDB::bind_method(D_METHOD("get_map_name"), &InputActionMap::get_map_name);
	ClassDB::bind_method(D_METHOD("set_actions", "actions"), &InputActionMap::_set_actions);
	ClassDB::bind_method(D_METHOD("get_actions"), &InputActionMap::_get_actions);
	ClassDB::bind_method(D_METHOD("set_bindings", "bindings"), &InputActionMap::_set_bindings);
	ClassDB::bind_method(D_METHOD("get_bindings"), &InputActionMap::_get_bindings);
	ClassDB::bind_method(D_METHOD("find_action", "name"), &InputActionMap::find_action);
	ClassDB::bind_method(D_METHOD("add_action", "name", "type"), &InputActionMap::add_action, DEFVAL(InputAction::TYPE_VALUE));
	ClassDB::bind_method(D_METHOD("add_binding", "action", "path", "groups"), &InputActionMap::add_binding, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("add_composite", "action", "composite", "parts", "groups"), &InputActionMap::add_composite, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("get_bindings_for_action", "action"), &InputActionMap::get_bindings_for_action);
	ClassDB::bind_method(D_METHOD("enable"), &InputActionMap::enable);
	ClassDB::bind_method(D_METHOD("disable"), &InputActionMap::disable);
	ClassDB::bind_method(D_METHOD("is_enabled"), &InputActionMap::is_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "id"), "set_id", "get_id");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "name"), "set_map_name", "get_map_name");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "actions", PROPERTY_HINT_TYPE_STRING, String::num(Variant::OBJECT) + "/" + String::num(PROPERTY_HINT_RESOURCE_TYPE) + ":InputAction"), "set_actions", "get_actions");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "bindings", PROPERTY_HINT_TYPE_STRING, String::num(Variant::OBJECT) + "/" + String::num(PROPERTY_HINT_RESOURCE_TYPE) + ":InputBinding"), "set_bindings", "get_bindings");
}

TypedArray<InputAction> InputActionMap::_get_actions() const {
	TypedArray<InputAction> out;
	for (const Ref<InputAction> &a : actions) {
		out.push_back(a);
	}
	return out;
}

void InputActionMap::_set_actions(const TypedArray<InputAction> &p_actions) {
	actions.clear();
	for (int i = 0; i < p_actions.size(); i++) {
		Ref<InputAction> a = p_actions[i];
		if (a.is_valid()) {
			a->_set_map(this);
			actions.push_back(a);
		}
	}
}

TypedArray<InputBinding> InputActionMap::_get_bindings() const {
	TypedArray<InputBinding> out;
	for (const Ref<InputBinding> &b : bindings) {
		out.push_back(b);
	}
	return out;
}

void InputActionMap::_set_bindings(const TypedArray<InputBinding> &p_bindings) {
	bindings.clear();
	for (int i = 0; i < p_bindings.size(); i++) {
		Ref<InputBinding> b = p_bindings[i];
		if (b.is_valid()) {
			bindings.push_back(b);
		}
	}
}

Ref<InputAction> InputActionMap::find_action(const String &p_name) const {
	for (const Ref<InputAction> &a : actions) {
		if (a->get_action_name() == p_name) {
			return a;
		}
	}
	return Ref<InputAction>();
}

Ref<InputAction> InputActionMap::add_action(const String &p_name, InputAction::ActionType p_type) {
	Ref<InputAction> a = find_action(p_name);
	if (a.is_valid()) {
		return a;
	}
	a.instantiate();
	a->set_id(make_id());
	a->set_action_name(p_name);
	a->set_type(p_type);
	a->_set_map(this);
	actions.push_back(a);
	return a;
}

Ref<InputBinding> InputActionMap::add_binding(const String &p_action, const String &p_path, const String &p_groups) {
	Ref<InputBinding> b;
	b.instantiate();
	b->set_id(make_id());
	b->set_action(p_action);
	b->set_control_path(p_path);
	b->set_groups(p_groups);
	bindings.push_back(b);
	return b;
}

Ref<InputBinding> InputActionMap::add_composite(const String &p_action, const String &p_composite, const Dictionary &p_parts, const String &p_groups) {
	Ref<InputBinding> head;
	head.instantiate();
	head->set_id(make_id());
	head->set_action(p_action);
	head->set_control_path(p_composite);
	head->set_groups(p_groups);
	head->set_composite(true);
	bindings.push_back(head);
	for (const KeyValue<Variant, Variant> &kv : p_parts) {
		Ref<InputBinding> part;
		part.instantiate();
		part->set_id(make_id());
		part->set_action(p_action);
		part->set_binding_name(String(kv.key));
		part->set_control_path(String(kv.value));
		part->set_groups(p_groups);
		part->set_part_of_composite(true);
		bindings.push_back(part);
	}
	return head;
}

TypedArray<InputBinding> InputActionMap::get_bindings_for_action(const String &p_action) const {
	TypedArray<InputBinding> out;
	for (const Ref<InputBinding> &b : bindings) {
		if (b->get_action() == p_action) {
			out.push_back(b);
		}
	}
	return out;
}

void InputActionMap::enable() {
	for (const Ref<InputAction> &a : actions) {
		a->_set_map(this);
		a->enable();
	}
	if (set) {
		InputActionRunner::add(set);
	}
}

void InputActionMap::disable() {
	for (const Ref<InputAction> &a : actions) {
		a->disable();
	}
}

bool InputActionMap::is_enabled() const {
	for (const Ref<InputAction> &a : actions) {
		if (a->is_enabled()) {
			return true;
		}
	}
	return false;
}

void InputActionMap::_relink() {
	for (const Ref<InputAction> &a : actions) {
		a->_set_map(this);
	}
}

// ---- InputControlScheme ----------------------------------------------------------------------------------------

void InputControlScheme::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_scheme_name", "name"), &InputControlScheme::set_scheme_name);
	ClassDB::bind_method(D_METHOD("get_scheme_name"), &InputControlScheme::get_scheme_name);
	ClassDB::bind_method(D_METHOD("set_binding_group", "group"), &InputControlScheme::set_binding_group);
	ClassDB::bind_method(D_METHOD("get_binding_group"), &InputControlScheme::get_binding_group);
	ClassDB::bind_method(D_METHOD("set_devices", "devices"), &InputControlScheme::set_devices);
	ClassDB::bind_method(D_METHOD("get_devices"), &InputControlScheme::get_devices);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "name"), "set_scheme_name", "get_scheme_name");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "binding_group"), "set_binding_group", "get_binding_group");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "devices", PROPERTY_HINT_TYPE_STRING, String::num(Variant::DICTIONARY) + ":"), "set_devices", "get_devices");
}

// ---- InputActionSet --------------------------------------------------------------------------------------------

void InputActionSet::_validate_property(PropertyInfo &p_property) const {
	if (p_property.name == "maps" || p_property.name == "control_schemes") {
		p_property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

void InputActionSet::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_set_name", "name"), &InputActionSet::set_set_name);
	ClassDB::bind_method(D_METHOD("get_set_name"), &InputActionSet::get_set_name);
	ClassDB::bind_method(D_METHOD("set_maps", "maps"), &InputActionSet::_set_maps);
	ClassDB::bind_method(D_METHOD("get_maps"), &InputActionSet::_get_maps);
	ClassDB::bind_method(D_METHOD("set_control_schemes", "schemes"), &InputActionSet::_set_schemes);
	ClassDB::bind_method(D_METHOD("get_control_schemes"), &InputActionSet::_get_schemes);
	ClassDB::bind_method(D_METHOD("find_action_map", "name"), &InputActionSet::find_action_map);
	ClassDB::bind_method(D_METHOD("find_action", "path"), &InputActionSet::find_action);
	ClassDB::bind_method(D_METHOD("find_control_scheme", "name"), &InputActionSet::find_control_scheme);
	ClassDB::bind_method(D_METHOD("add_action_map", "name"), &InputActionSet::add_action_map);
	ClassDB::bind_method(D_METHOD("add_control_scheme", "name", "binding_group"), &InputActionSet::add_control_scheme, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("enable"), &InputActionSet::enable);
	ClassDB::bind_method(D_METHOD("disable"), &InputActionSet::disable);
	ClassDB::bind_method(D_METHOD("is_enabled"), &InputActionSet::is_enabled);
	ClassDB::bind_method(D_METHOD("set_devices", "devices"), &InputActionSet::set_devices);
	ClassDB::bind_method(D_METHOD("get_devices"), &InputActionSet::get_devices);
	ClassDB::bind_method(D_METHOD("set_active_control_scheme", "name"), &InputActionSet::set_active_control_scheme);
	ClassDB::bind_method(D_METHOD("get_active_control_scheme"), &InputActionSet::get_active_control_scheme);
	ClassDB::bind_method(D_METHOD("update", "delta"), &InputActionSet::update);
	ClassDB::bind_method(D_METHOD("instantiate"), &InputActionSet::instantiate);
	ClassDB::bind_method(D_METHOD("save_binding_overrides_as_json"), &InputActionSet::save_binding_overrides_as_json);
	ClassDB::bind_method(D_METHOD("load_binding_overrides_from_json", "json", "remove_existing"), &InputActionSet::load_binding_overrides_from_json, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("remove_all_binding_overrides"), &InputActionSet::remove_all_binding_overrides);
	ClassDB::bind_method(D_METHOD("save_binding_overrides", "file"), &InputActionSet::save_binding_overrides, DEFVAL("user://input_bindings.json"));
	ClassDB::bind_method(D_METHOD("load_binding_overrides", "file"), &InputActionSet::load_binding_overrides, DEFVAL("user://input_bindings.json"));
	ClassDB::bind_method(D_METHOD("find_bindings_with_path", "path", "group"), &InputActionSet::find_bindings_with_path, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("to_json"), &InputActionSet::to_json);
	ClassDB::bind_static_method("InputActionSet", D_METHOD("from_json", "json"), &InputActionSet::from_json);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "name"), "set_set_name", "get_set_name");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "maps", PROPERTY_HINT_TYPE_STRING, String::num(Variant::OBJECT) + "/" + String::num(PROPERTY_HINT_RESOURCE_TYPE) + ":InputActionMap"), "set_maps", "get_maps");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "control_schemes", PROPERTY_HINT_TYPE_STRING, String::num(Variant::OBJECT) + "/" + String::num(PROPERTY_HINT_RESOURCE_TYPE) + ":InputControlScheme"), "set_control_schemes", "get_control_schemes");
}

TypedArray<InputActionMap> InputActionSet::_get_maps() const {
	TypedArray<InputActionMap> out;
	for (const Ref<InputActionMap> &m : maps) {
		out.push_back(m);
	}
	return out;
}

void InputActionSet::_set_maps(const TypedArray<InputActionMap> &p_maps) {
	maps.clear();
	for (int i = 0; i < p_maps.size(); i++) {
		Ref<InputActionMap> m = p_maps[i];
		if (m.is_valid()) {
			maps.push_back(m);
		}
	}
	_relink();
}

TypedArray<InputControlScheme> InputActionSet::_get_schemes() const {
	TypedArray<InputControlScheme> out;
	for (const Ref<InputControlScheme> &s : schemes) {
		out.push_back(s);
	}
	return out;
}

void InputActionSet::_set_schemes(const TypedArray<InputControlScheme> &p_schemes) {
	schemes.clear();
	for (int i = 0; i < p_schemes.size(); i++) {
		Ref<InputControlScheme> s = p_schemes[i];
		if (s.is_valid()) {
			schemes.push_back(s);
		}
	}
}

void InputActionSet::_relink() {
	for (const Ref<InputActionMap> &m : maps) {
		m->set_owner_set(this);
		m->_relink();
	}
}

Ref<InputActionMap> InputActionSet::find_action_map(const String &p_name) const {
	for (const Ref<InputActionMap> &m : maps) {
		if (m->get_map_name() == p_name) {
			return m;
		}
	}
	return Ref<InputActionMap>();
}

Ref<InputAction> InputActionSet::find_action(const String &p_path) const {
	const int slash = p_path.find_char('/');
	if (slash >= 0) {
		Ref<InputActionMap> m = find_action_map(p_path.substr(0, slash));
		return m.is_valid() ? m->find_action(p_path.substr(slash + 1)) : Ref<InputAction>();
	}
	for (const Ref<InputActionMap> &m : maps) {
		Ref<InputAction> a = m->find_action(p_path);
		if (a.is_valid()) {
			return a;
		}
	}
	return Ref<InputAction>();
}

Ref<InputControlScheme> InputActionSet::find_control_scheme(const String &p_name) const {
	for (const Ref<InputControlScheme> &s : schemes) {
		if (s->get_scheme_name() == p_name) {
			return s;
		}
	}
	return Ref<InputControlScheme>();
}

Ref<InputActionMap> InputActionSet::add_action_map(const String &p_name) {
	Ref<InputActionMap> m = find_action_map(p_name);
	if (m.is_valid()) {
		return m;
	}
	m.instantiate();
	m->set_id(make_id());
	m->set_map_name(p_name);
	maps.push_back(m);
	_relink();
	return m;
}

Ref<InputControlScheme> InputActionSet::add_control_scheme(const String &p_name, const String &p_binding_group) {
	Ref<InputControlScheme> s = find_control_scheme(p_name);
	if (s.is_valid()) {
		return s;
	}
	s.instantiate();
	s->set_scheme_name(p_name);
	s->set_binding_group(p_binding_group.is_empty() ? p_name : p_binding_group);
	schemes.push_back(s);
	return s;
}

void InputActionSet::enable() {
	_relink();
	for (const Ref<InputActionMap> &m : maps) {
		m->enable();
	}
	InputActionRunner::add(this);
}

void InputActionSet::disable() {
	for (const Ref<InputActionMap> &m : maps) {
		m->disable();
	}
	InputActionRunner::remove(this);
}

bool InputActionSet::is_enabled() const {
	for (const Ref<InputActionMap> &m : maps) {
		if (m->is_enabled()) {
			return true;
		}
	}
	return false;
}

void InputActionSet::set_devices(const PackedInt32Array &p_devices) {
	device_filter.ids.clear();
	for (int32_t d : p_devices) {
		device_filter.ids.push_back(d);
	}
}

PackedInt32Array InputActionSet::get_devices() const {
	PackedInt32Array out;
	for (int d : device_filter.ids) {
		out.push_back(d);
	}
	return out;
}

void InputActionSet::set_active_control_scheme(const String &p_name) {
	active_scheme = p_name;
}

String InputActionSet::get_active_binding_group() const {
	if (active_scheme.is_empty()) {
		return String();
	}
	Ref<InputControlScheme> s = find_control_scheme(active_scheme);
	return s.is_valid() ? s->get_binding_group() : active_scheme;
}

void InputActionSet::update(double p_delta) {
	time += p_delta;
	frame++;
	const String group = get_active_binding_group();
	for (const Ref<InputActionMap> &m : maps) {
		for (const Ref<InputAction> &a : m->get_action_list()) {
			a->_set_map(m.ptr());
			a->_update(m->get_binding_list(), device_filter, group, time, frame);
		}
	}
}

InputActionSet::~InputActionSet() {
	InputActionRunner::remove(this);
}

Ref<InputActionSet> InputActionSet::instantiate() const {
	Ref<InputActionSet> copy = from_json(to_json());
	if (copy.is_valid()) {
		copy->set_devices(get_devices());
		copy->active_scheme = active_scheme;
		copy->load_binding_overrides_from_json(save_binding_overrides_as_json(), false);
	}
	return copy;
}

// ---- Rebinding -------------------------------------------------------------------------------------------------

String InputActionSet::save_binding_overrides_as_json() const {
	Array list;
	for (const Ref<InputActionMap> &m : maps) {
		for (const Ref<InputBinding> &b : m->get_binding_list()) {
			if (!b->get_override_path().is_empty() && !b->get_id().is_empty()) {
				Dictionary d;
				d["id"] = b->get_id();
				d["path"] = b->get_override_path();
				list.push_back(d);
			}
		}
	}
	Dictionary root;
	root["bindings"] = list;
	return JSON::stringify(root, "\t", false);
}

void InputActionSet::remove_all_binding_overrides() {
	for (const Ref<InputActionMap> &m : maps) {
		for (const Ref<InputBinding> &b : m->get_binding_list()) {
			b->remove_override();
		}
	}
}

void InputActionSet::load_binding_overrides_from_json(const String &p_json, bool p_remove_existing) {
	Ref<JSON> json;
	json.instantiate();
	ERR_FAIL_COND_MSG(json->parse(p_json) != OK || json->get_data().get_type() != Variant::DICTIONARY, "InputActionSet: the binding overrides are not valid JSON.");
	if (p_remove_existing) {
		remove_all_binding_overrides();
	}
	const Array list = Dictionary(json->get_data()).get("bindings", Array());
	HashMap<String, String> by_id;
	for (int i = 0; i < list.size(); i++) {
		const Dictionary d = list[i];
		by_id[d.get("id", "")] = d.get("path", "");
	}
	for (const Ref<InputActionMap> &m : maps) {
		for (const Ref<InputBinding> &b : m->get_binding_list()) {
			HashMap<String, String>::Iterator it = by_id.find(b->get_id());
			if (it && !b->get_id().is_empty()) {
				b->set_override_path(it->value);
			}
		}
	}
}

Error InputActionSet::save_binding_overrides(const String &p_file) const {
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(p_file, FileAccess::WRITE, &err);
	ERR_FAIL_COND_V_MSG(err != OK, err, vformat("InputActionSet: cannot write '%s'.", p_file));
	file->store_string(save_binding_overrides_as_json());
	return OK;
}

Error InputActionSet::load_binding_overrides(const String &p_file) {
	if (!FileAccess::exists(p_file)) {
		return ERR_FILE_NOT_FOUND;
	}
	Error err = OK;
	const String text = FileAccess::get_file_as_string(p_file, &err);
	if (err != OK) {
		return err;
	}
	load_binding_overrides_from_json(text, true);
	return OK;
}

TypedArray<InputBinding> InputActionSet::find_bindings_with_path(const String &p_path, const String &p_group) const {
	TypedArray<InputBinding> out;
	for (const Ref<InputActionMap> &m : maps) {
		for (const Ref<InputBinding> &b : m->get_binding_list()) {
			if (!b->is_composite() && b->get_effective_path().nocasecmp_to(p_path) == 0 && b->matches_group(p_group)) {
				out.push_back(b);
			}
		}
	}
	return out;
}

// ---- JSON ------------------------------------------------------------------------------------------------------

String InputActionSet::to_json() const {
	Dictionary root;
	root["name"] = name;
	Array map_array;
	for (const Ref<InputActionMap> &m : maps) {
		Dictionary md;
		md["name"] = m->get_map_name();
		md["id"] = m->get_id();
		Array action_array;
		for (const Ref<InputAction> &a : m->get_action_list()) {
			Dictionary ad;
			ad["name"] = a->get_action_name();
			static const char *type_names[] = { "Value", "Button", "PassThrough" };
			ad["type"] = type_names[CLAMP((int)a->get_type(), 0, 2)];
			ad["id"] = a->get_id();
			ad["expectedControlType"] = a->get_expected_control_type();
			ad["processors"] = a->get_processors();
			ad["interactions"] = a->get_interactions();
			action_array.push_back(ad);
		}
		md["actions"] = action_array;
		Array binding_array;
		for (const Ref<InputBinding> &b : m->get_binding_list()) {
			Dictionary bd;
			bd["name"] = b->get_binding_name();
			bd["id"] = b->get_id();
			bd["path"] = b->get_control_path();
			bd["interactions"] = b->get_interactions();
			bd["processors"] = b->get_processors();
			bd["groups"] = b->get_groups();
			bd["action"] = b->get_action();
			bd["isComposite"] = b->is_composite();
			bd["isPartOfComposite"] = b->is_part_of_composite();
			binding_array.push_back(bd);
		}
		md["bindings"] = binding_array;
		map_array.push_back(md);
	}
	root["maps"] = map_array;
	Array scheme_array;
	for (const Ref<InputControlScheme> &s : schemes) {
		Dictionary sd;
		sd["name"] = s->get_scheme_name();
		sd["bindingGroup"] = s->get_binding_group();
		Array device_array;
		TypedArray<Dictionary> devs = s->get_devices();
		for (int i = 0; i < devs.size(); i++) {
			Dictionary d = devs[i];
			Dictionary out;
			out["devicePath"] = d.get("device_path", "");
			out["isOptional"] = d.get("optional", false);
			out["isOR"] = d.get("or", false);
			device_array.push_back(out);
		}
		sd["devices"] = device_array;
		scheme_array.push_back(sd);
	}
	root["controlSchemes"] = scheme_array;
	return JSON::stringify(root, "\t", false);
}

Ref<InputActionSet> InputActionSet::from_json(const String &p_json) {
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(p_json) != OK || json->get_data().get_type() != Variant::DICTIONARY) {
		ERR_PRINT("InputActionSet: the text is not valid JSON.");
		return Ref<InputActionSet>();
	}
	const Dictionary root = json->get_data();
	Ref<InputActionSet> set;
	set.instantiate();
	set->set_set_name(root.get("name", ""));

	const Array map_array = root.get("maps", Array());
	for (int i = 0; i < map_array.size(); i++) {
		if (map_array[i].get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary md = map_array[i];
		Ref<InputActionMap> m;
		m.instantiate();
		m->set_map_name(md.get("name", ""));
		m->set_id(md.get("id", make_id()));
		const Array action_array = md.get("actions", Array());
		TypedArray<InputAction> actions;
		for (int j = 0; j < action_array.size(); j++) {
			const Dictionary ad = action_array[j];
			Ref<InputAction> a;
			a.instantiate();
			a->set_action_name(ad.get("name", ""));
			a->set_id(ad.get("id", make_id()));
			const String type = String(ad.get("type", "Value")).to_lower();
			a->set_type(type == "button" ? InputAction::TYPE_BUTTON : type == "passthrough" ? InputAction::TYPE_PASS_THROUGH
																							: InputAction::TYPE_VALUE);
			a->set_expected_control_type(ad.get("expectedControlType", ""));
			a->set_processors(ad.get("processors", ""));
			a->set_interactions(ad.get("interactions", ""));
			actions.push_back(a);
		}
		m->_set_actions(actions);
		const Array binding_array = md.get("bindings", Array());
		TypedArray<InputBinding> bindings;
		for (int j = 0; j < binding_array.size(); j++) {
			const Dictionary bd = binding_array[j];
			Ref<InputBinding> b;
			b.instantiate();
			b->set_binding_name(bd.get("name", ""));
			b->set_id(bd.get("id", make_id()));
			b->set_control_path(bd.get("path", ""));
			b->set_interactions(bd.get("interactions", ""));
			b->set_processors(bd.get("processors", ""));
			b->set_groups(bd.get("groups", ""));
			b->set_action(bd.get("action", ""));
			b->set_composite(bd.get("isComposite", false));
			b->set_part_of_composite(bd.get("isPartOfComposite", false));
			bindings.push_back(b);
		}
		m->_set_bindings(bindings);
		set->maps.push_back(m);
	}
	set->_relink();

	const Array scheme_array = root.get("controlSchemes", Array());
	for (int i = 0; i < scheme_array.size(); i++) {
		const Dictionary sd = scheme_array[i];
		Ref<InputControlScheme> s;
		s.instantiate();
		s->set_scheme_name(sd.get("name", ""));
		s->set_binding_group(sd.get("bindingGroup", ""));
		TypedArray<Dictionary> devices;
		const Array device_array = sd.get("devices", Array());
		for (int j = 0; j < device_array.size(); j++) {
			const Dictionary dd = device_array[j];
			Dictionary d;
			d["device_path"] = dd.get("devicePath", "");
			d["optional"] = dd.get("isOptional", false);
			d["or"] = dd.get("isOR", false);
			devices.push_back(d);
		}
		s->set_devices(devices);
		set->schemes.push_back(s);
	}
	return set;
}

// ---- Runner ----------------------------------------------------------------------------------------------------

namespace {
Vector<InputActionSet *> &enabled_sets() {
	static Vector<InputActionSet *> sets;
	return sets;
}
} // namespace

void InputActionRunner::add(InputActionSet *p_set) {
	// The host node runs the sets, it exists only once something needs it.
	InputManager::request_activation();
	if (!enabled_sets().has(p_set)) {
		enabled_sets().push_back(p_set);
	}
}

void InputActionRunner::remove(InputActionSet *p_set) {
	const int index = enabled_sets().find(p_set);
	if (index >= 0) {
		enabled_sets().remove_at(index);
	}
}

void InputActionRunner::update_all(double p_delta) {
	// Copy: a callback may enable or disable sets.
	const Vector<InputActionSet *> sets = enabled_sets();
	for (InputActionSet *set : sets) {
		if (enabled_sets().has(set)) {
			set->update(p_delta);
		}
	}
}
