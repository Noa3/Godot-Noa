/**************************************************************************/
/*  test_input_player.h                                                   */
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

#include "../input_player.h"

#include "core/input/input.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/packed_scene.h"
#include "tests/test_macros.h"

namespace TestInputPlayer {

static Ref<InputActionSet> make_controls() {
	Ref<InputActionSet> set;
	set.instantiate();
	Ref<InputActionMap> player = set->add_action_map("Player");
	player->add_action("Jump", InputAction::TYPE_BUTTON);
	player->add_action("FireWeapon", InputAction::TYPE_BUTTON);
	player->add_binding("Jump", "<Keyboard>/space", "Keyboard");
	player->add_binding("Jump", "<Gamepad>/buttonSouth", "Gamepad");
	player->add_binding("FireWeapon", "<Keyboard>/f", "Keyboard");
	Ref<InputActionMap> ui = set->add_action_map("UI");
	ui->add_action("Submit", InputAction::TYPE_BUTTON);
	ui->add_binding("Submit", "<Keyboard>/enter", "Keyboard");
	Ref<InputControlScheme> keyboard = set->add_control_scheme("Keyboard");
	TypedArray<Dictionary> keyboard_devices;
	Dictionary kd;
	kd["device_path"] = "<Keyboard>";
	keyboard_devices.push_back(kd);
	keyboard->set_devices(keyboard_devices);
	Ref<InputControlScheme> gamepad = set->add_control_scheme("Gamepad");
	TypedArray<Dictionary> pad_devices;
	Dictionary gd;
	gd["device_path"] = "<Gamepad>";
	pad_devices.push_back(gd);
	gamepad->set_devices(pad_devices);
	return set;
}

static void key_event(Key p_key, bool p_pressed) {
	Ref<InputEventKey> k;
	k.instantiate();
	k->set_keycode(p_key);
	k->set_physical_keycode(p_key);
	k->set_pressed(p_pressed);
	Input::get_singleton()->parse_input_event(k);
	Input::get_singleton()->flush_buffered_events();
	SceneTree::get_singleton()->get_root()->push_input(k);
}

static void pad_button(int p_device, JoyButton p_button, bool p_pressed) {
	Ref<InputEventJoypadButton> b;
	b.instantiate();
	b->set_device(p_device);
	b->set_button_index(p_button);
	b->set_pressed(p_pressed);
	SceneTree::get_singleton()->get_root()->push_input(b);
}

TEST_CASE("[SceneTree][InputPlayer] makes its own copy and enables the first map") {
	Ref<InputActionSet> controls = make_controls();
	InputPlayer *player = memnew(InputPlayer);
	player->set_actions(controls);
	SceneTree::get_singleton()->get_root()->add_child(player);

	REQUIRE(player->get_runtime_actions().is_valid());
	CHECK(player->get_runtime_actions() != controls);
	CHECK(player->get_current_action_map() == "Player");
	CHECK(player->find_action("Jump")->is_enabled());
	CHECK_FALSE(player->find_action("Submit")->is_enabled());
	// The asset itself is untouched.
	CHECK_FALSE(controls->find_action("Jump")->is_enabled());
	CHECK(player->get_current_control_scheme() == "Keyboard");

	player->switch_current_action_map("UI");
	CHECK_FALSE(player->find_action("Jump")->is_enabled());
	CHECK(player->find_action("Submit")->is_enabled());

	player->deactivate_input();
	CHECK_FALSE(player->find_action("Submit")->is_enabled());
	player->activate_input();
	CHECK(player->find_action("Submit")->is_enabled());

	memdelete(player);
}

TEST_CASE("[SceneTree][InputPlayer] signals") {
	Ref<InputActionSet> controls = make_controls();
	InputPlayer *player = memnew(InputPlayer);
	player->set_actions(controls);
	SceneTree::get_singleton()->get_root()->add_child(player);

	struct Counter : public Object {
		int started = 0;
		int performed = 0;
		int canceled = 0;
		void on_started(const Ref<InputActionContext> &p_context) { started++; }
		void on_performed(const Ref<InputActionContext> &p_context) { performed++; }
		void on_canceled(const Ref<InputActionContext> &p_context) { canceled++; }
	} counter;
	player->connect("action_started", callable_mp(&counter, &Counter::on_started));
	player->connect("action_performed", callable_mp(&counter, &Counter::on_performed));
	player->connect("action_canceled", callable_mp(&counter, &Counter::on_canceled));

	key_event(Key::SPACE, true);
	player->get_runtime_actions()->update(0.016);
	CHECK(counter.started == 1);
	CHECK(counter.performed == 1);
	key_event(Key::SPACE, false);
	player->get_runtime_actions()->update(0.016);
	CHECK(counter.canceled == 1);
	memdelete(player);
}

TEST_CASE("[SceneTree][InputPlayer] switches the control scheme when another device is used") {
	Ref<InputActionSet> controls = make_controls();
	InputPlayer *player = memnew(InputPlayer);
	player->set_actions(controls);
	SceneTree::get_singleton()->get_root()->add_child(player);
	CHECK(player->get_current_control_scheme() == "Keyboard");

	int changes = 0;
	struct Watcher : public Object {
		int changes = 0;
		String last;
		void on_changed(const String &p_name) {
			changes++;
			last = p_name;
		}
	} watcher;
	player->connect("control_scheme_changed", callable_mp(&watcher, &Watcher::on_changed));

	pad_button(3, JoyButton::A, true);
	CHECK(player->get_current_control_scheme() == "Gamepad");
	CHECK(player->get_devices().size() == 1);
	CHECK(player->get_devices()[0] == 3);
	CHECK(watcher.changes == 1);
	pad_button(3, JoyButton::A, false);

	key_event(Key::F, true);
	CHECK(player->get_current_control_scheme() == "Keyboard");
	CHECK(watcher.last == "Keyboard");
	key_event(Key::F, false);

	// Without auto switching nothing changes.
	player->set_auto_switch_control_schemes(false);
	pad_button(3, JoyButton::A, true);
	CHECK(player->get_current_control_scheme() == "Keyboard");
	pad_button(3, JoyButton::A, false);
	(void)changes;
	memdelete(player);
}

TEST_CASE("[SceneTree][InputPlayer] players join with their own devices") {
	Ref<InputActionSet> controls = make_controls();
	InputPlayer *template_player = memnew(InputPlayer);
	template_player->set_name("Player");
	template_player->set_actions(controls);
	Ref<PackedScene> scene;
	scene.instantiate();
	scene->pack(template_player);
	memdelete(template_player);

	Node *level = memnew(Node);
	SceneTree::get_singleton()->get_root()->add_child(level);
	InputPlayerManager *manager = memnew(InputPlayerManager);
	manager->set_player_scene(scene);
	manager->set_max_player_count(2);
	level->add_child(manager);

	struct Watcher : public Object {
		int joined = 0;
		int left = 0;
		void on_joined(Object *p_player) { joined++; }
		void on_left(Object *p_player) { left++; }
	} watcher;
	manager->connect("player_joined", callable_mp(&watcher, &Watcher::on_joined));
	manager->connect("player_left", callable_mp(&watcher, &Watcher::on_left));

	pad_button(5, JoyButton::A, true);
	CHECK(manager->get_player_count() == 1);
	CHECK(watcher.joined == 1);
	InputPlayer *first = Object::cast_to<InputPlayer>(manager->get_players()[0]);
	REQUIRE(first != nullptr);
	CHECK(first->get_player_index() == 0);
	CHECK(first->get_devices().size() == 1);
	CHECK(first->get_devices()[0] == 5);
	CHECK(first->are_devices_locked());
	CHECK(first->get_parent() == level);
	CHECK(InputPlayer::find_player_for_device(5) == first);

	// The same pad again does not join twice; a second pad does.
	pad_button(5, JoyButton::B, true);
	CHECK(manager->get_player_count() == 1);
	pad_button(6, JoyButton::START, true);
	CHECK(manager->get_player_count() == 2);
	// The limit is reached.
	pad_button(7, JoyButton::A, true);
	CHECK(manager->get_player_count() == 2);

	// A locked player ignores other devices: no scheme switch.
	key_event(Key::SPACE, true);
	CHECK(first->get_devices()[0] == 5);
	key_event(Key::SPACE, false);

	manager->leave_player(first);
	SceneTree::get_singleton()->process(0);
	CHECK(manager->get_player_count() == 1);
	CHECK(watcher.left == 1);
	CHECK(InputPlayer::find_player_for_device(5) == nullptr);
	// There is room again.
	pad_button(7, JoyButton::A, true);
	CHECK(manager->get_player_count() == 2);

	SceneTree::get_singleton()->get_root()->remove_child(level);
	memdelete(level);
}

} // namespace TestInputPlayer
