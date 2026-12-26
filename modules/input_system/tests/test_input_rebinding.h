/**************************************************************************/
/*  test_input_rebinding.h                                                */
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
#include "../input_glyphs.h"
#include "../input_rebinding.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "scene/resources/image_texture.h"
#include "tests/test_macros.h"

namespace TestInputRebinding {

static Ref<InputEventKey> key_event(Key p_key, bool p_pressed) {
	Ref<InputEventKey> k;
	k.instantiate();
	k->set_keycode(p_key);
	k->set_physical_keycode(p_key);
	k->set_pressed(p_pressed);
	return k;
}

static Ref<InputActionSet> make_set() {
	Ref<InputActionSet> set;
	set.instantiate();
	Ref<InputActionMap> map = set->add_action_map("Player");
	map->add_action("Jump", InputAction::TYPE_BUTTON);
	map->add_binding("Jump", "<Keyboard>/space", "Keyboard");
	map->add_binding("Jump", "<Gamepad>/buttonSouth", "Gamepad");
	map->add_action("Move", InputAction::TYPE_VALUE)->set_expected_control_type("Vector2");
	Dictionary parts;
	parts["up"] = "<Keyboard>/w";
	parts["down"] = "<Keyboard>/s";
	parts["left"] = "<Keyboard>/a";
	parts["right"] = "<Keyboard>/d";
	map->add_composite("Move", "2DVector", parts, "Keyboard");
	return set;
}

TEST_CASE("[InputRebinding] keys and events become control paths and back") {
	const Key keys[] = { Key::A, Key::Z, Key::KEY_0, Key::KEY_7, Key::SPACE, Key::ENTER, Key::ESCAPE, Key::TAB, Key::UP, Key::LEFT, Key::F1, Key::F12, Key::KP_5, Key::SHIFT, Key::CTRL, Key::ALT, Key::PAGEUP, Key::MINUS, Key::COMMA, Key::QUOTELEFT };
	for (Key k : keys) {
		const String name = InputControlLookup::name_from_key(k);
		CHECK_MESSAGE(!name.is_empty(), "no name for key ", (int)k);
		const Vector<InputControl> parsed = InputControl::parse("<Keyboard>/" + name);
		REQUIRE_MESSAGE(parsed.size() == 1, name);
		CHECK_MESSAGE(parsed[0].key == k, name);
	}
	CHECK(InputControlLookup::path_from_event(key_event(Key::W, true)) == "<Keyboard>/w");
	CHECK(InputControlLookup::path_from_event(key_event(Key::W, false)).is_empty());

	Ref<InputEventMouseButton> mouse;
	mouse.instantiate();
	mouse->set_button_index(MouseButton::RIGHT);
	mouse->set_pressed(true);
	CHECK(InputControlLookup::path_from_event(mouse) == "<Mouse>/rightButton");

	Ref<InputEventJoypadButton> pad;
	pad.instantiate();
	pad->set_button_index(JoyButton::X);
	pad->set_pressed(true);
	CHECK(InputControlLookup::path_from_event(pad) == "<Gamepad>/buttonWest");
	CHECK(InputControl::parse(InputControlLookup::path_from_event(pad))[0].button == JoyButton::X);

	Ref<InputEventJoypadMotion> stick;
	stick.instantiate();
	stick->set_axis(JoyAxis::LEFT_Y);
	stick->set_axis_value(-0.9f);
	CHECK(InputControlLookup::path_from_event(stick) == "<Gamepad>/leftStick/up");
	stick->set_axis_value(0.3f);
	CHECK(InputControlLookup::path_from_event(stick).is_empty());
}

TEST_CASE("[InputRebinding] interactive rebinding") {
	Ref<InputActionSet> set = make_set();
	Ref<InputBinding> binding = set->find_action("Jump")->get_bindings()[0];
	REQUIRE(binding.is_valid());

	struct Result : public Object {
		String path;
		int canceled = 0;
		void on_completed(const String &p_path) { path = p_path; }
		void on_canceled() { canceled++; }
	} result;

	Ref<InputRebindOperation> op;
	op.instantiate();
	op->set_binding(binding);
	op->connect("completed", callable_mp(&result, &Result::on_completed));
	op->connect("canceled", callable_mp(&result, &Result::on_canceled));

	// Nothing happens before it is started.
	CHECK_FALSE(InputRebindOperation::_dispatch(key_event(Key::E, true)));
	op->start();
	CHECK(op->is_running());
	// A release or a key repeat does not count.
	CHECK_FALSE(InputRebindOperation::_dispatch(key_event(Key::E, false)));
	CHECK(InputRebindOperation::_dispatch(key_event(Key::E, true)));
	CHECK_FALSE(op->is_running());
	CHECK(result.path == "<Keyboard>/e");
	CHECK(binding->get_override_path() == "<Keyboard>/e");
	CHECK(binding->get_effective_path() == "<Keyboard>/e");
	CHECK(binding->get_control_path() == "<Keyboard>/space");

	// Canceling with escape leaves the binding alone.
	op->start();
	CHECK(InputRebindOperation::_dispatch(key_event(Key::ESCAPE, true)));
	CHECK(result.canceled == 1);
	CHECK(binding->get_override_path() == "<Keyboard>/e");

	// Excluded controls are ignored, only the allowed device class is listened to.
	PackedStringArray excluded;
	excluded.push_back("<Keyboard>/f1");
	op->set_excluded_paths(excluded);
	op->set_allowed_device_classes(1);
	op->start();
	CHECK_FALSE(InputRebindOperation::_dispatch(key_event(Key::F1, true)));
	Ref<InputEventJoypadButton> pad;
	pad.instantiate();
	pad->set_button_index(JoyButton::A);
	pad->set_pressed(true);
	CHECK_FALSE(InputRebindOperation::_dispatch(pad));
	CHECK(InputRebindOperation::_dispatch(key_event(Key::Q, true)));
	CHECK(result.path == "<Keyboard>/q");

	// Not applied automatically: only reported.
	op->set_apply_automatically(false);
	binding->remove_override();
	op->start();
	CHECK(InputRebindOperation::_dispatch(key_event(Key::R, true)));
	CHECK(result.path == "<Keyboard>/r");
	CHECK(binding->get_override_path().is_empty());
}

TEST_CASE("[SceneTree][InputRebinding] an override changes what is read, and it is saved apart from the asset") {
	Ref<InputActionSet> set = make_set();
	Ref<InputBinding> binding = set->find_action("Jump")->get_bindings()[0];
	binding->set_override_path("<Keyboard>/j");
	set->enable();
	Ref<InputAction> jump = set->find_action("Jump");

	Ref<InputEventKey> space = key_event(Key::SPACE, true);
	Input::get_singleton()->parse_input_event(space);
	Input::get_singleton()->flush_buffered_events();
	set->update(0.016);
	CHECK_FALSE(jump->is_pressed());
	Input::get_singleton()->parse_input_event(key_event(Key::SPACE, false));
	Input::get_singleton()->parse_input_event(key_event(Key::J, true));
	Input::get_singleton()->flush_buffered_events();
	set->update(0.016);
	CHECK(jump->is_pressed());
	Input::get_singleton()->parse_input_event(key_event(Key::J, false));
	Input::get_singleton()->flush_buffered_events();
	set->update(0.016);
	set->disable();

	// The asset text stays as it was; only the overrides carry the change.
	CHECK(set->to_json().contains("<Keyboard>/space"));
	CHECK_FALSE(set->to_json().contains("<Keyboard>/j\""));
	const String saved = set->save_binding_overrides_as_json();
	CHECK(saved.contains("<Keyboard>/j"));

	Ref<InputActionSet> fresh = make_set();
	// Different ids: nothing matches.
	fresh->load_binding_overrides_from_json(saved);
	CHECK(Ref<InputBinding>(fresh->find_action("Jump")->get_bindings()[0])->get_override_path().is_empty());

	// Same set through JSON: ids are kept, so the override finds its binding.
	Ref<InputActionSet> twin = InputActionSet::from_json(set->to_json());
	twin->load_binding_overrides_from_json(saved);
	CHECK(Ref<InputBinding>(twin->find_action("Jump")->get_bindings()[0])->get_override_path() == "<Keyboard>/j");
	twin->remove_all_binding_overrides();
	CHECK(Ref<InputBinding>(twin->find_action("Jump")->get_bindings()[0])->get_override_path().is_empty());

	// Copies keep the overrides.
	Ref<InputActionSet> copy = set->instantiate();
	CHECK(Ref<InputBinding>(copy->find_action("Jump")->get_bindings()[0])->get_override_path() == "<Keyboard>/j");

	// Double use is found.
	CHECK(set->find_bindings_with_path("<Keyboard>/j").size() == 1);
	CHECK(set->find_bindings_with_path("<Keyboard>/space").size() == 0);
	CHECK(set->find_bindings_with_path("<Keyboard>/w", "Gamepad").size() == 0);
	CHECK(set->find_bindings_with_path("<Keyboard>/w", "Keyboard").size() == 1);
}

TEST_CASE("[InputRebinding] names and glyph ids") {
	CHECK(InputGlyphs::get_display_name("<Keyboard>/space") == "Space");
	CHECK(InputGlyphs::get_display_name("<Keyboard>/e") == "E");
	CHECK(InputGlyphs::get_display_name("<Keyboard>/leftArrow") == "Left Arrow");
	CHECK(InputGlyphs::get_display_name("<Keyboard>/escape") == "Esc");
	CHECK(InputGlyphs::get_display_name("<Mouse>/leftButton") == "Left Mouse Button");
	CHECK(InputGlyphs::get_display_name("<Gamepad>/buttonSouth", "xbox") == "A");
	CHECK(InputGlyphs::get_display_name("<Gamepad>/buttonSouth", "playstation") == "Cross");
	CHECK(InputGlyphs::get_display_name("<Gamepad>/buttonSouth", "nintendo") == "B");
	CHECK(InputGlyphs::get_display_name("<Gamepad>/leftTrigger", "playstation") == "L2");
	CHECK(InputGlyphs::get_display_name("<Gamepad>/leftStick/up") == "Left Stick Up");
	CHECK(InputGlyphs::get_display_name("<Gamepad>/dpad") == "D-Pad");
	CHECK(InputGlyphs::get_glyph_id("<Keyboard>/space") == "keyboard/space");
	CHECK(InputGlyphs::get_glyph_id("<Gamepad>/buttonSouth", "playstation") == "playstation/button_south");
	CHECK(InputGlyphs::get_glyph_id("<Gamepad>/leftStick/up", "xbox") == "xbox/left_stick_up");
	CHECK(InputGlyphs::get_glyph_id("<Mouse>/leftButton") == "mouse/left_button");
	CHECK(InputGlyphs::get_style_for_device(-1) == "keyboard");

	Ref<InputActionSet> set = make_set();
	Ref<InputAction> jump = set->find_action("Jump");
	CHECK(jump->get_display_string("Keyboard") == "Space");
	CHECK(jump->get_display_string("Gamepad", "playstation") == "Cross");
	CHECK(set->find_action("Move")->get_display_string("Keyboard") == "W/S/A/D");
	Ref<InputBinding>(jump->get_bindings()[0])->set_override_path("<Keyboard>/e");
	CHECK(jump->get_display_string("Keyboard") == "E");

	Ref<InputGlyphSet> glyphs;
	glyphs.instantiate();
	Ref<ImageTexture> texture;
	texture.instantiate();
	Dictionary d;
	d["keyboard/space"] = texture;
	d["generic/button_south"] = texture;
	glyphs->set_glyphs(d);
	CHECK(glyphs->get_glyph("<Keyboard>/space").is_valid());
	CHECK(glyphs->get_glyph("<Gamepad>/buttonSouth", "playstation").is_valid());
	CHECK(glyphs->get_glyph("<Keyboard>/e").is_null());
}

} // namespace TestInputRebinding
