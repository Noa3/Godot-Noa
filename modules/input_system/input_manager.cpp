/**************************************************************************/
/*  input_manager.cpp                                                     */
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

#include "input_manager.h"

#include "input_actions.h"
#include "input_rebinding.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/io/resource_loader.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

namespace {

enum QueryMode {
	QUERY_HELD,
	QUERY_DOWN,
	QUERY_UP,
};

Dictionary make_axis(const String &p_name, const String &p_negative, const String &p_positive, const String &p_alt_negative, const String &p_alt_positive, float p_gravity, float p_dead, float p_sensitivity, bool p_snap, bool p_invert, int p_type, int p_axis, int p_joy = 0) {
	Dictionary d;
	d["name"] = p_name;
	d["descriptive_name"] = "";
	d["descriptive_negative_name"] = "";
	d["negative_button"] = p_negative;
	d["positive_button"] = p_positive;
	d["alt_negative_button"] = p_alt_negative;
	d["alt_positive_button"] = p_alt_positive;
	d["gravity"] = p_gravity;
	d["dead"] = p_dead;
	d["sensitivity"] = p_sensitivity;
	d["snap"] = p_snap;
	d["invert"] = p_invert;
	d["type"] = p_type;
	d["axis"] = p_axis;
	d["joy_num"] = p_joy;
	return d;
}

InputButtonRef ref_from_value(const Variant &p_value) {
	return InputButtonRef::parse(String(p_value));
}

bool idle_in_physics() {
	Engine *engine = Engine::get_singleton();
	return engine && engine->is_in_physics_frame();
}

InputManagerHost *host = nullptr;

void idle_end_frame() {
	if (idle_in_physics()) {
		return;
	}
	InputManager *manager = InputManager::get_singleton();
	SceneTree *tree = SceneTree::get_singleton();
	if (!manager || !tree) {
		return;
	}
	const bool editor = Engine::get_singleton()->is_editor_hint();
	if (!manager->_is_active()) {
		// Nothing asked for the manager yet: no node, no axis steps. A project that names an actions asset
		// wants it enabled from the first frame on, so that alone counts as use (checked once).
		static bool project_actions_checked = false;
		if (editor || project_actions_checked) {
			return;
		}
		project_actions_checked = true;
		if (String(GLOBAL_GET("input_actions/project_actions")).is_empty()) {
			return;
		}
		manager->_activate();
	}
	if (!host && !editor && tree->get_root()) {
		host = memnew(InputManagerHost);
		tree->get_root()->add_child(host, false, Node::INTERNAL_MODE_BACK);
	}
	if (!editor) {
		manager->_enable_project_actions();
	}
	manager->_end_frame_measured();
}

} // namespace

void InputManagerHost::input(const Ref<InputEvent> &p_event) {
	// A rebinding in progress takes the event; nobody else should act on the key the player picked.
	if (InputRebindOperation::_dispatch(p_event)) {
		if (get_viewport()) {
			get_viewport()->set_input_as_handled();
		}
		return;
	}
	if (InputManager::get_singleton()) {
		InputManager::get_singleton()->_on_input_event(p_event);
	}
}

void InputManagerHost::_notification(int p_what) {
	if (p_what == NOTIFICATION_PROCESS) {
		// First thing in the frame, so the actions are current for every other node.
		InputActionRunner::update_all(get_process_delta_time());
	}
}

InputManagerHost::InputManagerHost() {
	set_name("InputManagerHost");
	set_process_mode(PROCESS_MODE_ALWAYS);
	set_process_input(true);
	set_process_priority(INT32_MIN);
	set_process(true);
}

// ---------------------------------------------------------------------------------------------------------------

Array InputManager::get_default_axes() {
	Array a;
	// Names and values of the classic default setup, so projects that never changed them behave as expected.
	a.push_back(make_axis("Horizontal", "left", "right", "a", "d", 3, 0.001f, 3, true, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Vertical", "down", "up", "s", "w", 3, 0.001f, 3, true, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Fire1", "", "left ctrl", "", "mouse 0", 1000, 0.001f, 1000, false, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Fire2", "", "left alt", "", "mouse 1", 1000, 0.001f, 1000, false, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Fire3", "", "left shift", "", "mouse 2", 1000, 0.001f, 1000, false, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Jump", "", "space", "", "", 1000, 0.001f, 1000, false, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Mouse X", "", "", "", "", 0, 0, 0.1f, false, false, AXIS_TYPE_MOUSE_MOVEMENT, 0));
	a.push_back(make_axis("Mouse Y", "", "", "", "", 0, 0, 0.1f, false, false, AXIS_TYPE_MOUSE_MOVEMENT, 1));
	a.push_back(make_axis("Mouse ScrollWheel", "", "", "", "", 0, 0, 0.1f, false, false, AXIS_TYPE_MOUSE_MOVEMENT, 2));
	a.push_back(make_axis("Horizontal", "", "", "", "", 0, 0.19f, 1, false, false, AXIS_TYPE_JOYSTICK, 0));
	a.push_back(make_axis("Vertical", "", "", "", "", 0, 0.19f, 1, false, true, AXIS_TYPE_JOYSTICK, 1));
	a.push_back(make_axis("Fire1", "", "joystick button 0", "", "", 1000, 0.001f, 1000, false, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Fire2", "", "joystick button 1", "", "", 1000, 0.001f, 1000, false, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Fire3", "", "joystick button 2", "", "", 1000, 0.001f, 1000, false, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Jump", "", "joystick button 3", "", "", 1000, 0.001f, 1000, false, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Submit", "", "return", "", "joystick button 0", 1000, 0.001f, 1000, false, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Submit", "", "enter", "", "space", 1000, 0.001f, 1000, false, false, AXIS_TYPE_BUTTONS, 0));
	a.push_back(make_axis("Cancel", "", "escape", "", "joystick button 1", 1000, 0.001f, 1000, false, false, AXIS_TYPE_BUTTONS, 0));
	return a;
}

void InputManager::register_settings() {
	GLOBAL_DEF(PropertyInfo(Variant::STRING, "input_actions/project_actions", PROPERTY_HINT_FILE, "*.inputactions"), "");
	GLOBAL_DEF(PropertyInfo(Variant::ARRAY, "input_manager/axes"), get_default_axes());
}

void InputManager::install_runtime_hook() {
	SceneTree::add_idle_callback(&idle_end_frame);
}

void InputManager::request_activation() {
	if (singleton) {
		singleton->_activate();
	}
}

InputManager::Axis InputManager::_axis_from_dictionary(const Dictionary &p_dict) {
	Axis a;
	a.name = p_dict.get("name", "");
	a.negative = ref_from_value(p_dict.get("negative_button", ""));
	a.positive = ref_from_value(p_dict.get("positive_button", ""));
	a.alt_negative = ref_from_value(p_dict.get("alt_negative_button", ""));
	a.alt_positive = ref_from_value(p_dict.get("alt_positive_button", ""));
	a.gravity = p_dict.get("gravity", 0.0f);
	a.dead = p_dict.get("dead", 0.001f);
	a.sensitivity = p_dict.get("sensitivity", 1.0f);
	a.snap = p_dict.get("snap", false);
	a.invert = p_dict.get("invert", false);
	a.type = CLAMP((int)p_dict.get("type", 0), 0, 2);
	a.axis = p_dict.get("axis", 0);
	a.joy_num = MAX(0, (int)p_dict.get("joy_num", 0));
	return a;
}

void InputManager::_parse_axes(const Array &p_axes) {
	axes.clear();
	axes_source = p_axes.duplicate(true);
	for (int i = 0; i < p_axes.size(); i++) {
		if (p_axes[i].get_type() != Variant::DICTIONARY) {
			continue;
		}
		Axis a = _axis_from_dictionary(p_axes[i]);
		if (!a.name.is_empty()) {
			axes.push_back(a);
		}
	}
}

void InputManager::_ensure_loaded() {
	if (loaded) {
		return;
	}
	loaded = true;
	Variant setting = ProjectSettings::get_singleton()->has_setting("input_manager/axes") ? GLOBAL_GET("input_manager/axes") : Variant(get_default_axes());
	_parse_axes(setting.get_type() == Variant::ARRAY ? Array(setting) : get_default_axes());
}

Array InputManager::get_axes() {
	_ensure_loaded();
	return axes_source.duplicate(true);
}

void InputManager::set_axes(const Array &p_axes) {
	_activate();
	loaded = true;
	_parse_axes(p_axes);
}

void InputManager::reset_axes() {
	_ensure_loaded();
	for (int i = 0; i < axes.size(); i++) {
		Axis &a = axes.write[i];
		a.value = 0;
		a.raw = 0;
		a.active = false;
		a.prev_active = false;
	}
}

// ---- Reading the state -----------------------------------------------------------------------------------------

const Vector<int> &InputManager::_connected_pads() const {
	// A pad that connects in the middle of a frame is seen from the next frame on.
	if (pads_frame != frame) {
		pads_frame = frame;
		pads_cache.clear();
		const TypedArray<int> pads = Input::get_singleton()->get_connected_joypads();
		for (int i = 0; i < pads.size(); i++) {
			pads_cache.push_back(pads[i]);
		}
	}
	return pads_cache;
}

bool InputManager::_is_held(const InputButtonRef &p_ref) const {
	Input *input = Input::get_singleton();
	if (!input) {
		return false;
	}
	switch (p_ref.kind) {
		case InputButtonRef::KEY:
			return input->is_key_pressed(p_ref.key);
		case InputButtonRef::MOUSE:
			return input->is_mouse_button_pressed(p_ref.mouse);
		case InputButtonRef::JOY_BUTTON: {
			if (p_ref.joy_number > 0) {
				return input->is_joy_button_pressed(p_ref.joy_number - 1, p_ref.joy_button);
			}
			for (const int pad : _connected_pads()) {
				if (input->is_joy_button_pressed(pad, p_ref.joy_button)) {
					return true;
				}
			}
			return false;
		}
		default:
			return false;
	}
}

bool InputManager::_pressed_this_frame(const InputButtonRef &p_ref) const {
	if (!p_ref.is_valid()) {
		return false;
	}
	const uint64_t *at = pressed_at.getptr(p_ref.get_id(p_ref.joy_number));
	return at && *at == frame;
}

bool InputManager::_released_this_frame(const InputButtonRef &p_ref) const {
	if (!p_ref.is_valid()) {
		return false;
	}
	const uint64_t *at = released_at.getptr(p_ref.get_id(p_ref.joy_number));
	return at && *at == frame;
}

float InputManager::_joystick_value(int p_device, int p_axis) {
	Input *input = Input::get_singleton();
	switch (p_axis) {
		case 0:
			return input->get_joy_axis(p_device, JoyAxis::LEFT_X);
		case 1:
			return input->get_joy_axis(p_device, JoyAxis::LEFT_Y);
		case 2:
			// Both triggers on one axis, as the classic Windows layout has it.
			return input->get_joy_axis(p_device, JoyAxis::TRIGGER_RIGHT) - input->get_joy_axis(p_device, JoyAxis::TRIGGER_LEFT);
		case 3:
			return input->get_joy_axis(p_device, JoyAxis::RIGHT_X);
		case 4:
			return input->get_joy_axis(p_device, JoyAxis::RIGHT_Y);
		case 5:
			return (input->is_joy_button_pressed(p_device, JoyButton::DPAD_RIGHT) ? 1.0f : 0.0f) - (input->is_joy_button_pressed(p_device, JoyButton::DPAD_LEFT) ? 1.0f : 0.0f);
		case 6:
			return (input->is_joy_button_pressed(p_device, JoyButton::DPAD_UP) ? 1.0f : 0.0f) - (input->is_joy_button_pressed(p_device, JoyButton::DPAD_DOWN) ? 1.0f : 0.0f);
		case 8:
			return input->get_joy_axis(p_device, JoyAxis::TRIGGER_LEFT);
		case 9:
			return input->get_joy_axis(p_device, JoyAxis::TRIGGER_RIGHT);
		default:
			return 0;
	}
}

float InputManager::_read_joystick(const Axis &p_axis) const {
	Input *input = Input::get_singleton();
	if (!input) {
		return 0;
	}
	if (p_axis.joy_num > 0) {
		return _joystick_value(p_axis.joy_num - 1, p_axis.axis) * p_axis.sensitivity;
	}
	float best = 0;
	for (const int pad : _connected_pads()) {
		const float v = _joystick_value(pad, p_axis.axis);
		if (Math::abs(v) > Math::abs(best)) {
			best = v;
		}
	}
	return best * p_axis.sensitivity;
}

void InputManager::_update_axes() {
	_ensure_loaded();
	if (updated_frame == frame) {
		return;
	}
	updated_frame = frame;
	const float dt = (float)frame_dt;
	for (int i = 0; i < axes.size(); i++) {
		Axis &a = axes.write[i];
		a.prev_active = a.active;
		switch (a.type) {
			case AXIS_TYPE_MOUSE_MOVEMENT: {
				a.raw = a.value = _mouse_value(a);
				a.active = Math::abs(a.raw) > 0.5f;
			} break;
			case AXIS_TYPE_JOYSTICK: {
				a.raw = a.value = _read_joystick(a);
				a.active = Math::abs(a.raw) > 0.5f;
			} break;
			default: {
				const bool neg = _is_held(a.negative) || _is_held(a.alt_negative);
				const bool pos = _is_held(a.positive) || _is_held(a.alt_positive);
				const float target = (pos ? 1.0f : 0.0f) - (neg ? 1.0f : 0.0f);
				a.raw = target;
				a.active = pos;
				if (target != 0) {
					if (a.snap && a.value != 0 && SIGN(a.value) != SIGN(target)) {
						a.value = 0;
					}
					a.value = Math::move_toward(a.value, target, a.sensitivity * dt);
				} else {
					a.value = Math::move_toward(a.value, 0.0f, a.gravity * dt);
				}
			} break;
		}
	}
}

float InputManager::_mouse_value(const Axis &p_axis) const {
	float v = 0;
	if (p_axis.axis == 0) {
		v = mouse_delta.x;
	} else if (p_axis.axis == 1) {
		// Moving the mouse up is positive.
		v = -mouse_delta.y;
	} else if (p_axis.axis == 2) {
		v = scroll_delta.y;
	}
	return v * p_axis.sensitivity;
}

float InputManager::_axis_output(const Axis &p_axis, bool p_raw) const {
	// Mouse and stick are read when asked for, so an event that arrives later in the frame is not missed.
	float v = p_raw ? p_axis.raw : p_axis.value;
	if (p_axis.type == AXIS_TYPE_MOUSE_MOVEMENT) {
		v = _mouse_value(p_axis);
	} else if (p_axis.type == AXIS_TYPE_JOYSTICK) {
		v = _read_joystick(p_axis);
	}
	if (p_axis.type != AXIS_TYPE_MOUSE_MOVEMENT && Math::abs(v) < p_axis.dead) {
		v = 0;
	}
	return p_axis.invert ? -v : v;
}

bool InputManager::_find_axes(const String &p_name, Vector<int> &r_indices) {
	_activate();
	_update_axes();
	for (int i = 0; i < axes.size(); i++) {
		if (axes[i].name == p_name) {
			r_indices.push_back(i);
		}
	}
	return !r_indices.is_empty();
}

void InputManager::_report_unknown(const String &p_name) {
	if (reported_unknown.has(p_name)) {
		return;
	}
	reported_unknown.insert(p_name);
	WARN_PRINT(vformat("InputManager: no axis or input action named \"%s\". Add it in Project Settings > Input Manager > Axes.", p_name));
}

float InputManager::get_axis(const String &p_name) {
	Vector<int> found;
	if (_find_axes(p_name, found)) {
		float best = 0;
		for (int i : found) {
			const float v = _axis_output(axes[i], false);
			if (Math::abs(v) > Math::abs(best)) {
				best = v;
			}
		}
		return best;
	}
	if (InputMap::get_singleton() && InputMap::get_singleton()->has_action(p_name)) {
		return Input::get_singleton()->get_action_strength(p_name);
	}
	_report_unknown(p_name);
	return 0;
}

float InputManager::get_axis_raw(const String &p_name) {
	Vector<int> found;
	if (_find_axes(p_name, found)) {
		float best = 0;
		for (int i : found) {
			const float v = _axis_output(axes[i], true);
			if (Math::abs(v) > Math::abs(best)) {
				best = v;
			}
		}
		return best;
	}
	if (InputMap::get_singleton() && InputMap::get_singleton()->has_action(p_name)) {
		return Input::get_singleton()->get_action_raw_strength(p_name);
	}
	_report_unknown(p_name);
	return 0;
}

bool InputManager::has_axis(const String &p_name) {
	_ensure_loaded();
	for (const Axis &a : axes) {
		if (a.name == p_name) {
			return true;
		}
	}
	return false;
}

PackedStringArray InputManager::get_axis_names() {
	_ensure_loaded();
	PackedStringArray names;
	for (const Axis &a : axes) {
		if (!names.has(a.name)) {
			names.push_back(a.name);
		}
	}
	return names;
}

bool InputManager::_query_button(const String &p_name, int p_mode) {
	Vector<int> found;
	if (_find_axes(p_name, found)) {
		for (int i : found) {
			const Axis &a = axes[i];
			if (a.type == AXIS_TYPE_BUTTONS) {
				switch (p_mode) {
					case QUERY_HELD:
						if (_is_held(a.positive) || _is_held(a.alt_positive)) {
							return true;
						}
						break;
					case QUERY_DOWN:
						if (_pressed_this_frame(a.positive) || _pressed_this_frame(a.alt_positive)) {
							return true;
						}
						break;
					default:
						if (_released_this_frame(a.positive) || _released_this_frame(a.alt_positive)) {
							return true;
						}
						break;
				}
			} else {
				// Sticks and the mouse count as a button when pushed far enough.
				switch (p_mode) {
					case QUERY_HELD:
						if (Math::abs(_axis_output(a, true)) > 0.5f) {
							return true;
						}
						break;
					case QUERY_DOWN:
						if (a.active && !a.prev_active) {
							return true;
						}
						break;
					default:
						if (!a.active && a.prev_active) {
							return true;
						}
						break;
				}
			}
		}
		return false;
	}
	if (InputMap::get_singleton() && InputMap::get_singleton()->has_action(p_name)) {
		Input *input = Input::get_singleton();
		switch (p_mode) {
			case QUERY_HELD:
				return input->is_action_pressed(p_name);
			case QUERY_DOWN:
				return input->is_action_just_pressed(p_name);
			default:
				return input->is_action_just_released(p_name);
		}
	}
	_report_unknown(p_name);
	return false;
}

bool InputManager::get_button(const String &p_name) {
	return _query_button(p_name, QUERY_HELD);
}

bool InputManager::get_button_down(const String &p_name) {
	return _query_button(p_name, QUERY_DOWN);
}

bool InputManager::get_button_up(const String &p_name) {
	return _query_button(p_name, QUERY_UP);
}

bool InputManager::_get_key_ref(const InputButtonRef &p_ref, int p_mode) {
	_activate();
	switch (p_mode) {
		case QUERY_HELD:
			return _is_held(p_ref);
		case QUERY_DOWN:
			return _pressed_this_frame(p_ref);
		default:
			return _released_this_frame(p_ref);
	}
}

bool InputManager::get_key(Key p_key) {
	return _get_key_ref(InputButtonRef::from_key(p_key), QUERY_HELD);
}

bool InputManager::get_key_down(Key p_key) {
	return _get_key_ref(InputButtonRef::from_key(p_key), QUERY_DOWN);
}

bool InputManager::get_key_up(Key p_key) {
	return _get_key_ref(InputButtonRef::from_key(p_key), QUERY_UP);
}

bool InputManager::_query_key_name(const String &p_name, int p_mode) {
	const InputButtonRef ref = InputButtonRef::parse(p_name);
	if (!ref.is_valid()) {
		_report_unknown(p_name);
		return false;
	}
	return _get_key_ref(ref, p_mode);
}

bool InputManager::get_key_by_name(const String &p_name) {
	return _query_key_name(p_name, QUERY_HELD);
}

bool InputManager::get_key_down_by_name(const String &p_name) {
	return _query_key_name(p_name, QUERY_DOWN);
}

bool InputManager::get_key_up_by_name(const String &p_name) {
	return _query_key_name(p_name, QUERY_UP);
}

bool InputManager::_query_mouse(int p_button, int p_mode) {
	const InputButtonRef ref = InputButtonRef::parse("mouse " + String::num_int64(p_button));
	return ref.is_valid() && _get_key_ref(ref, p_mode);
}

bool InputManager::get_mouse_button(int p_button) {
	return _query_mouse(p_button, QUERY_HELD);
}

bool InputManager::get_mouse_button_down(int p_button) {
	return _query_mouse(p_button, QUERY_DOWN);
}

bool InputManager::get_mouse_button_up(int p_button) {
	return _query_mouse(p_button, QUERY_UP);
}

bool InputManager::is_any_key_pressed() const {
	return Input::get_singleton() && Input::get_singleton()->is_anything_pressed();
}

bool InputManager::is_any_key_down() const {
	_activate();
	return any_pressed_at == frame;
}

Vector2 InputManager::get_mouse_delta() {
	_activate();
	return mouse_delta;
}

Vector2 InputManager::get_mouse_scroll_delta() {
	_activate();
	return scroll_delta;
}

PackedStringArray InputManager::get_joystick_names() const {
	PackedStringArray names;
	Input *input = Input::get_singleton();
	if (!input) {
		return names;
	}
	TypedArray<int> pads = input->get_connected_joypads();
	int highest = -1;
	for (int i = 0; i < pads.size(); i++) {
		highest = MAX(highest, (int)pads[i]);
	}
	for (int i = 0; i <= highest; i++) {
		names.push_back(input->get_connected_joypads().has(i) ? input->get_joy_name(i) : String());
	}
	return names;
}

Ref<InputActionSet> InputManager::get_project_actions() {
	if (!project_actions_loaded) {
		project_actions_loaded = true;
		const String path = GLOBAL_GET("input_actions/project_actions");
		if (!path.is_empty()) {
			project_actions = ResourceLoader::load(path, "InputActionSet");
			if (project_actions.is_null()) {
				WARN_PRINT(vformat("InputManager: could not load the project actions \"%s\".", path));
			}
		}
	}
	return project_actions;
}

void InputManager::_enable_project_actions() {
	if (project_actions_enabled) {
		return;
	}
	project_actions_enabled = true;
	Ref<InputActionSet> actions = get_project_actions();
	if (actions.is_valid()) {
		actions->enable();
	}
}

// ---- Events and frames -----------------------------------------------------------------------------------------

void InputManager::_record(uint64_t p_id, bool p_pressed) {
	if (p_pressed) {
		pressed_at[p_id] = frame;
		any_pressed_at = frame;
	} else {
		released_at[p_id] = frame;
	}
}

void InputManager::_on_input_event(const Ref<InputEvent> &p_event) {
	Ref<InputEventKey> key = p_event;
	if (key.is_valid()) {
		if (!key->is_echo()) {
			Key code = key->get_keycode();
			if (code == Key::NONE) {
				code = key->get_physical_keycode();
			}
			_record(InputButtonRef::from_key(code).get_id(0), key->is_pressed());
		}
		return;
	}
	Ref<InputEventMouseButton> mouse = p_event;
	if (mouse.is_valid()) {
		const MouseButton button = mouse->get_button_index();
		const float factor = mouse->get_factor();
		switch (button) {
			case MouseButton::WHEEL_UP:
				if (mouse->is_pressed()) {
					scroll_delta.y += factor;
				}
				break;
			case MouseButton::WHEEL_DOWN:
				if (mouse->is_pressed()) {
					scroll_delta.y -= factor;
				}
				break;
			case MouseButton::WHEEL_LEFT:
				if (mouse->is_pressed()) {
					scroll_delta.x -= factor;
				}
				break;
			case MouseButton::WHEEL_RIGHT:
				if (mouse->is_pressed()) {
					scroll_delta.x += factor;
				}
				break;
			default: {
				InputButtonRef ref;
				ref.kind = InputButtonRef::MOUSE;
				ref.mouse = button;
				_record(ref.get_id(0), mouse->is_pressed());
			} break;
		}
		return;
	}
	Ref<InputEventMouseMotion> motion = p_event;
	if (motion.is_valid()) {
		mouse_delta += motion->get_relative_screen_position();
		return;
	}
	Ref<InputEventScreenTouch> touch = p_event;
	if (touch.is_valid()) {
		if (touch->get_index() == 0) {
			touch_pressed = touch->is_pressed();
			touch_position = touch->get_position();
		}
		return;
	}
	Ref<InputEventScreenDrag> drag = p_event;
	if (drag.is_valid()) {
		if (drag->get_index() == 0) {
			touch_position = drag->get_position();
			touch_delta += drag->get_relative();
		}
		return;
	}
	Ref<InputEventJoypadButton> joy = p_event;
	if (joy.is_valid()) {
		InputButtonRef ref;
		ref.kind = InputButtonRef::JOY_BUTTON;
		ref.joy_button = joy->get_button_index();
		// Once for "any gamepad", once for this one (the numbers start at 1).
		_record(ref.get_id(0), joy->is_pressed());
		_record(ref.get_id(joy->get_device() + 1), joy->is_pressed());
	}
}

void InputManager::_end_frame(double p_delta) {
	frame_dt = p_delta;
	// Every frame takes one step, also when nothing asked for an axis, so smoothing and edges stay consistent.
	_update_axes();
	mouse_delta = Vector2();
	scroll_delta = Vector2();
	touch_delta = Vector2();
	frame++;
}

void InputManager::_end_frame_measured() {
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	double dt = 1.0 / 60.0;
	if (last_tick_usec != 0) {
		dt = CLAMP((double)(now - last_tick_usec) / 1000000.0, 0.0, 0.25);
	}
	last_tick_usec = now;
	_end_frame(dt);
}

// ---- Binding ---------------------------------------------------------------------------------------------------

void InputManager::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_axis", "axis_name"), &InputManager::get_axis);
	ClassDB::bind_method(D_METHOD("get_axis_raw", "axis_name"), &InputManager::get_axis_raw);
	ClassDB::bind_method(D_METHOD("has_axis", "axis_name"), &InputManager::has_axis);
	ClassDB::bind_method(D_METHOD("get_axis_names"), &InputManager::get_axis_names);
	ClassDB::bind_method(D_METHOD("get_axes"), &InputManager::get_axes);
	ClassDB::bind_method(D_METHOD("set_axes", "axes"), &InputManager::set_axes);
	ClassDB::bind_method(D_METHOD("reset_axes"), &InputManager::reset_axes);
	ClassDB::bind_static_method("InputManager", D_METHOD("get_default_axes"), &InputManager::get_default_axes);

	ClassDB::bind_method(D_METHOD("get_button", "button_name"), &InputManager::get_button);
	ClassDB::bind_method(D_METHOD("get_button_down", "button_name"), &InputManager::get_button_down);
	ClassDB::bind_method(D_METHOD("get_button_up", "button_name"), &InputManager::get_button_up);

	ClassDB::bind_method(D_METHOD("get_key", "key"), &InputManager::get_key);
	ClassDB::bind_method(D_METHOD("get_key_down", "key"), &InputManager::get_key_down);
	ClassDB::bind_method(D_METHOD("get_key_up", "key"), &InputManager::get_key_up);
	ClassDB::bind_method(D_METHOD("get_key_by_name", "key_name"), &InputManager::get_key_by_name);
	ClassDB::bind_method(D_METHOD("get_key_down_by_name", "key_name"), &InputManager::get_key_down_by_name);
	ClassDB::bind_method(D_METHOD("get_key_up_by_name", "key_name"), &InputManager::get_key_up_by_name);
	ClassDB::bind_method(D_METHOD("get_mouse_button", "button"), &InputManager::get_mouse_button);
	ClassDB::bind_method(D_METHOD("get_mouse_button_down", "button"), &InputManager::get_mouse_button_down);
	ClassDB::bind_method(D_METHOD("get_mouse_button_up", "button"), &InputManager::get_mouse_button_up);
	ClassDB::bind_method(D_METHOD("is_any_key_pressed"), &InputManager::is_any_key_pressed);
	ClassDB::bind_method(D_METHOD("is_any_key_down"), &InputManager::is_any_key_down);
	ClassDB::bind_method(D_METHOD("get_mouse_delta"), &InputManager::get_mouse_delta);
	ClassDB::bind_method(D_METHOD("get_mouse_scroll_delta"), &InputManager::get_mouse_scroll_delta);
	ClassDB::bind_method(D_METHOD("get_joystick_names"), &InputManager::get_joystick_names);
	ClassDB::bind_method(D_METHOD("get_project_actions"), &InputManager::get_project_actions);

	BIND_ENUM_CONSTANT(AXIS_TYPE_BUTTONS);
	BIND_ENUM_CONSTANT(AXIS_TYPE_MOUSE_MOVEMENT);
	BIND_ENUM_CONSTANT(AXIS_TYPE_JOYSTICK);
}

InputManager::InputManager() {
	// Tests make their own instances; the one the module registered stays the singleton.
	if (!singleton) {
		singleton = this;
	}
}

InputManager::~InputManager() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
