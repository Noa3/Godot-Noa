/**************************************************************************/
/*  input_manager.h                                                       */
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
#include "input_names.h"

#include "core/input/input_event.h"
#include "core/object/object.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/safe_refcount.h"
#include "core/variant/dictionary.h"
#include "scene/main/node.h"

// The "old style" input: named axes with gravity, sensitivity and dead zone, plus buttons and keys, as known from
// other engines' classic input managers. It reads the same state as Godot's own Input, so both styles can be mixed.
// The axes live in the project setting `input_manager/axes`.
class InputManager : public Object {
	GDCLASS(InputManager, Object);

public:
	enum AxisType {
		AXIS_TYPE_BUTTONS = 0,
		AXIS_TYPE_MOUSE_MOVEMENT = 1,
		AXIS_TYPE_JOYSTICK = 2,
	};

	struct Axis {
		String name;
		InputButtonRef negative;
		InputButtonRef positive;
		InputButtonRef alt_negative;
		InputButtonRef alt_positive;
		float gravity = 0;
		float dead = 0.001f;
		float sensitivity = 1;
		bool snap = false;
		bool invert = false;
		int type = AXIS_TYPE_BUTTONS;
		int axis = 0;
		int joy_num = 0;

		// Per frame state.
		float value = 0;
		float raw = 0;
		bool active = false;
		bool prev_active = false;
	};

private:
	static inline InputManager *singleton = nullptr;

	Vector<Axis> axes;
	Array axes_source;
	bool loaded = false;

	// Lazy start. Until the first call of the API (or the first enabled action set, rebind operation or project
	// actions asset) nothing runs per frame and no host node exists, see _activate().
	mutable SafeFlag active;

	// Frame bookkeeping. `frame` starts at 1 so that "never happened" (0) never matches.
	uint64_t frame = 1;
	uint64_t updated_frame = 0;
	double frame_dt = 1.0 / 60.0;
	uint64_t last_tick_usec = 0;

	// The connected gamepads, asked once per frame and not once per button or axis.
	mutable Vector<int> pads_cache;
	mutable uint64_t pads_frame = 0;

	HashMap<uint64_t, uint64_t> pressed_at;
	HashMap<uint64_t, uint64_t> released_at;
	uint64_t any_pressed_at = 0;
	Vector2 mouse_delta;
	Vector2 scroll_delta;
	bool touch_pressed = false;
	Vector2 touch_position;
	Vector2 touch_delta;
	HashSet<String> reported_unknown;
	Ref<InputActionSet> project_actions;
	bool project_actions_loaded = false;
	bool project_actions_enabled = false;

	void _ensure_loaded();
	void _parse_axes(const Array &p_axes);
	static Axis _axis_from_dictionary(const Dictionary &p_dict);

	void _update_axes();
	const Vector<int> &_connected_pads() const;
	bool _is_held(const InputButtonRef &p_ref) const;
	bool _pressed_this_frame(const InputButtonRef &p_ref) const;
	bool _released_this_frame(const InputButtonRef &p_ref) const;
	float _mouse_value(const Axis &p_axis) const;
	float _axis_output(const Axis &p_axis, bool p_raw) const;
	static float _joystick_value(int p_device, int p_axis);
	float _read_joystick(const Axis &p_axis) const;
	bool _find_axes(const String &p_name, Vector<int> &r_indices);
	void _report_unknown(const String &p_name);
	void _record(uint64_t p_id, bool p_pressed);

	bool _get_key_ref(const InputButtonRef &p_ref, int p_mode);
	bool _query_button(const String &p_name, int p_mode);
	bool _query_key_name(const String &p_name, int p_mode);
	bool _query_mouse(int p_button, int p_mode);

protected:
	static void _bind_methods();

public:
	static _FORCE_INLINE_ InputManager *get_singleton() { return singleton; }

	static void register_settings();
	static void install_runtime_hook();
	// Starts the per-frame work of the singleton, if there is one. Called by everything that needs the host node.
	static void request_activation();
	static Array get_default_axes();

	// Axes.
	float get_axis(const String &p_name);
	float get_axis_raw(const String &p_name);
	bool has_axis(const String &p_name);
	PackedStringArray get_axis_names();
	Array get_axes();
	void set_axes(const Array &p_axes);
	void reset_axes();

	// Buttons by the name of an axis (or of a Godot input action).
	bool get_button(const String &p_name);
	bool get_button_down(const String &p_name);
	bool get_button_up(const String &p_name);

	// Keys, mouse and anything.
	bool get_key(Key p_key);
	bool get_key_down(Key p_key);
	bool get_key_up(Key p_key);
	bool get_key_by_name(const String &p_name);
	bool get_key_down_by_name(const String &p_name);
	bool get_key_up_by_name(const String &p_name);
	bool get_mouse_button(int p_button);
	bool get_mouse_button_down(int p_button);
	bool get_mouse_button_up(int p_button);
	bool is_any_key_pressed() const;
	bool is_any_key_down() const;
	Vector2 get_mouse_delta();
	Vector2 get_mouse_scroll_delta();
	// The first finger on a touch screen.
	bool is_touch_pressed() const {
		_activate();
		return touch_pressed;
	}
	Vector2 get_touch_position() const {
		_activate();
		return touch_position;
	}
	Vector2 get_touch_delta() const {
		_activate();
		return touch_delta;
	}
	PackedStringArray get_joystick_names() const;

	// The action asset named in the project setting input_actions/project_actions, enabled while the game runs. Null if none.
	Ref<InputActionSet> get_project_actions();
	void _enable_project_actions();

	// The first call makes the runtime hook create the host node and step the axes every frame (from the end of the
	// current frame on). Events and edges (`get_*_down`/`get_*_up`, mouse and scroll deltas) are only recorded from
	// then on, so on the very first frame of use they report nothing; held state and axis values are polled and correct.
	void _activate() const { active.set(); }
	bool _is_active() const { return active.is_set(); }

	// Called by the runtime hook, or directly by tests.
	void _on_input_event(const Ref<InputEvent> &p_event);
	void _end_frame(double p_delta);
	void _end_frame_measured();
	uint64_t _get_frame() const { return frame; }

	InputManager();
	~InputManager();
};

// Lives inside the scene tree while a game runs. Sees every input event before the game's own nodes, so the
// manager knows exactly in which frame a button went down or up.
class InputManagerHost : public Node {
	GDCLASS(InputManagerHost, Node);

protected:
	virtual void input(const Ref<InputEvent> &p_event) override;
	void _notification(int p_what);

public:
	InputManagerHost();
};

VARIANT_ENUM_CAST(InputManager::AxisType);
