/**************************************************************************/
/*  console_simulator.h                                                   */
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

#include "console_profile.h"

#include "core/input/input_event.h"
#include "core/object/object.h"
#include "core/object/object_id.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"

#include "modules/platform_services/platform_services_provider.h"

class CanvasLayer;
class ConsoleSimulatorOverlay;

// The platform services of a simulated console: users that sign in and out, permissions, limits, an on-screen keyboard that
// answers with a fixed text, and a safe area. Made from the profile; no real service is contacted.
class ConsoleSimulatorProvider : public PlatformServicesProvider {
	GDCLASS(ConsoleSimulatorProvider, PlatformServicesProvider);

public:
	struct SimUser {
		String id;
		String display_name;
		bool signed_in = false;
	};

	ConsoleProfile profile;
	Vector<SimUser> users;
	HashMap<String, HashMap<String, float>> achievements;

	Dictionary user_to_dictionary(int p_index) const;
	int find_user(const String &p_id) const;

	String get_provider_name() const override;
	PackedStringArray get_capabilities() const override;
	bool provides_users() const override { return true; }
	bool provides_achievements() const override { return true; }
	TypedArray<Dictionary> get_users() const override;
	bool request_sign_in(bool p_interactive) override;
	bool request_user_switch(int p_controller) override;
	Dictionary get_save_limits() const override;
	TypedArray<Dictionary> get_achievements(const String &p_user_id) const override;
	bool set_achievement_progress(const String &p_user_id, const String &p_achievement, float p_percent) override;
	bool set_presence(const String &p_user_id, const String &p_status, const Dictionary &p_data) override;
	bool request_text_input(const Dictionary &p_request) override;
	PackedStringArray get_preferred_languages() const override;
	Dictionary get_content_restrictions(const String &p_user_id) const override;
	int check_permission(const String &p_user_id, const String &p_permission) const override;
	Rect2 get_safe_area() const override;
};

// Runs a game as if it were on a console, on a PC: controller-only input, memory limits, suspend and resume, user switching,
// a safe area, fixed resolutions and frame rates. A development tool: only editor builds contain it. See docs/godot-noa/CONSOLES.md.
class ConsoleSimulator : public Object {
	GDCLASS(ConsoleSimulator, Object);

	static ConsoleSimulator *singleton;

	bool active = false;
	ConsoleProfile profile;
	Ref<ConsoleSimulatorProvider> provider;
	// The HUD nodes belong to the scene tree. They are looked up by id, because the tree may free them before the simulator stops.
	ObjectID layer_id;
	ObjectID overlay_id;
	ConsoleSimulatorOverlay *_get_overlay() const;

	uint64_t start_msec = 0;
	uint64_t last_hud_msec = 0;
	int next_timeline = 0;

	bool suspended = false;
	bool paused_before_suspend = false;
	int mode_index = 0;
	int active_user = 0;

	int virtual_device = -1;
	bool virtual_connected = false;
	int unplugged_device = -1;
	String unplugged_name;
	String unplugged_guid;
	HashSet<int64_t> keys_down;

	int saved_max_fps = 0;
	float last_axis[6] = {};
	uint64_t last_memory_warning_msec = 0;
	uint64_t last_memory_log_msec = 0;
	uint64_t last_video_log_msec = 0;

	void _frame();
	void _on_joy_connection_changed(int p_device, bool p_connected);
	void _run_timeline_action(const String &p_action, const String &p_argument);
	void _apply_display_mode(int p_index);
	void _check_memory();
	void _update_hud();
	void _virtual_key(const Ref<InputEventKey> &p_key);
	void _send_virtual_button(int p_button, bool p_pressed);
	void _send_virtual_axis(int p_axis, float p_value);
	int _pad_device() const;
	void _log(const String &p_text) const;

	static bool _input_filter(const Ref<InputEvent> &p_event);
	bool _filter(const Ref<InputEvent> &p_event);

protected:
	static void _bind_methods();

public:
	static ConsoleSimulator *get_singleton() { return singleton; }
	static void register_settings();

	// Reads the --console-profile command line argument and the project setting, then starts. Called once after the main scene is up.
	void _auto_start();

	Error start(const String &p_profile_name_or_path);
	void stop();
	bool is_active() const { return active; }
	String get_profile_name() const { return profile.name; }
	Dictionary get_profile() const { return profile.to_dictionary(); }
	PackedStringArray get_builtin_profiles() const;

	void suspend();
	void resume();
	bool is_suspended() const { return suspended; }
	void switch_user();
	void sign_out_current_user();
	void disconnect_controller();
	void reconnect_controller();
	void trigger_memory_warning();
	void cycle_display_mode();
	Dictionary get_status() const;

	ConsoleSimulator();
	~ConsoleSimulator();
};
