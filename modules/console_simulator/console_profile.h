/**************************************************************************/
/*  console_profile.h                                                     */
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

#include "core/io/config_file.h"
#include "core/string/ustring.h"
#include "core/templates/vector.h"
#include "core/variant/dictionary.h"

// What the console simulator enforces. Plain data, loaded from a built-in preset or a ConfigFile.
// The numbers of the built-in presets are examples for testing, not the specification of any device.
struct ConsoleProfile {
	enum MemoryAction {
		MEMORY_WARN,
		MEMORY_QUIT,
	};

	struct DisplayMode {
		Size2i size;
		int fps = 60;
	};

	struct TimelineEvent {
		double time = 0.0;
		String action;
		String argument;
	};

	struct TimelineLess {
		_FORCE_INLINE_ bool operator()(const TimelineEvent &p_a, const TimelineEvent &p_b) const { return p_a.time < p_b.time; }
	};

	String name = "custom";

	// Input.
	bool controller_only = true; // Keyboard, mouse and touch never reach the game.
	bool virtual_controller = true; // The keyboard drives a simulated controller (see docs/godot-noa/CONSOLES.md).
	bool hotkeys = true; // F6 display mode, F8 memory warning, F9 suspend/resume, F10 user switch, F11 controller unplug.

	// Memory (megabytes, 0 = no limit).
	int64_t memory_limit_mb = 0;
	int64_t video_memory_limit_mb = 0;
	MemoryAction memory_action = MEMORY_WARN;

	// Display. Empty = leave the window alone.
	Vector<DisplayMode> display_modes;
	float safe_area_percent = 100.0f;
	bool show_safe_area = true;
	bool hud = true;

	// Users and services.
	int user_count = 2;
	bool sign_in_at_start = true;
	Vector<String> denied_permissions;
	int age_limit = -1;
	bool chat_allowed = true;
	bool user_content_allowed = true;
	bool purchases_allowed = true;
	int64_t save_max_slot_bytes = -1;
	int save_max_slots = -1;
	String language;

	Vector<TimelineEvent> timeline;

	Dictionary to_dictionary() const;

	static Vector<String> get_builtin_names();
	static bool get_builtin(const String &p_name, ConsoleProfile &r_profile);
	// Reads a ConfigFile. Returns OK or an error and fills r_message.
	static Error load_file(const String &p_path, ConsoleProfile &r_profile, String &r_message);
	// Built-in name or a file path.
	static Error resolve(const String &p_name_or_path, ConsoleProfile &r_profile, String &r_message);

	static bool parse_display_mode(const String &p_text, DisplayMode &r_mode); // "1920x1080@60"
	static bool parse_timeline_entry(const String &p_text, TimelineEvent &r_event); // "3.5:suspend" or "3.5:disconnect_controller:0"
};
