/**************************************************************************/
/*  input_player.cpp                                                      */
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

#include "input_player.h"

#include "input_manager.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"

namespace {

String snake_case(const String &p_name) {
	String out;
	for (int i = 0; i < p_name.length(); i++) {
		const char32_t c = p_name[i];
		if (c == ' ' || c == '-') {
			out += "_";
			continue;
		}
		const bool upper = c >= 'A' && c <= 'Z';
		if (upper && i > 0 && p_name[i - 1] != ' ' && !(p_name[i - 1] >= 'A' && p_name[i - 1] <= 'Z')) {
			out += "_";
		}
		out += upper ? String::chr(c + 32) : String::chr(c);
	}
	return out;
}

} // namespace

// ---- InputPlayer -----------------------------------------------------------------------------------------------

void InputPlayer::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_actions", "actions"), &InputPlayer::set_actions);
	ClassDB::bind_method(D_METHOD("get_actions"), &InputPlayer::get_actions);
	ClassDB::bind_method(D_METHOD("get_runtime_actions"), &InputPlayer::get_runtime_actions);
	ClassDB::bind_method(D_METHOD("set_default_action_map", "name"), &InputPlayer::set_default_action_map);
	ClassDB::bind_method(D_METHOD("get_default_action_map"), &InputPlayer::get_default_action_map);
	ClassDB::bind_method(D_METHOD("set_default_control_scheme", "name"), &InputPlayer::set_default_control_scheme);
	ClassDB::bind_method(D_METHOD("get_default_control_scheme"), &InputPlayer::get_default_control_scheme);
	ClassDB::bind_method(D_METHOD("set_auto_switch_control_schemes", "enable"), &InputPlayer::set_auto_switch_control_schemes);
	ClassDB::bind_method(D_METHOD("get_auto_switch_control_schemes"), &InputPlayer::get_auto_switch_control_schemes);
	ClassDB::bind_method(D_METHOD("set_notification_behavior", "behavior"), &InputPlayer::set_notification_behavior);
	ClassDB::bind_method(D_METHOD("get_notification_behavior"), &InputPlayer::get_notification_behavior);
	ClassDB::bind_method(D_METHOD("find_action", "path"), &InputPlayer::find_action);
	ClassDB::bind_method(D_METHOD("switch_current_action_map", "name"), &InputPlayer::switch_current_action_map);
	ClassDB::bind_method(D_METHOD("get_current_action_map"), &InputPlayer::get_current_action_map);
	ClassDB::bind_method(D_METHOD("switch_control_scheme", "name", "devices"), &InputPlayer::switch_control_scheme, DEFVAL(PackedInt32Array()));
	ClassDB::bind_method(D_METHOD("get_current_control_scheme"), &InputPlayer::get_current_control_scheme);
	ClassDB::bind_method(D_METHOD("activate_input"), &InputPlayer::activate_input);
	ClassDB::bind_method(D_METHOD("deactivate_input"), &InputPlayer::deactivate_input);
	ClassDB::bind_method(D_METHOD("is_input_active"), &InputPlayer::is_input_active);
	ClassDB::bind_method(D_METHOD("set_devices", "devices"), &InputPlayer::set_devices);
	ClassDB::bind_method(D_METHOD("get_devices"), &InputPlayer::get_devices);
	ClassDB::bind_method(D_METHOD("set_devices_locked", "locked"), &InputPlayer::set_devices_locked);
	ClassDB::bind_method(D_METHOD("are_devices_locked"), &InputPlayer::are_devices_locked);
	ClassDB::bind_method(D_METHOD("set_player_index", "index"), &InputPlayer::set_player_index);
	ClassDB::bind_method(D_METHOD("get_player_index"), &InputPlayer::get_player_index);
	ClassDB::bind_static_method("InputPlayer", D_METHOD("find_player_for_device", "device"), &InputPlayer::find_player_for_device);
	ClassDB::bind_static_method("InputPlayer", D_METHOD("get_all_players"), &InputPlayer::get_all_players);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "actions", PROPERTY_HINT_RESOURCE_TYPE, "InputActionSet"), "set_actions", "get_actions");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "default_action_map"), "set_default_action_map", "get_default_action_map");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "default_control_scheme"), "set_default_control_scheme", "get_default_control_scheme");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_switch_control_schemes"), "set_auto_switch_control_schemes", "get_auto_switch_control_schemes");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "notification_behavior", PROPERTY_HINT_ENUM, "Signals,Call Methods"), "set_notification_behavior", "get_notification_behavior");

	ADD_SIGNAL(MethodInfo("action_started", PropertyInfo(Variant::OBJECT, "context", PROPERTY_HINT_RESOURCE_TYPE, "InputActionContext")));
	ADD_SIGNAL(MethodInfo("action_performed", PropertyInfo(Variant::OBJECT, "context", PROPERTY_HINT_RESOURCE_TYPE, "InputActionContext")));
	ADD_SIGNAL(MethodInfo("action_canceled", PropertyInfo(Variant::OBJECT, "context", PROPERTY_HINT_RESOURCE_TYPE, "InputActionContext")));
	ADD_SIGNAL(MethodInfo("control_scheme_changed", PropertyInfo(Variant::STRING, "name")));
	ADD_SIGNAL(MethodInfo("action_map_changed", PropertyInfo(Variant::STRING, "name")));
	ADD_SIGNAL(MethodInfo("device_lost", PropertyInfo(Variant::INT, "device")));
	ADD_SIGNAL(MethodInfo("device_regained", PropertyInfo(Variant::INT, "device")));

	BIND_ENUM_CONSTANT(NOTIFY_SIGNALS);
	BIND_ENUM_CONSTANT(NOTIFY_CALL_METHODS);
}

InputPlayer::InputPlayer() {
	set_process_input(true);
	players.push_back(this);
}

InputPlayer::~InputPlayer() {
	players.erase(this);
}

void InputPlayer::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				_setup();
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			_teardown();
		} break;
	}
}

void InputPlayer::_setup() {
	Ref<InputActionSet> source = asset;
	if (source.is_null() && InputManager::get_singleton()) {
		source = InputManager::get_singleton()->get_project_actions();
	}
	if (source.is_null()) {
		return;
	}
	runtime = source->instantiate();
	ERR_FAIL_COND(runtime.is_null());
	for (const Ref<InputActionMap> &m : runtime->get_map_list()) {
		for (const Ref<InputAction> &a : m->get_action_list()) {
			a->connect("started", callable_mp(this, &InputPlayer::_on_action_event));
			a->connect("performed", callable_mp(this, &InputPlayer::_on_action_event));
			a->connect("canceled", callable_mp(this, &InputPlayer::_on_action_event));
		}
	}
	if (Input::get_singleton()) {
		Input::get_singleton()->connect("joy_connection_changed", callable_mp(this, &InputPlayer::_on_joy_connection_changed));
	}

	// The control scheme: the one asked for, else the one that fits the devices, else the first.
	String scheme = default_scheme;
	if (scheme.is_empty()) {
		Vector<Ref<InputControlScheme>> list;
		const TypedArray<InputControlScheme> all = runtime->_get_schemes();
		if (!all.is_empty()) {
			scheme = Ref<InputControlScheme>(all[0])->get_scheme_name();
		}
	}
	current_scheme = scheme;
	runtime->set_active_control_scheme(current_scheme);
	_apply_devices();

	String map_name = default_map;
	if (map_name.is_empty() && !runtime->get_map_list().is_empty()) {
		map_name = runtime->get_map_list()[0]->get_map_name();
	}
	current_map = String();
	if (input_active) {
		switch_current_action_map(map_name);
	}
}

void InputPlayer::_teardown() {
	if (Input::get_singleton() && Input::get_singleton()->is_connected("joy_connection_changed", callable_mp(this, &InputPlayer::_on_joy_connection_changed))) {
		Input::get_singleton()->disconnect("joy_connection_changed", callable_mp(this, &InputPlayer::_on_joy_connection_changed));
	}
	if (runtime.is_valid()) {
		runtime->disable();
		runtime.unref();
	}
}

void InputPlayer::_apply_devices() {
	if (runtime.is_valid()) {
		runtime->set_devices(devices);
	}
}

void InputPlayer::set_devices(const PackedInt32Array &p_devices) {
	devices = p_devices;
	_apply_devices();
}

Ref<InputAction> InputPlayer::find_action(const String &p_path) const {
	return runtime.is_valid() ? runtime->find_action(p_path) : Ref<InputAction>();
}

void InputPlayer::switch_current_action_map(const String &p_name) {
	ERR_FAIL_COND(runtime.is_null());
	Ref<InputActionMap> next = runtime->find_action_map(p_name);
	ERR_FAIL_COND_MSG(next.is_null() && !p_name.is_empty(), vformat("InputPlayer: there is no action map named \"%s\".", p_name));
	for (const Ref<InputActionMap> &m : runtime->get_map_list()) {
		m->disable();
	}
	current_map = p_name;
	if (next.is_valid() && input_active) {
		next->enable();
	}
	emit_signal(SNAME("action_map_changed"), p_name);
}

void InputPlayer::switch_control_scheme(const String &p_name, const PackedInt32Array &p_devices) {
	ERR_FAIL_COND(runtime.is_null());
	if (!p_name.is_empty()) {
		ERR_FAIL_COND_MSG(runtime->find_control_scheme(p_name).is_null(), vformat("InputPlayer: there is no control scheme named \"%s\".", p_name));
	}
	const bool changed = current_scheme != p_name;
	current_scheme = p_name;
	runtime->set_active_control_scheme(p_name);
	if (!p_devices.is_empty() || !devices_locked) {
		devices = p_devices;
		_apply_devices();
	}
	if (changed) {
		emit_signal(SNAME("control_scheme_changed"), p_name);
	}
}

void InputPlayer::activate_input() {
	input_active = true;
	if (runtime.is_valid() && !current_map.is_empty()) {
		switch_current_action_map(current_map);
	}
}

void InputPlayer::deactivate_input() {
	input_active = false;
	if (runtime.is_valid()) {
		for (const Ref<InputActionMap> &m : runtime->get_map_list()) {
			m->disable();
		}
	}
}

void InputPlayer::_on_action_event(const Ref<InputActionContext> &p_context) {
	const int phase = p_context->get_phase();
	if (behavior == NOTIFY_CALL_METHODS) {
		Node *target = get_parent();
		Ref<InputAction> action = p_context->get_action();
		if (target && action.is_valid() && (phase == InputAction::PHASE_PERFORMED || (phase == InputAction::PHASE_CANCELED && action->get_type() == InputAction::TYPE_VALUE))) {
			const StringName method = "on_" + snake_case(action->get_action_name());
			if (target->has_method(method)) {
				target->call(method, p_context);
			}
		}
		return;
	}
	switch (phase) {
		case InputAction::PHASE_STARTED:
			emit_signal(SNAME("action_started"), p_context);
			break;
		case InputAction::PHASE_PERFORMED:
			emit_signal(SNAME("action_performed"), p_context);
			break;
		default:
			emit_signal(SNAME("action_canceled"), p_context);
			break;
	}
}

void InputPlayer::_on_joy_connection_changed(int p_device, bool p_connected) {
	if (devices.has(p_device)) {
		emit_signal(p_connected ? SNAME("device_regained") : SNAME("device_lost"), p_device);
	}
}

int InputPlayer::_scheme_classes(const Ref<InputControlScheme> &p_scheme) {
	int classes = 0;
	const TypedArray<Dictionary> list = p_scheme->get_devices();
	for (int i = 0; i < list.size(); i++) {
		const String path = String(Dictionary(list[i]).get("device_path", "")).to_lower();
		if (path.begins_with("<keyboard") || path.begins_with("<mouse") || path.begins_with("<pointer")) {
			classes |= CLASS_KEYBOARD_MOUSE;
		} else if (path.begins_with("<gamepad") || path.begins_with("<joystick") || path.begins_with("<xinput") || path.begins_with("<dualshock") || path.begins_with("<dualsense")) {
			classes |= CLASS_GAMEPAD;
		} else if (path.begins_with("<touchscreen")) {
			classes |= CLASS_TOUCH;
		}
	}
	return classes;
}

Ref<InputControlScheme> InputPlayer::_find_scheme_for_class(int p_class) const {
	if (runtime.is_null()) {
		return Ref<InputControlScheme>();
	}
	const TypedArray<InputControlScheme> all = runtime->_get_schemes();
	for (int i = 0; i < all.size(); i++) {
		Ref<InputControlScheme> s = all[i];
		if (_scheme_classes(s) & p_class) {
			return s;
		}
	}
	return Ref<InputControlScheme>();
}

bool InputPlayer::classify_event(const Ref<InputEvent> &p_event, int &r_class, int &r_device) {
	Ref<InputEventKey> key = p_event;
	if (key.is_valid()) {
		r_class = CLASS_KEYBOARD_MOUSE;
		r_device = InputDevices::KEYBOARD_MOUSE;
		return key->is_pressed() && !key->is_echo();
	}
	Ref<InputEventMouseButton> mouse = p_event;
	if (mouse.is_valid()) {
		r_class = CLASS_KEYBOARD_MOUSE;
		r_device = InputDevices::KEYBOARD_MOUSE;
		return mouse->is_pressed();
	}
	Ref<InputEventMouseMotion> motion = p_event;
	if (motion.is_valid()) {
		r_class = CLASS_KEYBOARD_MOUSE;
		r_device = InputDevices::KEYBOARD_MOUSE;
		return motion->get_relative().length() >= 4.0f;
	}
	Ref<InputEventJoypadButton> button = p_event;
	if (button.is_valid()) {
		r_class = CLASS_GAMEPAD;
		r_device = button->get_device();
		return button->is_pressed();
	}
	Ref<InputEventJoypadMotion> axis = p_event;
	if (axis.is_valid()) {
		r_class = CLASS_GAMEPAD;
		r_device = axis->get_device();
		return Math::abs(axis->get_axis_value()) >= 0.5f;
	}
	Ref<InputEventScreenTouch> touch = p_event;
	if (touch.is_valid()) {
		r_class = CLASS_TOUCH;
		r_device = InputDevices::TOUCH;
		return touch->is_pressed();
	}
	return false;
}

void InputPlayer::input(const Ref<InputEvent> &p_event) {
	if (runtime.is_null() || !auto_switch || !input_active) {
		return;
	}
	int device_class = 0;
	int device = 0;
	if (!classify_event(p_event, device_class, device)) {
		return;
	}
	// A player that was given devices keeps them.
	if (devices_locked) {
		return;
	}
	// Devices that another player uses are not taken over.
	InputPlayer *owner = find_player_for_device(device);
	if (owner && owner != this) {
		return;
	}
	Ref<InputControlScheme> current = runtime->find_control_scheme(current_scheme);
	if (current.is_valid() && (_scheme_classes(current) & device_class) && (devices.is_empty() || devices.has(device))) {
		return;
	}
	Ref<InputControlScheme> target = _find_scheme_for_class(device_class);
	if (target.is_null()) {
		return;
	}
	PackedInt32Array next;
	next.push_back(device);
	switch_control_scheme(target->get_scheme_name(), next);
}

InputPlayer *InputPlayer::find_player_for_device(int p_device) {
	for (InputPlayer *p : players) {
		if (p->devices.has(p_device)) {
			return p;
		}
	}
	return nullptr;
}

TypedArray<InputPlayer> InputPlayer::get_all_players() {
	TypedArray<InputPlayer> out;
	for (InputPlayer *p : players) {
		out.push_back(p);
	}
	return out;
}

// ---- InputPlayerManager ----------------------------------------------------------------------------------------

void InputPlayerManager::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_player_scene", "scene"), &InputPlayerManager::set_player_scene);
	ClassDB::bind_method(D_METHOD("get_player_scene"), &InputPlayerManager::get_player_scene);
	ClassDB::bind_method(D_METHOD("set_join_behavior", "behavior"), &InputPlayerManager::set_join_behavior);
	ClassDB::bind_method(D_METHOD("get_join_behavior"), &InputPlayerManager::get_join_behavior);
	ClassDB::bind_method(D_METHOD("set_max_player_count", "count"), &InputPlayerManager::set_max_player_count);
	ClassDB::bind_method(D_METHOD("get_max_player_count"), &InputPlayerManager::get_max_player_count);
	ClassDB::bind_method(D_METHOD("set_spawn_parent", "path"), &InputPlayerManager::set_spawn_parent);
	ClassDB::bind_method(D_METHOD("get_spawn_parent"), &InputPlayerManager::get_spawn_parent);
	ClassDB::bind_method(D_METHOD("set_joining_enabled", "enabled"), &InputPlayerManager::set_joining_enabled);
	ClassDB::bind_method(D_METHOD("is_joining_enabled"), &InputPlayerManager::is_joining_enabled);
	ClassDB::bind_method(D_METHOD("join_player", "devices", "control_scheme"), &InputPlayerManager::join_player, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("leave_player", "player"), &InputPlayerManager::leave_player);
	ClassDB::bind_method(D_METHOD("get_player_count"), &InputPlayerManager::get_player_count);
	ClassDB::bind_method(D_METHOD("get_players"), &InputPlayerManager::get_players);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "player_scene", PROPERTY_HINT_RESOURCE_TYPE, "PackedScene"), "set_player_scene", "get_player_scene");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "join_behavior", PROPERTY_HINT_ENUM, "Join On Button Press,Join Manually"), "set_join_behavior", "get_join_behavior");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_player_count", PROPERTY_HINT_RANGE, "-1,16,1"), "set_max_player_count", "get_max_player_count");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "spawn_parent", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_spawn_parent", "get_spawn_parent");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "joining_enabled"), "set_joining_enabled", "is_joining_enabled");

	ADD_SIGNAL(MethodInfo("player_joined", PropertyInfo(Variant::OBJECT, "player", PROPERTY_HINT_RESOURCE_TYPE, "InputPlayer")));
	ADD_SIGNAL(MethodInfo("player_left", PropertyInfo(Variant::OBJECT, "player", PROPERTY_HINT_RESOURCE_TYPE, "InputPlayer")));

	BIND_ENUM_CONSTANT(JOIN_ON_BUTTON_PRESS);
	BIND_ENUM_CONSTANT(JOIN_MANUALLY);
}

InputPlayerManager::InputPlayerManager() {
	set_process_input(true);
}

InputPlayer *InputPlayerManager::join_player(const PackedInt32Array &p_devices, const String &p_control_scheme) {
	ERR_FAIL_COND_V_MSG(player_scene.is_null(), nullptr, "InputPlayerManager: no player scene is set.");
	if (max_player_count >= 0 && joined.size() >= max_player_count) {
		return nullptr;
	}
	for (int d : p_devices) {
		if (InputPlayer::find_player_for_device(d)) {
			return nullptr;
		}
	}
	Node *root = player_scene->instantiate();
	ERR_FAIL_NULL_V(root, nullptr);
	InputPlayer *player = Object::cast_to<InputPlayer>(root);
	if (!player) {
		TypedArray<Node> found = root->find_children("*", "InputPlayer", true, false);
		if (!found.is_empty()) {
			player = Object::cast_to<InputPlayer>(Object::cast_to<Node>(found[0]));
		}
	}
	if (!player) {
		memdelete(root);
		ERR_FAIL_V_MSG(nullptr, "InputPlayerManager: the player scene has no InputPlayer node.");
	}
	player->set_player_index(joined.size());
	player->set_devices(p_devices);
	player->set_devices_locked(!p_devices.is_empty());
	if (!p_control_scheme.is_empty()) {
		player->set_default_control_scheme(p_control_scheme);
	}
	Node *parent = spawn_parent.is_empty() ? get_parent() : get_node_or_null(spawn_parent);
	if (!parent) {
		parent = this;
	}
	joined.push_back(player);
	roots[player] = root;
	player->connect(SceneStringName(tree_exited), callable_mp(this, &InputPlayerManager::_on_player_exit).bind(player), CONNECT_ONE_SHOT);
	parent->add_child(root);
	emit_signal(SNAME("player_joined"), player);
	return player;
}

void InputPlayerManager::leave_player(InputPlayer *p_player) {
	ERR_FAIL_NULL(p_player);
	HashMap<InputPlayer *, Node *>::Iterator it = roots.find(p_player);
	if (!it) {
		return;
	}
	// The whole scene the player came from goes; the exit callback reports it.
	Node *root = it->value;
	roots.remove(it);
	root->queue_free();
}

void InputPlayerManager::_on_player_exit(InputPlayer *p_player) {
	roots.erase(p_player);
	if (joined.has(p_player)) {
		joined.erase(p_player);
		emit_signal(SNAME("player_left"), p_player);
	}
}

TypedArray<InputPlayer> InputPlayerManager::get_players() const {
	TypedArray<InputPlayer> out;
	for (InputPlayer *p : joined) {
		out.push_back(p);
	}
	return out;
}

void InputPlayerManager::input(const Ref<InputEvent> &p_event) {
	if (!joining_enabled || join_behavior != JOIN_ON_BUTTON_PRESS || player_scene.is_null() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	int device_class = 0;
	int device = 0;
	// Only real presses join; a stick or mouse that is merely moved does not.
	if (Object::cast_to<InputEventJoypadMotion>(p_event.ptr()) || Object::cast_to<InputEventMouseMotion>(p_event.ptr())) {
		return;
	}
	if (!InputPlayer::classify_event(p_event, device_class, device)) {
		return;
	}
	if (InputPlayer::find_player_for_device(device)) {
		return;
	}
	PackedInt32Array devs;
	devs.push_back(device);
	join_player(devs);
}
