/**************************************************************************/
/*  input_player.h                                                        */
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

#include "input_actions.h"

#include "core/input/input_event.h"
#include "scene/main/node.h"
#include "scene/resources/packed_scene.h"

// One local player's input: its own copy of an action set, the devices it uses and the control scheme in effect.
class InputPlayer : public Node {
	GDCLASS(InputPlayer, Node);

public:
	enum NotificationBehavior {
		NOTIFY_SIGNALS,
		NOTIFY_CALL_METHODS,
	};

private:
	Ref<InputActionSet> asset;
	Ref<InputActionSet> runtime;
	String default_map;
	String default_scheme;
	String current_map;
	String current_scheme;
	bool auto_switch = true;
	NotificationBehavior behavior = NOTIFY_SIGNALS;
	bool input_active = true;
	int player_index = -1;
	PackedInt32Array devices;
	bool devices_locked = false;

	static inline Vector<InputPlayer *> players;

	void _setup();
	void _teardown();
	void _on_action_event(const Ref<InputActionContext> &p_context);
	void _on_joy_connection_changed(int p_device, bool p_connected);
	static int _scheme_classes(const Ref<InputControlScheme> &p_scheme);
	Ref<InputControlScheme> _find_scheme_for_class(int p_class) const;
	void _apply_devices();

protected:
	static void _bind_methods();
	void _notification(int p_what);
	virtual void input(const Ref<InputEvent> &p_event) override;

public:
	// Device classes in the paths of control schemes.
	enum DeviceClass {
		CLASS_KEYBOARD_MOUSE = 1,
		CLASS_GAMEPAD = 2,
		CLASS_TOUCH = 4,
	};

	void set_actions(const Ref<InputActionSet> &p_actions) { asset = p_actions; }
	Ref<InputActionSet> get_actions() const { return asset; }
	Ref<InputActionSet> get_runtime_actions() const { return runtime; }
	void set_default_action_map(const String &p_name) { default_map = p_name; }
	String get_default_action_map() const { return default_map; }
	void set_default_control_scheme(const String &p_name) { default_scheme = p_name; }
	String get_default_control_scheme() const { return default_scheme; }
	void set_auto_switch_control_schemes(bool p_enable) { auto_switch = p_enable; }
	bool get_auto_switch_control_schemes() const { return auto_switch; }
	void set_notification_behavior(NotificationBehavior p_behavior) { behavior = p_behavior; }
	NotificationBehavior get_notification_behavior() const { return behavior; }

	Ref<InputAction> find_action(const String &p_path) const;
	void switch_current_action_map(const String &p_name);
	String get_current_action_map() const { return current_map; }
	void switch_control_scheme(const String &p_name, const PackedInt32Array &p_devices = PackedInt32Array());
	String get_current_control_scheme() const { return current_scheme; }
	void activate_input();
	void deactivate_input();
	bool is_input_active() const { return input_active; }

	// The devices this player reads; empty reads all of them.
	void set_devices(const PackedInt32Array &p_devices);
	PackedInt32Array get_devices() const { return devices; }
	void set_devices_locked(bool p_locked) { devices_locked = p_locked; }
	bool are_devices_locked() const { return devices_locked; }
	void set_player_index(int p_index) { player_index = p_index; }
	int get_player_index() const { return player_index; }

	static InputPlayer *find_player_for_device(int p_device);
	static TypedArray<InputPlayer> get_all_players();
	// Which kind of device an event comes from, and whether it is an actual use (a press, a stick pushed far).
	static bool classify_event(const Ref<InputEvent> &p_event, int &r_class, int &r_device);

	InputPlayer();
	~InputPlayer();
};

// Lets players join: when a button on a device that no player uses is pressed, a new player is made from a scene.
class InputPlayerManager : public Node {
	GDCLASS(InputPlayerManager, Node);

public:
	enum JoinBehavior {
		JOIN_ON_BUTTON_PRESS,
		JOIN_MANUALLY,
	};

private:
	Ref<PackedScene> player_scene;
	JoinBehavior join_behavior = JOIN_ON_BUTTON_PRESS;
	int max_player_count = -1;
	bool joining_enabled = true;
	NodePath spawn_parent;
	Vector<InputPlayer *> joined;
	HashMap<InputPlayer *, Node *> roots;

	void _on_player_exit(InputPlayer *p_player);

protected:
	static void _bind_methods();
	virtual void input(const Ref<InputEvent> &p_event) override;

public:
	void set_player_scene(const Ref<PackedScene> &p_scene) { player_scene = p_scene; }
	Ref<PackedScene> get_player_scene() const { return player_scene; }
	void set_join_behavior(JoinBehavior p_behavior) { join_behavior = p_behavior; }
	JoinBehavior get_join_behavior() const { return join_behavior; }
	void set_max_player_count(int p_count) { max_player_count = p_count; }
	int get_max_player_count() const { return max_player_count; }
	void set_spawn_parent(const NodePath &p_path) { spawn_parent = p_path; }
	NodePath get_spawn_parent() const { return spawn_parent; }
	void set_joining_enabled(bool p_enabled) { joining_enabled = p_enabled; }
	bool is_joining_enabled() const { return joining_enabled; }

	// Makes a player for the given devices (an empty array reads all devices). Returns null when the scene is missing or the limit is reached.
	InputPlayer *join_player(const PackedInt32Array &p_devices, const String &p_control_scheme = String());
	void leave_player(InputPlayer *p_player);
	int get_player_count() const { return joined.size(); }
	TypedArray<InputPlayer> get_players() const;

	InputPlayerManager();
};

VARIANT_ENUM_CAST(InputPlayer::NotificationBehavior);
VARIANT_ENUM_CAST(InputPlayerManager::JoinBehavior);
