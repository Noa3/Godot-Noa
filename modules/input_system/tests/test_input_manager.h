/**************************************************************************/
/*  test_input_manager.h                                                  */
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

#include "../input_manager.h"
#include "../input_names.h"

#include "core/input/input.h"
#include "tests/test_macros.h"

namespace TestInputManager {

static Ref<InputEventKey> make_key(Key p_key, bool p_pressed) {
	Ref<InputEventKey> k;
	k.instantiate();
	k->set_keycode(p_key);
	k->set_physical_keycode(p_key);
	k->set_pressed(p_pressed);
	return k;
}

// Presses a key the way the engine does: the event reaches the input state and the manager.
static void send(InputManager &p_manager, const Ref<InputEvent> &p_event) {
	Input::get_singleton()->parse_input_event(p_event);
	Input::get_singleton()->flush_buffered_events();
	p_manager._on_input_event(p_event);
}

static Dictionary axis(const String &p_name, const String &p_neg, const String &p_pos, float p_gravity, float p_sens, bool p_snap = false) {
	Dictionary d;
	d["name"] = p_name;
	d["negative_button"] = p_neg;
	d["positive_button"] = p_pos;
	d["gravity"] = p_gravity;
	d["sensitivity"] = p_sens;
	d["dead"] = 0.001;
	d["snap"] = p_snap;
	return d;
}

TEST_CASE("[SceneTree][InputManager] button names") {
	CHECK(InputButtonRef::parse("a").key == Key::A);
	CHECK(InputButtonRef::parse("Left Shift").key == Key::SHIFT);
	CHECK(InputButtonRef::parse("space").key == Key::SPACE);
	CHECK(InputButtonRef::parse("return").key == Key::ENTER);
	CHECK(InputButtonRef::parse("enter").key == Key::KP_ENTER);
	CHECK(InputButtonRef::parse("f5").key == Key::F5);
	CHECK(InputButtonRef::parse("[3]").key == Key::KP_3);
	CHECK(InputButtonRef::parse("page up").key == Key::PAGEUP);
	CHECK(InputButtonRef::parse("mouse 1").kind == InputButtonRef::MOUSE);
	CHECK(InputButtonRef::parse("mouse 1").mouse == MouseButton::RIGHT);
	InputButtonRef pad = InputButtonRef::parse("joystick button 0");
	CHECK(pad.kind == InputButtonRef::JOY_BUTTON);
	CHECK(pad.joy_button == JoyButton::A);
	CHECK(pad.joy_number == 0);
	pad = InputButtonRef::parse("joystick 2 button 5");
	CHECK(pad.joy_button == JoyButton::RIGHT_SHOULDER);
	CHECK(pad.joy_number == 2);
	CHECK_FALSE(InputButtonRef::parse("").is_valid());
	CHECK_FALSE(InputButtonRef::parse("no such key xyz").is_valid());
	CHECK_FALSE(InputButtonRef::parse("mouse 99").is_valid());
}

TEST_CASE("[SceneTree][InputManager] default axes are the classic ones") {
	InputManager manager;
	manager.set_axes(InputManager::get_default_axes());
	const char *expected[] = { "Horizontal", "Vertical", "Fire1", "Fire2", "Fire3", "Jump", "Mouse X", "Mouse Y", "Mouse ScrollWheel", "Submit", "Cancel" };
	for (const char *n : expected) {
		CHECK_MESSAGE(manager.has_axis(n), n);
	}
	CHECK(manager.get_axis_names().size() == 11);
	// Horizontal and Vertical exist once for the keyboard and once for the stick.
	CHECK(manager.get_axes().size() == 18);
}

TEST_CASE("[SceneTree][InputManager] key axis moves with sensitivity and falls with gravity") {
	InputManager manager;
	Array axes;
	axes.push_back(axis("Move", "left", "right", 2, 4));
	manager.set_axes(axes);

	// The step of a frame uses the duration of the frame before it.
	manager._end_frame(0.125);
	send(manager, make_key(Key::RIGHT, true));
	CHECK(manager.get_axis_raw("Move") == doctest::Approx(1.0));
	CHECK(manager.get_axis("Move") == doctest::Approx(0.5));
	manager._end_frame(0.125);
	CHECK(manager.get_axis("Move") == doctest::Approx(1.0));
	manager._end_frame(0.125);
	CHECK(manager.get_axis("Move") == doctest::Approx(1.0));

	send(manager, make_key(Key::RIGHT, false));
	manager._end_frame(0.25);
	// Gravity 2 per second for a quarter second: half is left.
	CHECK(manager.get_axis("Move") == doctest::Approx(0.5));
	CHECK(manager.get_axis_raw("Move") == doctest::Approx(0.0));
	manager._end_frame(0.5);
	CHECK(manager.get_axis("Move") == doctest::Approx(0.0));
}

TEST_CASE("[SceneTree][InputManager] snap resets the axis when the direction changes") {
	InputManager manager;
	Array axes;
	axes.push_back(axis("Move", "left", "right", 100, 1, true));
	manager.set_axes(axes);
	manager._end_frame(0.5);
	send(manager, make_key(Key::RIGHT, true));
	CHECK(manager.get_axis("Move") == doctest::Approx(0.5));
	send(manager, make_key(Key::RIGHT, false));
	send(manager, make_key(Key::LEFT, true));
	manager._end_frame(0.25);
	// Without snap this would be 0.25; with snap it starts again from zero.
	CHECK(manager.get_axis("Move") == doctest::Approx(-0.25));
	send(manager, make_key(Key::LEFT, false));
	manager._end_frame(1.0);
}

TEST_CASE("[SceneTree][InputManager] axes with the same name give the strongest value") {
	InputManager manager;
	Array axes;
	axes.push_back(axis("Move", "", "d", 1000, 1000));
	axes.push_back(axis("Move", "", "right", 1000, 1000));
	manager.set_axes(axes);
	manager._end_frame(0.1);
	send(manager, make_key(Key::D, true));
	CHECK(manager.get_axis("Move") == doctest::Approx(1.0));
	send(manager, make_key(Key::D, false));
	manager._end_frame(0.1);
	CHECK(manager.get_axis("Move") == doctest::Approx(0.0));
}

TEST_CASE("[SceneTree][InputManager] invert") {
	InputManager manager;
	Array axes;
	Dictionary d = axis("Look", "", "k", 1000, 1000);
	d["invert"] = true;
	axes.push_back(d);
	manager.set_axes(axes);
	manager._end_frame(0.1);
	send(manager, make_key(Key::K, true));
	CHECK(manager.get_axis("Look") == doctest::Approx(-1.0));
	send(manager, make_key(Key::K, false));
	manager._end_frame(0.1);
}

TEST_CASE("[SceneTree][InputManager] axes keep stepping when nothing asks for them") {
	InputManager manager;
	Array axes;
	axes.push_back(axis("Move", "", "x", 1, 2));
	manager.set_axes(axes);
	manager._end_frame(0.25);
	send(manager, make_key(Key::X, true));
	// Two frames without a single query: the axis still moved 2 * 0.25 in each of them.
	manager._end_frame(0.25);
	manager._end_frame(0.25);
	CHECK(manager.get_axis("Move") == doctest::Approx(1.0));
	send(manager, make_key(Key::X, false));
	manager._end_frame(0.25);
}

TEST_CASE("[SceneTree][InputManager] buttons report down and up in exactly one frame") {
	InputManager manager;
	manager.set_axes(InputManager::get_default_axes());

	manager._end_frame(0.016);
	send(manager, make_key(Key::SPACE, true));
	// Same frame as the press.
	CHECK(manager.get_button_down("Jump"));
	CHECK(manager.get_button("Jump"));
	CHECK(manager.get_key(Key::SPACE));
	CHECK(manager.get_key_down(Key::SPACE));
	CHECK(manager.get_key_down_by_name("space"));
	CHECK(manager.is_any_key_down());
	manager._end_frame(0.016);
	CHECK_FALSE(manager.get_button_down("Jump"));
	CHECK(manager.get_button("Jump"));
	CHECK_FALSE(manager.get_key_down(Key::SPACE));
	CHECK_FALSE(manager.is_any_key_down());

	send(manager, make_key(Key::SPACE, false));
	CHECK(manager.get_button_up("Jump"));
	CHECK(manager.get_key_up(Key::SPACE));
	CHECK_FALSE(manager.get_button("Jump"));
	manager._end_frame(0.016);
	CHECK_FALSE(manager.get_button_up("Jump"));
}

TEST_CASE("[SceneTree][InputManager] mouse buttons, movement and wheel") {
	InputManager manager;
	manager.set_axes(InputManager::get_default_axes());

	Ref<InputEventMouseButton> click;
	click.instantiate();
	click->set_button_index(MouseButton::LEFT);
	click->set_pressed(true);
	send(manager, click);
	CHECK(manager.get_mouse_button(0));
	CHECK(manager.get_mouse_button_down(0));
	CHECK(manager.get_button_down("Fire1"));
	manager._end_frame(0.016);
	CHECK_FALSE(manager.get_mouse_button_down(0));
	click = click->duplicate();
	click->set_pressed(false);
	send(manager, click);
	CHECK(manager.get_mouse_button_up(0));
	manager._end_frame(0.016);

	Ref<InputEventMouseMotion> motion;
	motion.instantiate();
	motion->set_relative(Vector2(30, -20));
	motion->set_relative_screen_position(Vector2(30, -20));
	manager._on_input_event(motion);
	// Pixels times the default sensitivity of 0.1; up is positive.
	CHECK(manager.get_axis("Mouse X") == doctest::Approx(3.0));
	CHECK(manager.get_axis("Mouse Y") == doctest::Approx(2.0));
	manager._end_frame(0.016);
	// The next frame starts from zero again.
	CHECK(manager.get_axis("Mouse X") == doctest::Approx(0.0));

	Ref<InputEventMouseButton> wheel;
	wheel.instantiate();
	wheel->set_button_index(MouseButton::WHEEL_UP);
	wheel->set_pressed(true);
	wheel->set_factor(1);
	manager._on_input_event(wheel);
	CHECK(manager.get_axis("Mouse ScrollWheel") == doctest::Approx(0.1));
	CHECK(manager.get_mouse_scroll_delta().y == doctest::Approx(1.0));
	manager._end_frame(0.016);
}

TEST_CASE("[SceneTree][InputManager] stays idle until the first use") {
	InputManager manager;
	CHECK_FALSE(manager._is_active());
	// Looking at the axis definitions is not use.
	CHECK(manager.has_axis("Horizontal"));
	CHECK(manager.get_axis_names().size() > 0);
	CHECK(manager.get_axes().size() > 0);
	manager.reset_axes();
	CHECK(manager.is_any_key_pressed() == Input::get_singleton()->is_anything_pressed());
	CHECK_FALSE(manager._is_active());

	// The first query starts it, whichever kind it is.
	CHECK(manager.get_axis("Horizontal") == doctest::Approx(0.0));
	CHECK(manager._is_active());

	InputManager by_button;
	by_button.get_button_down("Jump");
	CHECK(by_button._is_active());

	InputManager by_key;
	by_key.get_key(Key::SPACE);
	CHECK(by_key._is_active());

	InputManager by_mouse;
	by_mouse.get_mouse_delta();
	CHECK(by_mouse._is_active());

	// So does defining axes.
	InputManager by_definition;
	by_definition.set_axes(Array());
	CHECK(by_definition._is_active());
}

TEST_CASE("[SceneTree][InputManager] the first query after the start sees the held keys and the new events") {
	InputManager manager;
	manager.set_axes(InputManager::get_default_axes());
	// Frames pass before anyone asks; the manager does not see them.
	manager._end_frame(0.016);
	manager._end_frame(0.016);
	// Held state is polled, so it is right on the first call.
	Input::get_singleton()->parse_input_event(make_key(Key::D, true));
	Input::get_singleton()->flush_buffered_events();
	CHECK(manager.get_key(Key::D));
	CHECK(manager.get_axis_raw("Horizontal") == doctest::Approx(1.0));
	// The press was not recorded (no events reached the manager), so there is no edge for it.
	CHECK_FALSE(manager.get_key_down(Key::D));
	// An event that reaches the manager after the start has its edge as usual.
	send(manager, make_key(Key::D, false));
	manager._end_frame(0.016);
	send(manager, make_key(Key::D, true));
	CHECK(manager.get_key_down(Key::D));
	manager._end_frame(0.016);
	send(manager, make_key(Key::D, false));
	manager._end_frame(0.016);
}

TEST_CASE("[SceneTree][InputManager] unknown names fall back to Godot actions") {
	InputManager manager;
	manager.set_axes(Array());
	CHECK_FALSE(manager.has_axis("ui_accept"));
	// ui_accept exists as a Godot action: it counts as a button and as a 0..1 axis.
	ERR_PRINT_OFF;
	CHECK_FALSE(manager.get_button("no_such_thing"));
	CHECK(manager.get_axis("no_such_thing") == doctest::Approx(0.0));
	ERR_PRINT_ON;
}

} // namespace TestInputManager
