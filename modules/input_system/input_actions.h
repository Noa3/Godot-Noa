/**************************************************************************/
/*  input_actions.h                                                       */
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

#include "input_controls.h"
#include "input_specs.h"

#include "core/io/resource.h"
#include "core/object/ref_counted.h"
#include "core/variant/typed_array.h"

class InputAction;
class InputActionMap;
class InputActionSet;

// What a callback of an action is told: which action, which phase, the value and how long it has been going.
class InputActionContext : public RefCounted {
	GDCLASS(InputActionContext, RefCounted);

public:
	Ref<InputAction> action;
	int phase = 0;
	Variant value;
	String interaction;
	double time = 0;
	double start_time = 0;

protected:
	static void _bind_methods();

public:
	Ref<InputAction> get_action() const { return action; }
	int get_phase() const { return phase; }
	Variant get_value() const { return value; }
	String get_interaction() const { return interaction; }
	double get_time() const { return time; }
	double get_start_time() const { return start_time; }
	double get_duration() const { return time - start_time; }
	bool is_started() const;
	bool is_performed() const;
	bool is_canceled() const;
	bool get_value_as_bool() const;
};

// One physical input bound to an action, or a composite (several inputs forming one value), or a part of one.
class InputBinding : public Resource {
	GDCLASS(InputBinding, Resource);

	String id;
	String name;
	String path;
	String interactions;
	String processors;
	String groups;
	String action;
	String override_path;
	bool composite = false;
	bool part_of_composite = false;

	mutable String parsed_path;
	mutable Vector<InputControl> parsed_controls;
	mutable String parsed_processors_text;
	mutable Vector<InputSpec> parsed_processors;

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;

public:
	void set_id(const String &p_id) { id = p_id; }
	String get_id() const { return id; }
	void set_binding_name(const String &p_name) { name = p_name; }
	String get_binding_name() const { return name; }
	void set_control_path(const String &p_path) { path = p_path; }
	String get_control_path() const { return path; }
	// A path chosen by the player. It replaces the control path while set; the original stays for "reset to default".
	void set_override_path(const String &p_path) { override_path = p_path; }
	String get_override_path() const { return override_path; }
	String get_effective_path() const { return override_path.is_empty() ? path : override_path; }
	void remove_override() { override_path = String(); }
	void set_interactions(const String &p_text) { interactions = p_text; }
	String get_interactions() const { return interactions; }
	void set_processors(const String &p_text) { processors = p_text; }
	String get_processors() const { return processors; }
	void set_groups(const String &p_groups) { groups = p_groups; }
	String get_groups() const { return groups; }
	void set_action(const String &p_action) { action = p_action; }
	String get_action() const { return action; }
	void set_composite(bool p_composite) { composite = p_composite; }
	bool is_composite() const { return composite; }
	void set_part_of_composite(bool p_part) { part_of_composite = p_part; }
	bool is_part_of_composite() const { return part_of_composite; }

	// Whether the binding is used with the control scheme whose binding group is given (empty: any).
	bool matches_group(const String &p_group) const;
	const Vector<InputControl> &get_controls() const;
	const Vector<InputSpec> &get_processor_specs() const;
	InputValue read(const InputDevices &p_devices) const;
};

class InputAction : public Resource {
	GDCLASS(InputAction, Resource);

public:
	enum ActionType {
		TYPE_VALUE,
		TYPE_BUTTON,
		TYPE_PASS_THROUGH,
	};
	enum Phase {
		PHASE_DISABLED,
		PHASE_WAITING,
		PHASE_STARTED,
		PHASE_PERFORMED,
		PHASE_CANCELED,
	};

private:
	String id;
	String name;
	ActionType type = TYPE_VALUE;
	String expected_control_type;
	String interactions;
	String processors;

	// Run time state, never saved.
	bool enabled = false;
	Phase phase = PHASE_DISABLED;
	bool in_progress = false;
	bool pressed = false;
	InputValue value;
	InputValue previous_value;
	double start_time = 0;
	uint64_t pressed_frame = 0;
	uint64_t released_frame = 0;
	uint64_t performed_frame = 0;
	uint64_t started_frame = 0;
	uint64_t canceled_frame = 0;
	uint64_t current_frame = 0;
	double current_time = 0;
	InputActionMap *map = nullptr;

	struct Interaction {
		String text;
		InputSpec spec;
		int stage = 0;
		double press_time = 0;
		double last_release = 0;
		int taps = 0;
		bool performed = false;
		bool dead = false;
	};
	Vector<Interaction> running;
	String running_text;

	void _emit(Phase p_phase, const String &p_interaction, bool p_finishes);
	void _run_interactions(bool p_pressed, bool p_press_edge, bool p_release_edge);
	void _run_default(bool p_pressed, bool p_press_edge, bool p_release_edge);
	String _collect_interactions(const Vector<Ref<InputBinding>> &p_bindings) const;
	bool _read_bindings(const Vector<Ref<InputBinding>> &p_bindings, const InputDevices &p_devices, const String &p_group, InputValue &r_value) const;
	static InputValue _read_composite(const Ref<InputBinding> &p_composite, const HashMap<String, String> &p_parts, const InputDevices &p_devices);

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;

public:
	void set_id(const String &p_id) { id = p_id; }
	String get_id() const { return id; }
	// Renaming also points the bindings of the same action map at the new name.
	void set_action_name(const String &p_name);
	String get_action_name() const { return name; }
	void set_type(ActionType p_type) { type = p_type; }
	ActionType get_type() const { return type; }
	void set_expected_control_type(const String &p_type) { expected_control_type = p_type; }
	String get_expected_control_type() const { return expected_control_type; }
	void set_interactions(const String &p_text) { interactions = p_text; }
	String get_interactions() const { return interactions; }
	void set_processors(const String &p_text) { processors = p_text; }
	String get_processors() const { return processors; }

	void enable();
	void disable();
	bool is_enabled() const { return enabled; }
	Phase get_phase() const { return phase; }
	bool is_in_progress() const { return in_progress; }
	Variant read_value() const;
	bool read_value_as_bool() const;
	bool is_pressed() const { return pressed; }
	bool was_pressed_this_frame() const { return pressed_frame != 0 && pressed_frame == current_frame; }
	bool was_released_this_frame() const { return released_frame != 0 && released_frame == current_frame; }
	bool was_performed_this_frame() const { return performed_frame != 0 && performed_frame == current_frame; }
	bool was_started_this_frame() const { return started_frame != 0 && started_frame == current_frame; }
	bool was_canceled_this_frame() const { return canceled_frame != 0 && canceled_frame == current_frame; }
	Ref<InputActionMap> get_action_map() const;
	TypedArray<InputBinding> get_bindings() const;
	// The name of the control that drives the action in a binding group and style, for prompts: "Space", "A", "W/A/S/D".
	String get_display_string(const String &p_group = String(), const String &p_style = "xbox") const;

	void _set_map(InputActionMap *p_map) { map = p_map; }
	// One step. `p_bindings` are all bindings of the map this action belongs to.
	void _update(const Vector<Ref<InputBinding>> &p_bindings, const InputDevices &p_devices, const String &p_group, double p_time, uint64_t p_frame);
};

class InputActionMap : public Resource {
	GDCLASS(InputActionMap, Resource);

	String id;
	String name;
	Vector<Ref<InputAction>> actions;
	Vector<Ref<InputBinding>> bindings;
	InputActionSet *set = nullptr;

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;

public:
	TypedArray<InputAction> _get_actions() const;
	void _set_actions(const TypedArray<InputAction> &p_actions);
	TypedArray<InputBinding> _get_bindings() const;
	void _set_bindings(const TypedArray<InputBinding> &p_bindings);

	void set_id(const String &p_id) { id = p_id; }
	String get_id() const { return id; }
	void set_map_name(const String &p_name) { name = p_name; }
	String get_map_name() const { return name; }

	Ref<InputAction> find_action(const String &p_name) const;
	Ref<InputAction> add_action(const String &p_name, InputAction::ActionType p_type = InputAction::TYPE_VALUE);
	Ref<InputBinding> add_binding(const String &p_action, const String &p_path, const String &p_groups = String());
	// A composite and its parts: parts maps part names ("up", "negative", ...) to paths.
	Ref<InputBinding> add_composite(const String &p_action, const String &p_composite, const Dictionary &p_parts, const String &p_groups = String());
	TypedArray<InputBinding> get_bindings_for_action(const String &p_action) const;
	const Vector<Ref<InputAction>> &get_action_list() const { return actions; }
	const Vector<Ref<InputBinding>> &get_binding_list() const { return bindings; }

	void enable();
	void disable();
	bool is_enabled() const;

	void set_owner_set(InputActionSet *p_set) { set = p_set; }
	InputActionSet *get_owner_set() const { return set; }
	void _relink();
};

class InputControlScheme : public Resource {
	GDCLASS(InputControlScheme, Resource);

	String name;
	String binding_group;
	// Entries: { "device_path": "<Keyboard>", "optional": false }
	TypedArray<Dictionary> devices;

protected:
	static void _bind_methods();

public:
	void set_scheme_name(const String &p_name) { name = p_name; }
	String get_scheme_name() const { return name; }
	void set_binding_group(const String &p_group) { binding_group = p_group; }
	String get_binding_group() const { return binding_group; }
	void set_devices(const TypedArray<Dictionary> &p_devices) { devices = p_devices; }
	TypedArray<Dictionary> get_devices() const { return devices; }
};

class InputActionSet : public Resource {
	GDCLASS(InputActionSet, Resource);

	String name;
	Vector<Ref<InputActionMap>> maps;
	Vector<Ref<InputControlScheme>> schemes;
	String active_scheme;
	InputDevices device_filter;
	double time = 0;
	uint64_t frame = 0;

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;

public:
	TypedArray<InputActionMap> _get_maps() const;
	void _set_maps(const TypedArray<InputActionMap> &p_maps);
	TypedArray<InputControlScheme> _get_schemes() const;
	void _set_schemes(const TypedArray<InputControlScheme> &p_schemes);

	void set_set_name(const String &p_name) { name = p_name; }
	String get_set_name() const { return name; }

	Ref<InputActionMap> find_action_map(const String &p_name) const;
	// "Map/Action" or just "Action" (the first map that has it).
	Ref<InputAction> find_action(const String &p_path) const;
	Ref<InputControlScheme> find_control_scheme(const String &p_name) const;
	Ref<InputActionMap> add_action_map(const String &p_name);
	Ref<InputControlScheme> add_control_scheme(const String &p_name, const String &p_binding_group = String());
	const Vector<Ref<InputActionMap>> &get_map_list() const { return maps; }
	const Vector<Ref<InputControlScheme>> &get_scheme_list() const { return schemes; }

	void enable();
	void disable();
	bool is_enabled() const;
	void set_devices(const PackedInt32Array &p_devices);
	PackedInt32Array get_devices() const;
	void set_active_control_scheme(const String &p_name);
	String get_active_control_scheme() const { return active_scheme; }
	String get_active_binding_group() const;

	// One step of all enabled maps; the runtime calls this every frame for enabled sets.
	void update(double p_delta);
	Ref<InputActionSet> instantiate() const;
	// Rebinding: the paths the player changed, as JSON text (and back), so they can be stored with the other settings.
	String save_binding_overrides_as_json() const;
	void load_binding_overrides_from_json(const String &p_json, bool p_remove_existing = true);
	void remove_all_binding_overrides();
	Error save_binding_overrides(const String &p_file = "user://input_bindings.json") const;
	Error load_binding_overrides(const String &p_file = "user://input_bindings.json");
	// Bindings that use the control, optionally only those of one binding group. For warnings about double use.
	TypedArray<InputBinding> find_bindings_with_path(const String &p_path, const String &p_group = String()) const;
	String to_json() const;
	static Ref<InputActionSet> from_json(const String &p_json);
	void _relink();

	~InputActionSet();
};

// Keeps the enabled sets and steps them once per frame.
namespace InputActionRunner {
void add(InputActionSet *p_set);
void remove(InputActionSet *p_set);
void update_all(double p_delta);
} // namespace InputActionRunner

VARIANT_ENUM_CAST(InputAction::ActionType);
VARIANT_ENUM_CAST(InputAction::Phase);
