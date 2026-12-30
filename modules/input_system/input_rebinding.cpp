/**************************************************************************/
/*  input_rebinding.cpp                                                   */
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

#include "input_rebinding.h"

#include "input_manager.h"
#include "input_player.h"

#include "core/object/class_db.h"

namespace InputControlLookup {

String gamepad_button_name(JoyButton p_button) {
	switch (p_button) {
		case JoyButton::A:
			return "buttonSouth";
		case JoyButton::B:
			return "buttonEast";
		case JoyButton::X:
			return "buttonWest";
		case JoyButton::Y:
			return "buttonNorth";
		case JoyButton::LEFT_SHOULDER:
			return "leftShoulder";
		case JoyButton::RIGHT_SHOULDER:
			return "rightShoulder";
		case JoyButton::LEFT_STICK:
			return "leftStickPress";
		case JoyButton::RIGHT_STICK:
			return "rightStickPress";
		case JoyButton::BACK:
			return "select";
		case JoyButton::START:
			return "start";
		case JoyButton::DPAD_UP:
			return "dpad/up";
		case JoyButton::DPAD_DOWN:
			return "dpad/down";
		case JoyButton::DPAD_LEFT:
			return "dpad/left";
		case JoyButton::DPAD_RIGHT:
			return "dpad/right";
		default:
			return String();
	}
}

String path_from_event(const Ref<InputEvent> &p_event) {
	Ref<InputEventKey> key = p_event;
	if (key.is_valid()) {
		if (!key->is_pressed() || key->is_echo()) {
			return String();
		}
		Key code = key->get_physical_keycode();
		if (code == Key::NONE) {
			code = key->get_keycode();
		}
		const String name = name_from_key(code);
		return name.is_empty() ? String() : "<Keyboard>/" + name;
	}
	Ref<InputEventMouseButton> mouse = p_event;
	if (mouse.is_valid()) {
		if (!mouse->is_pressed()) {
			return String();
		}
		switch (mouse->get_button_index()) {
			case MouseButton::LEFT:
				return "<Mouse>/leftButton";
			case MouseButton::RIGHT:
				return "<Mouse>/rightButton";
			case MouseButton::MIDDLE:
				return "<Mouse>/middleButton";
			case MouseButton::MB_XBUTTON1:
				return "<Mouse>/backButton";
			case MouseButton::MB_XBUTTON2:
				return "<Mouse>/forwardButton";
			case MouseButton::WHEEL_UP:
				return "<Mouse>/scroll/up";
			case MouseButton::WHEEL_DOWN:
				return "<Mouse>/scroll/down";
			default:
				return String();
		}
	}
	Ref<InputEventJoypadButton> button = p_event;
	if (button.is_valid()) {
		if (!button->is_pressed()) {
			return String();
		}
		const String name = gamepad_button_name(button->get_button_index());
		return name.is_empty() ? String() : "<Gamepad>/" + name;
	}
	Ref<InputEventJoypadMotion> motion = p_event;
	if (motion.is_valid()) {
		const float v = motion->get_axis_value();
		if (Math::abs(v) < 0.6f) {
			return String();
		}
		switch (motion->get_axis()) {
			case JoyAxis::LEFT_X:
				return v < 0 ? "<Gamepad>/leftStick/left" : "<Gamepad>/leftStick/right";
			case JoyAxis::LEFT_Y:
				return v < 0 ? "<Gamepad>/leftStick/up" : "<Gamepad>/leftStick/down";
			case JoyAxis::RIGHT_X:
				return v < 0 ? "<Gamepad>/rightStick/left" : "<Gamepad>/rightStick/right";
			case JoyAxis::RIGHT_Y:
				return v < 0 ? "<Gamepad>/rightStick/up" : "<Gamepad>/rightStick/down";
			case JoyAxis::TRIGGER_LEFT:
				return "<Gamepad>/leftTrigger";
			case JoyAxis::TRIGGER_RIGHT:
				return "<Gamepad>/rightTrigger";
			default:
				return String();
		}
	}
	return String();
}

} // namespace InputControlLookup

void InputRebindOperation::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_binding", "binding"), &InputRebindOperation::set_binding);
	ClassDB::bind_method(D_METHOD("get_binding"), &InputRebindOperation::get_binding);
	ClassDB::bind_method(D_METHOD("set_cancel_paths", "paths"), &InputRebindOperation::set_cancel_paths);
	ClassDB::bind_method(D_METHOD("get_cancel_paths"), &InputRebindOperation::get_cancel_paths);
	ClassDB::bind_method(D_METHOD("set_excluded_paths", "paths"), &InputRebindOperation::set_excluded_paths);
	ClassDB::bind_method(D_METHOD("get_excluded_paths"), &InputRebindOperation::get_excluded_paths);
	ClassDB::bind_method(D_METHOD("set_allowed_device_classes", "classes"), &InputRebindOperation::set_allowed_device_classes);
	ClassDB::bind_method(D_METHOD("get_allowed_device_classes"), &InputRebindOperation::get_allowed_device_classes);
	ClassDB::bind_method(D_METHOD("set_apply_automatically", "apply"), &InputRebindOperation::set_apply_automatically);
	ClassDB::bind_method(D_METHOD("get_apply_automatically"), &InputRebindOperation::get_apply_automatically);
	ClassDB::bind_method(D_METHOD("start"), &InputRebindOperation::start);
	ClassDB::bind_method(D_METHOD("cancel"), &InputRebindOperation::cancel);
	ClassDB::bind_method(D_METHOD("is_running"), &InputRebindOperation::is_running);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "binding", PROPERTY_HINT_RESOURCE_TYPE, "InputBinding"), "set_binding", "get_binding");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "cancel_paths"), "set_cancel_paths", "get_cancel_paths");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "excluded_paths"), "set_excluded_paths", "get_excluded_paths");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "allowed_device_classes", PROPERTY_HINT_FLAGS, "Keyboard and Mouse:1,Gamepad:2,Touch:4"), "set_allowed_device_classes", "get_allowed_device_classes");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "apply_automatically"), "set_apply_automatically", "get_apply_automatically");

	ADD_SIGNAL(MethodInfo("completed", PropertyInfo(Variant::STRING, "path")));
	ADD_SIGNAL(MethodInfo("canceled"));
}

InputRebindOperation::InputRebindOperation() {
	cancel_paths.push_back("<Keyboard>/escape");
}

InputRebindOperation::~InputRebindOperation() {
	operations.erase(this);
}

void InputRebindOperation::set_cancel_paths(const PackedStringArray &p_paths) {
	cancel_paths.clear();
	for (const String &s : p_paths) {
		cancel_paths.push_back(s);
	}
}

PackedStringArray InputRebindOperation::get_cancel_paths() const {
	PackedStringArray out;
	for (const String &s : cancel_paths) {
		out.push_back(s);
	}
	return out;
}

void InputRebindOperation::set_excluded_paths(const PackedStringArray &p_paths) {
	excluded_paths.clear();
	for (const String &s : p_paths) {
		excluded_paths.push_back(s);
	}
}

PackedStringArray InputRebindOperation::get_excluded_paths() const {
	PackedStringArray out;
	for (const String &s : excluded_paths) {
		out.push_back(s);
	}
	return out;
}

void InputRebindOperation::start() {
	if (running) {
		return;
	}
	running = true;
	// The list holds no reference: whoever started the operation keeps it alive, as long as it wants the answer.
	operations.push_back(this);
	// The host node hands the events to the operation.
	InputManager::request_activation();
}

void InputRebindOperation::cancel() {
	if (!running) {
		return;
	}
	running = false;
	operations.erase(this);
	emit_signal(SNAME("canceled"));
}

bool InputRebindOperation::_handle(const Ref<InputEvent> &p_event) {
	const String path = InputControlLookup::path_from_event(p_event);
	if (path.is_empty()) {
		return false;
	}
	int device_class = 0;
	int device = 0;
	InputPlayer::classify_event(p_event, device_class, device);
	if (!(allowed_classes & device_class)) {
		return false;
	}
	for (const String &c : cancel_paths) {
		if (c.nocasecmp_to(path) == 0) {
			cancel();
			return true;
		}
	}
	for (const String &e : excluded_paths) {
		if (e.nocasecmp_to(path) == 0) {
			return false;
		}
	}
	running = false;
	operations.erase(this);
	Ref<InputBinding> target = binding;
	if (apply_automatically && target.is_valid()) {
		target->set_override_path(path);
	}
	emit_signal(SNAME("completed"), path);
	return true;
}

bool InputRebindOperation::_dispatch(const Ref<InputEvent> &p_event) {
	if (operations.is_empty()) {
		return false;
	}
	// A copy: handling may start or stop operations.
	const Vector<InputRebindOperation *> list = operations;
	for (InputRebindOperation *op : list) {
		if (operations.has(op) && op->_handle(p_event)) {
			return true;
		}
	}
	return false;
}
