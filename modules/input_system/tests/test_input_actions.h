/**************************************************************************/
/*  test_input_actions.h                                                  */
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

#include "../input_actions.h"
#include "../input_controls.h"
#include "../input_specs.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "tests/test_macros.h"

namespace TestInputActions {

struct Listener : public Object {
	int started = 0;
	int performed = 0;
	int canceled = 0;
	String last_interaction;
	void on_started(const Ref<InputActionContext> &p_ctx) { started++; }
	void on_performed(const Ref<InputActionContext> &p_ctx) {
		performed++;
		last_interaction = p_ctx->get_interaction();
	}
	void on_canceled(const Ref<InputActionContext> &p_ctx) { canceled++; }
	void listen(const Ref<InputAction> &p_action) {
		p_action->connect("started", callable_mp(this, &Listener::on_started));
		p_action->connect("performed", callable_mp(this, &Listener::on_performed));
		p_action->connect("canceled", callable_mp(this, &Listener::on_canceled));
	}
};

static void key(Key p_key, bool p_pressed) {
	Ref<InputEventKey> k;
	k.instantiate();
	k->set_keycode(p_key);
	k->set_physical_keycode(p_key);
	k->set_pressed(p_pressed);
	Input::get_singleton()->parse_input_event(k);
	Input::get_singleton()->flush_buffered_events();
}

static Ref<InputActionSet> make_set(const String &p_action, InputAction::ActionType p_type, const String &p_path, const String &p_interactions = String()) {
	Ref<InputActionSet> set;
	set.instantiate();
	Ref<InputActionMap> map = set->add_action_map("Player");
	Ref<InputAction> action = map->add_action(p_action, p_type);
	action->set_interactions(p_interactions);
	map->add_binding(p_action, p_path);
	return set;
}

TEST_CASE("[InputActions] control paths") {
	CHECK(InputControl::parse("<Keyboard>/space").size() == 1);
	CHECK(InputControl::parse("<Keyboard>/space")[0].key == Key::SPACE);
	CHECK(InputControl::parse("<Keyboard>/leftArrow")[0].key == Key::LEFT);
	CHECK(InputControl::parse("<Keyboard>/1")[0].key == Key::KEY_1);
	CHECK(InputControl::parse("<Mouse>/leftButton")[0].mouse == MouseButton::LEFT);
	CHECK(InputControl::parse("<Mouse>/delta")[0].is_vector());
	CHECK_FALSE(InputControl::parse("<Mouse>/delta/x")[0].is_vector());
	CHECK(InputControl::parse("<Gamepad>/buttonSouth")[0].button == JoyButton::A);
	CHECK(InputControl::parse("<Gamepad>/leftStick")[0].is_vector());
	CHECK(InputControl::parse("<Gamepad>/leftStick/up")[0].part == InputControl::UP);
	CHECK(InputControl::parse("<Gamepad>/rightTrigger")[0].kind == InputControl::GAMEPAD_TRIGGER);
	CHECK(InputControl::parse("<Gamepad>/dpad")[0].kind == InputControl::GAMEPAD_DPAD);
	CHECK(InputControl::parse("<Touchscreen>/primaryTouch/press")[0].kind == InputControl::TOUCH_PRESS);
	CHECK(InputControl::parse("*/{Submit}").size() == 3);
	CHECK(InputControl::parse("<Keyboard>/nonsense").is_empty());
	CHECK(InputControl::parse("space").is_empty());
	CHECK(InputControl::parse("<Gamepad>/leftStick/diagonal").is_empty());
}

TEST_CASE("[InputActions] processor and interaction text") {
	const Vector<InputSpec> list = InputSpecs::parse_list("Scale(factor=2.5); invert ;clamp(min=-1,max=1)");
	CHECK(list.size() == 3);
	CHECK(list[0].name == "scale");
	CHECK(list[0].get_float("factor", 0) == doctest::Approx(2.5));
	CHECK(list[1].name == "invert");
	CHECK(list[2].get_float("min", 0) == doctest::Approx(-1));
	CHECK(InputSpecs::parse_list("").is_empty());

	InputValue v = InputSpecs::apply_processors(InputValue::of_float(0.4f), InputSpecs::parse_list("scale(factor=2);invert"));
	CHECK(v.v.x == doctest::Approx(-0.8));
	v = InputSpecs::apply_processors(InputValue::of_vector(Vector2(0.05f, 0.05f)), InputSpecs::parse_list("stickDeadzone"));
	CHECK(v.v == Vector2());
	v = InputSpecs::apply_processors(InputValue::of_vector(Vector2(1, 2)), InputSpecs::parse_list("invertVector2(invertX=false)"));
	CHECK(v.v == Vector2(1, -2));
}

TEST_CASE("[SceneTree][InputActions] button action") {
	Ref<InputActionSet> set = make_set("Jump", InputAction::TYPE_BUTTON, "<Keyboard>/space");
	Ref<InputAction> jump = set->find_action("Player/Jump");
	REQUIRE(jump.is_valid());
	Listener listener;
	listener.listen(jump);
	set->enable();
	CHECK(jump->is_enabled());

	set->update(0.016);
	CHECK_FALSE(jump->is_pressed());
	CHECK(jump->get_phase() == InputAction::PHASE_WAITING);

	key(Key::SPACE, true);
	set->update(0.016);
	CHECK(jump->is_pressed());
	CHECK(jump->was_pressed_this_frame());
	CHECK(jump->was_performed_this_frame());
	CHECK(jump->read_value_as_bool());
	CHECK(listener.started == 1);
	CHECK(listener.performed == 1);

	set->update(0.016);
	CHECK(jump->is_pressed());
	CHECK_FALSE(jump->was_pressed_this_frame());
	CHECK_FALSE(jump->was_performed_this_frame());
	CHECK(listener.performed == 1);

	key(Key::SPACE, false);
	set->update(0.016);
	CHECK_FALSE(jump->is_pressed());
	CHECK(jump->was_released_this_frame());
	CHECK(listener.canceled == 1);

	set->disable();
	CHECK_FALSE(jump->is_enabled());
}

TEST_CASE("[SceneTree][InputActions] 2D vector composite") {
	Ref<InputActionSet> set;
	set.instantiate();
	Ref<InputActionMap> map = set->add_action_map("Player");
	Ref<InputAction> move = map->add_action("Move", InputAction::TYPE_VALUE);
	move->set_expected_control_type("Vector2");
	Dictionary parts;
	parts["up"] = "<Keyboard>/w";
	parts["down"] = "<Keyboard>/s";
	parts["left"] = "<Keyboard>/a";
	parts["right"] = "<Keyboard>/d";
	map->add_composite("Move", "2DVector", parts);
	Dictionary analog_parts = parts.duplicate();
	Ref<InputActionMap> map2 = set->add_action_map("Analog");
	Ref<InputAction> move2 = map2->add_action("Move", InputAction::TYPE_VALUE);
	map2->add_composite("Move", "2DVector(mode=2)", analog_parts);
	set->enable();

	set->update(0.016);
	CHECK(move->read_value().get_type() == Variant::VECTOR2);
	CHECK(Vector2(move->read_value()) == Vector2());

	key(Key::D, true);
	key(Key::W, true);
	set->update(0.016);
	// Digital and normalized: the diagonal is as long as a straight line. Up is positive.
	const Vector2 diagonal = move->read_value();
	CHECK(diagonal.x == doctest::Approx(0.7071));
	CHECK(diagonal.y == doctest::Approx(0.7071));
	CHECK(Vector2(move2->read_value()) == Vector2(1, 1));

	key(Key::W, false);
	key(Key::S, true);
	set->update(0.016);
	CHECK(Vector2(move->read_value()).y == doctest::Approx(-0.7071));
	key(Key::D, false);
	key(Key::S, false);
	set->update(0.016);
	CHECK(Vector2(move->read_value()) == Vector2());
	// Value actions are in progress from the first push until the stick returns.
	CHECK_FALSE(move->is_in_progress());
	set->disable();
}

TEST_CASE("[SceneTree][InputActions] 1D axis and one-modifier composites") {
	Ref<InputActionSet> set;
	set.instantiate();
	Ref<InputActionMap> map = set->add_action_map("Player");
	map->add_action("Throttle", InputAction::TYPE_VALUE)->set_expected_control_type("Axis");
	Dictionary parts;
	parts["negative"] = "<Keyboard>/z";
	parts["positive"] = "<Keyboard>/x";
	map->add_composite("Throttle", "1DAxis", parts);
	map->add_action("Save", InputAction::TYPE_BUTTON);
	Dictionary combo;
	combo["modifier"] = "<Keyboard>/ctrl";
	combo["button"] = "<Keyboard>/s";
	map->add_composite("Save", "ButtonWithOneModifier", combo);
	set->enable();
	Ref<InputAction> throttle = set->find_action("Throttle");
	Ref<InputAction> save = set->find_action("Save");

	key(Key::X, true);
	set->update(0.016);
	CHECK((float)throttle->read_value() == doctest::Approx(1.0));
	key(Key::Z, true);
	set->update(0.016);
	// Both pushed: they cancel out.
	CHECK((float)throttle->read_value() == doctest::Approx(0.0));
	key(Key::X, false);
	set->update(0.016);
	CHECK((float)throttle->read_value() == doctest::Approx(-1.0));
	key(Key::Z, false);

	key(Key::S, true);
	set->update(0.016);
	CHECK_FALSE(save->is_pressed());
	key(Key::CTRL, true);
	set->update(0.016);
	CHECK(save->is_pressed());
	key(Key::CTRL, false);
	key(Key::S, false);
	set->update(0.016);
	set->disable();
}

TEST_CASE("[SceneTree][InputActions] hold") {
	Ref<InputActionSet> set = make_set("Charge", InputAction::TYPE_BUTTON, "<Keyboard>/e", "hold(duration=0.4)");
	Ref<InputAction> charge = set->find_action("Charge");
	Listener listener;
	listener.listen(charge);
	set->enable();

	key(Key::E, true);
	set->update(0.125);
	CHECK(listener.started == 1);
	CHECK(listener.performed == 0);
	set->update(0.25);
	CHECK(listener.performed == 0);
	set->update(0.25);
	CHECK(listener.performed == 1);
	CHECK(listener.last_interaction == "hold");
	set->update(0.25);
	CHECK(listener.performed == 1);
	key(Key::E, false);
	set->update(0.125);
	CHECK(listener.canceled == 1);

	// Let go too early: never performed, canceled.
	key(Key::E, true);
	set->update(0.125);
	key(Key::E, false);
	set->update(0.125);
	CHECK(listener.started == 2);
	CHECK(listener.performed == 1);
	CHECK(listener.canceled == 2);
	set->disable();
}

TEST_CASE("[SceneTree][InputActions] tap, slow tap and multi tap") {
	Ref<InputActionSet> set = make_set("Tap", InputAction::TYPE_BUTTON, "<Keyboard>/t", "tap(duration=0.2)");
	Ref<InputAction> tap = set->find_action("Tap");
	Listener listener;
	listener.listen(tap);
	set->enable();
	key(Key::T, true);
	set->update(0.125);
	key(Key::T, false);
	set->update(0.0625);
	CHECK(listener.performed == 1);
	// Held too long.
	key(Key::T, true);
	set->update(0.125);
	set->update(0.125);
	set->update(0.125);
	key(Key::T, false);
	set->update(0.05);
	CHECK(listener.performed == 1);
	CHECK(listener.canceled == 1);
	set->disable();

	Ref<InputActionSet> slow_set = make_set("Slow", InputAction::TYPE_BUTTON, "<Keyboard>/g", "slowTap(duration=0.5)");
	Listener slow;
	slow.listen(slow_set->find_action("Slow"));
	slow_set->enable();
	key(Key::G, true);
	slow_set->update(0.2);
	key(Key::G, false);
	slow_set->update(0.1);
	CHECK(slow.performed == 0);
	CHECK(slow.canceled == 1);
	key(Key::G, true);
	slow_set->update(0.125);
	slow_set->update(0.625);
	key(Key::G, false);
	slow_set->update(0.1);
	CHECK(slow.performed == 1);
	slow_set->disable();

	Ref<InputActionSet> multi_set = make_set("Dash", InputAction::TYPE_BUTTON, "<Keyboard>/q", "multiTap(tapTime=0.2,tapDelay=0.3,tapCount=2)");
	Listener multi;
	multi.listen(multi_set->find_action("Dash"));
	multi_set->enable();
	key(Key::Q, true);
	multi_set->update(0.05);
	key(Key::Q, false);
	multi_set->update(0.1);
	CHECK(multi.performed == 0);
	key(Key::Q, true);
	multi_set->update(0.05);
	key(Key::Q, false);
	multi_set->update(0.05);
	CHECK(multi.performed == 1);
	// A single tap that is never followed is canceled after the delay.
	key(Key::Q, true);
	multi_set->update(0.05);
	key(Key::Q, false);
	multi_set->update(0.05);
	multi_set->update(0.4);
	CHECK(multi.performed == 1);
	CHECK(multi.canceled == 1);
	multi_set->disable();
}

TEST_CASE("[SceneTree][InputActions] processors on bindings and actions") {
	Ref<InputActionSet> set = make_set("Zoom", InputAction::TYPE_VALUE, "<Keyboard>/p");
	Ref<InputAction> zoom = set->find_action("Zoom");
	zoom->set_processors("scale(factor=3)");
	set->get_map_list()[0]->get_binding_list()[0]->set_processors("invert");
	set->enable();
	key(Key::P, true);
	set->update(0.016);
	CHECK((float)zoom->read_value() == doctest::Approx(-3.0));
	key(Key::P, false);
	set->update(0.016);
	set->disable();
}

TEST_CASE("[SceneTree][InputActions] pass through reports every change") {
	Ref<InputActionSet> set = make_set("Any", InputAction::TYPE_PASS_THROUGH, "<Keyboard>/k");
	Ref<InputAction> any = set->find_action("Any");
	Listener listener;
	listener.listen(any);
	set->enable();
	set->update(0.016);
	CHECK(listener.performed == 0);
	key(Key::K, true);
	set->update(0.016);
	CHECK(listener.performed == 1);
	set->update(0.016);
	CHECK(listener.performed == 1);
	key(Key::K, false);
	set->update(0.016);
	CHECK(listener.performed == 2);
	CHECK(listener.started == 0);
	set->disable();
}

TEST_CASE("[SceneTree][InputActions] control scheme groups and devices") {
	Ref<InputActionSet> set;
	set.instantiate();
	Ref<InputActionMap> map = set->add_action_map("Player");
	map->add_action("Fire", InputAction::TYPE_BUTTON);
	map->add_binding("Fire", "<Keyboard>/f", "Keyboard");
	map->add_binding("Fire", "<Gamepad>/buttonSouth", "Gamepad");
	set->add_control_scheme("Keyboard");
	set->add_control_scheme("Gamepad");
	set->enable();
	Ref<InputAction> fire = set->find_action("Fire");

	key(Key::F, true);
	set->update(0.016);
	CHECK(fire->is_pressed());

	set->set_active_control_scheme("Gamepad");
	set->update(0.016);
	CHECK_FALSE(fire->is_pressed());
	set->set_active_control_scheme("Keyboard");
	set->update(0.016);
	CHECK(fire->is_pressed());

	// Only the touch screen may be read: the keyboard no longer counts.
	PackedInt32Array touch_only;
	touch_only.push_back(InputDevices::TOUCH);
	set->set_devices(touch_only);
	set->update(0.016);
	CHECK_FALSE(fire->is_pressed());
	key(Key::F, false);
	set->disable();
}

TEST_CASE("[SceneTree][InputActions] disabling cancels what is in progress") {
	Ref<InputActionSet> set = make_set("Fire", InputAction::TYPE_BUTTON, "<Keyboard>/v");
	Ref<InputAction> fire = set->find_action("Fire");
	Listener listener;
	listener.listen(fire);
	set->enable();
	key(Key::V, true);
	set->update(0.016);
	CHECK(fire->is_in_progress());
	set->disable();
	CHECK(listener.canceled == 1);
	CHECK_FALSE(fire->is_in_progress());
	// Disabled actions do not react.
	set->update(0.016);
	CHECK(listener.started == 1);
	key(Key::V, false);
}

TEST_CASE("[InputActions] json round trip and independent instances") {
	Ref<InputActionSet> set;
	set.instantiate();
	set->set_set_name("Controls");
	Ref<InputActionMap> map = set->add_action_map("Player");
	map->add_action("Move", InputAction::TYPE_VALUE)->set_expected_control_type("Vector2");
	Ref<InputAction> jump = map->add_action("Jump", InputAction::TYPE_BUTTON);
	jump->set_interactions("hold(duration=1)");
	Dictionary parts;
	parts["up"] = "<Keyboard>/w";
	parts["down"] = "<Keyboard>/s";
	parts["left"] = "<Keyboard>/a";
	parts["right"] = "<Keyboard>/d";
	map->add_composite("Move", "2DVector(mode=2)", parts, "Keyboard");
	map->add_binding("Jump", "<Keyboard>/space", "Keyboard");
	set->add_control_scheme("Keyboard");

	const String json = set->to_json();
	Ref<InputActionSet> loaded = InputActionSet::from_json(json);
	REQUIRE(loaded.is_valid());
	CHECK(loaded->get_set_name() == "Controls");
	Ref<InputActionMap> loaded_map = loaded->find_action_map("Player");
	REQUIRE(loaded_map.is_valid());
	CHECK(loaded_map->get_action_list().size() == 2);
	CHECK(loaded_map->get_binding_list().size() == 6);
	CHECK(loaded_map->get_binding_list()[0]->is_composite());
	CHECK(loaded_map->get_binding_list()[1]->is_part_of_composite());
	CHECK(loaded->find_action("Jump")->get_interactions() == "hold(duration=1)");
	CHECK(loaded->find_action("Jump")->get_type() == InputAction::TYPE_BUTTON);
	CHECK(loaded->find_control_scheme("Keyboard").is_valid());
	CHECK(loaded->to_json() == json);

	Ref<InputActionSet> copy = set->instantiate();
	REQUIRE(copy.is_valid());
	copy->enable();
	CHECK(copy->find_action("Jump")->is_enabled());
	CHECK_FALSE(set->find_action("Jump")->is_enabled());
	copy->disable();
}

TEST_CASE("[InputActions] reads a hand written file in the common layout") {
	const String text = R"({
		"name": "Game",
		"maps": [{
			"name": "Player", "id": "11111111-1111-1111-1111-111111111111",
			"actions": [
				{"name": "Look", "type": "PassThrough", "id": "a", "expectedControlType": "Vector2", "processors": "", "interactions": "", "initialStateCheck": true},
				{"name": "Fire", "type": "Button", "id": "b", "expectedControlType": "Button", "processors": "", "interactions": ""}
			],
			"bindings": [
				{"name": "", "id": "c", "path": "<Mouse>/delta", "interactions": "", "processors": "", "groups": ";Keyboard&Mouse", "action": "Look", "isComposite": false, "isPartOfComposite": false},
				{"name": "", "id": "d", "path": "<Gamepad>/rightStick", "interactions": "", "processors": "stickDeadzone", "groups": "Gamepad", "action": "Look", "isComposite": false, "isPartOfComposite": false},
				{"name": "", "id": "e", "path": "<Mouse>/leftButton", "interactions": "", "processors": "", "groups": ";Keyboard&Mouse", "action": "Fire", "isComposite": false, "isPartOfComposite": false}
			]
		}],
		"controlSchemes": [
			{"name": "Keyboard&Mouse", "bindingGroup": "Keyboard&Mouse", "devices": [{"devicePath": "<Keyboard>", "isOptional": false, "isOR": false}, {"devicePath": "<Mouse>", "isOptional": false, "isOR": false}]},
			{"name": "Gamepad", "bindingGroup": "Gamepad", "devices": [{"devicePath": "<Gamepad>", "isOptional": false, "isOR": false}]}
		]
	})";
	Ref<InputActionSet> set = InputActionSet::from_json(text);
	REQUIRE(set.is_valid());
	CHECK(set->get_map_list().size() == 1);
	Ref<InputAction> look = set->find_action("Player/Look");
	REQUIRE(look.is_valid());
	CHECK(look->get_type() == InputAction::TYPE_PASS_THROUGH);
	CHECK(look->get_expected_control_type() == "Vector2");
	CHECK(look->get_bindings().size() == 2);
	Ref<InputControlScheme> scheme = set->find_control_scheme("Keyboard&Mouse");
	REQUIRE(scheme.is_valid());
	CHECK(scheme->get_devices().size() == 2);
	// A binding group list like ";Keyboard&Mouse" matches that scheme only.
	CHECK(set->get_map_list()[0]->get_binding_list()[0]->matches_group("Keyboard&Mouse"));
	CHECK_FALSE(set->get_map_list()[0]->get_binding_list()[0]->matches_group("Gamepad"));
	CHECK(set->get_map_list()[0]->get_binding_list()[1]->matches_group("Gamepad"));

	ERR_PRINT_OFF;
	CHECK(InputActionSet::from_json("not json").is_null());
	ERR_PRINT_ON;
}

} // namespace TestInputActions
