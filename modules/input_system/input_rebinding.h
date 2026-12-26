/**************************************************************************/
/*  input_rebinding.h                                                     */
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
#include "core/object/ref_counted.h"

namespace InputControlLookup {
// The control path an input event stands for, such as "<Keyboard>/space" or "<Gamepad>/leftStick/up".
// Empty if the event is not a press (or a push far enough) of something that can be bound.
String path_from_event(const Ref<InputEvent> &p_event);
// Reverse of the gamepad button names of control paths.
String gamepad_button_name(JoyButton p_button);
} // namespace InputControlLookup

// Waits for the player to press something and puts it on a binding. Typical use: the "press a key" step of a
// rebinding screen.
//
//     var op := InputRebindOperation.new()
//     op.binding = action.get_bindings()[0]
//     op.completed.connect(func(path): label.text = path)
//     op.start()
class InputRebindOperation : public RefCounted {
	GDCLASS(InputRebindOperation, RefCounted);

	Ref<InputBinding> binding;
	Vector<String> cancel_paths;
	Vector<String> excluded_paths;
	int allowed_classes = 7;
	bool apply_automatically = true;
	bool running = false;

	static inline Vector<InputRebindOperation *> operations;

protected:
	static void _bind_methods();

public:
	void set_binding(const Ref<InputBinding> &p_binding) { binding = p_binding; }
	Ref<InputBinding> get_binding() const { return binding; }
	void set_cancel_paths(const PackedStringArray &p_paths);
	PackedStringArray get_cancel_paths() const;
	void set_excluded_paths(const PackedStringArray &p_paths);
	PackedStringArray get_excluded_paths() const;
	// Which device kinds are listened to: 1 keyboard and mouse, 2 gamepad, 4 touch (a sum). The default is all.
	void set_allowed_device_classes(int p_classes) { allowed_classes = p_classes; }
	int get_allowed_device_classes() const { return allowed_classes; }
	void set_apply_automatically(bool p_apply) { apply_automatically = p_apply; }
	bool get_apply_automatically() const { return apply_automatically; }

	void start();
	void cancel();
	bool is_running() const { return running; }

	// Called by the runtime for every input event. Returns true if the event was used up.
	static bool _dispatch(const Ref<InputEvent> &p_event);
	bool _handle(const Ref<InputEvent> &p_event);

	InputRebindOperation();
	~InputRebindOperation();
};
