/**************************************************************************/
/*  console_profile.cpp                                                   */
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

#include "console_profile.h"

#include "core/io/file_access.h"

static const char *TIMELINE_ACTIONS[] = {
	"suspend", "resume", "switch_user", "sign_out", "disconnect_controller", "reconnect_controller", "memory_warning", "display_mode", "quit", nullptr
};

bool ConsoleProfile::parse_display_mode(const String &p_text, DisplayMode &r_mode) {
	const String t = p_text.strip_edges().to_lower();
	const int x = t.find_char('x');
	if (x <= 0) {
		return false;
	}
	const int at = t.find_char('@');
	const String w = t.substr(0, x);
	const String h = at > x ? t.substr(x + 1, at - x - 1) : t.substr(x + 1);
	if (!w.is_valid_int() || !h.is_valid_int()) {
		return false;
	}
	r_mode.size = Size2i(w.to_int(), h.to_int());
	r_mode.fps = 60;
	if (at > 0) {
		const String f = t.substr(at + 1);
		if (!f.is_valid_int()) {
			return false;
		}
		r_mode.fps = f.to_int();
	}
	return r_mode.size.x >= 64 && r_mode.size.y >= 64 && r_mode.fps >= 1 && r_mode.fps <= 1000;
}

bool ConsoleProfile::parse_timeline_entry(const String &p_text, TimelineEvent &r_event) {
	const Vector<String> parts = p_text.strip_edges().split(":");
	if (parts.size() < 2 || !parts[0].strip_edges().is_valid_float()) {
		return false;
	}
	const String action = parts[1].strip_edges();
	bool known = false;
	for (int i = 0; TIMELINE_ACTIONS[i]; i++) {
		if (action == TIMELINE_ACTIONS[i]) {
			known = true;
		}
	}
	if (!known) {
		return false;
	}
	r_event.time = parts[0].strip_edges().to_float();
	r_event.action = action;
	r_event.argument = parts.size() > 2 ? parts[2].strip_edges() : String();
	return r_event.time >= 0.0;
}

Vector<String> ConsoleProfile::get_builtin_names() {
	Vector<String> names;
	names.push_back("home_like");
	names.push_back("handheld_like");
	names.push_back("low_spec");
	return names;
}

bool ConsoleProfile::get_builtin(const String &p_name, ConsoleProfile &r_profile) {
	ConsoleProfile p;
	p.name = p_name;
	DisplayMode m;
	if (p_name == "home_like") {
		// A living-room device: 1080p60, a lot of memory, television safe area, several users.
		p.memory_limit_mb = 8192;
		p.safe_area_percent = 90.0f;
		p.user_count = 3;
		parse_display_mode("1920x1080@60", m);
		p.display_modes.push_back(m);
		parse_display_mode("3840x2160@30", m);
		p.display_modes.push_back(m);
	} else if (p_name == "handheld_like") {
		// A handheld that is also docked: low resolution and 30 fps when undocked, one user.
		p.memory_limit_mb = 3072;
		p.video_memory_limit_mb = 1536;
		p.safe_area_percent = 100.0f;
		p.user_count = 1;
		parse_display_mode("1280x720@30", m);
		p.display_modes.push_back(m);
		parse_display_mode("1920x1080@60", m);
		p.display_modes.push_back(m);
	} else if (p_name == "low_spec") {
		p.memory_limit_mb = 2048;
		p.video_memory_limit_mb = 1024;
		p.safe_area_percent = 90.0f;
		p.user_count = 1;
		parse_display_mode("1280x720@30", m);
		p.display_modes.push_back(m);
	} else {
		return false;
	}
	r_profile = p;
	return true;
}

Error ConsoleProfile::load_file(const String &p_path, ConsoleProfile &r_profile, String &r_message) {
	Ref<ConfigFile> cf;
	cf.instantiate();
	const Error err = cf->load(p_path);
	if (err != OK) {
		r_message = vformat("Cannot read the profile file \"%s\".", p_path);
		return err;
	}
	ConsoleProfile p;
	p.name = p_path.get_file().get_basename();
	p.name = cf->get_value("simulator", "name", p.name);
	p.controller_only = cf->get_value("simulator", "controller_only", p.controller_only);
	p.virtual_controller = cf->get_value("simulator", "virtual_controller", p.virtual_controller);
	p.hotkeys = cf->get_value("simulator", "hotkeys", p.hotkeys);
	p.hud = cf->get_value("simulator", "hud", p.hud);
	p.language = cf->get_value("simulator", "language", p.language);

	const Vector<String> timeline = cf->get_value("simulator", "timeline", PackedStringArray());
	for (const String &entry : timeline) {
		TimelineEvent e;
		if (!parse_timeline_entry(entry, e)) {
			r_message = vformat("Bad timeline entry \"%s\" (use \"seconds:action[:argument]\", actions: suspend, resume, switch_user, sign_out, disconnect_controller, reconnect_controller, memory_warning, display_mode, quit).", entry);
			return ERR_INVALID_DATA;
		}
		p.timeline.push_back(e);
	}
	p.timeline.sort_custom<TimelineLess>();

	const Vector<String> modes = cf->get_value("display", "modes", PackedStringArray());
	for (const String &text : modes) {
		DisplayMode m;
		if (!parse_display_mode(text, m)) {
			r_message = vformat("Bad display mode \"%s\" (use \"1920x1080@60\").", text);
			return ERR_INVALID_DATA;
		}
		p.display_modes.push_back(m);
	}
	p.safe_area_percent = CLAMP(float(cf->get_value("display", "safe_area_percent", p.safe_area_percent)), 50.0f, 100.0f);
	p.show_safe_area = cf->get_value("display", "show_safe_area", p.show_safe_area);

	p.memory_limit_mb = cf->get_value("memory", "limit_mb", p.memory_limit_mb);
	p.video_memory_limit_mb = cf->get_value("memory", "video_limit_mb", p.video_memory_limit_mb);
	const String action = String(cf->get_value("memory", "action", "warn")).to_lower();
	if (action == "quit") {
		p.memory_action = MEMORY_QUIT;
	} else if (action != "warn") {
		r_message = vformat("Bad memory action \"%s\" (use \"warn\" or \"quit\").", action);
		return ERR_INVALID_DATA;
	}

	p.user_count = CLAMP(int(cf->get_value("users", "count", p.user_count)), 1, 8);
	p.sign_in_at_start = cf->get_value("users", "sign_in_at_start", p.sign_in_at_start);

	p.denied_permissions = cf->get_value("services", "denied_permissions", PackedStringArray());
	p.age_limit = cf->get_value("services", "age_limit", p.age_limit);
	p.chat_allowed = cf->get_value("services", "chat_allowed", p.chat_allowed);
	p.user_content_allowed = cf->get_value("services", "user_content_allowed", p.user_content_allowed);
	p.purchases_allowed = cf->get_value("services", "purchases_allowed", p.purchases_allowed);
	p.save_max_slot_bytes = cf->get_value("services", "save_max_slot_bytes", p.save_max_slot_bytes);
	p.save_max_slots = cf->get_value("services", "save_max_slots", p.save_max_slots);

	r_profile = p;
	return OK;
}

Error ConsoleProfile::resolve(const String &p_name_or_path, ConsoleProfile &r_profile, String &r_message) {
	if (get_builtin(p_name_or_path, r_profile)) {
		return OK;
	}
	if (p_name_or_path.contains("/") || p_name_or_path.contains("\\") || p_name_or_path.ends_with(".cfg")) {
		return load_file(p_name_or_path, r_profile, r_message);
	}
	r_message = vformat("Unknown console profile \"%s\". Built-in profiles: %s. Or give the path of a .cfg file.", p_name_or_path, String(", ").join(get_builtin_names()));
	return ERR_DOES_NOT_EXIST;
}

Dictionary ConsoleProfile::to_dictionary() const {
	Dictionary d;
	d["name"] = name;
	d["controller_only"] = controller_only;
	d["virtual_controller"] = virtual_controller;
	d["memory_limit_mb"] = memory_limit_mb;
	d["video_memory_limit_mb"] = video_memory_limit_mb;
	d["memory_action"] = memory_action == MEMORY_QUIT ? "quit" : "warn";
	Array modes;
	for (const DisplayMode &m : display_modes) {
		modes.push_back(vformat("%dx%d@%d", m.size.x, m.size.y, m.fps));
	}
	d["display_modes"] = modes;
	d["safe_area_percent"] = safe_area_percent;
	d["user_count"] = user_count;
	d["language"] = language;
	return d;
}
