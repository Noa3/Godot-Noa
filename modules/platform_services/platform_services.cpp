/**************************************************************************/
/*  platform_services.cpp                                                 */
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

#include "platform_services.h"

#include "platform_services_provider.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "servers/display/display_server.h"

PlatformServices *PlatformServices::singleton = nullptr;

static const char *LOCAL_ACHIEVEMENTS_PATH = "user://platform_services_achievements.json";

void PlatformServices::register_settings() {
	// Reserved for the console simulator and ports; nothing is stored by the services themselves.
}

PlatformServices::PlatformServices() {
	singleton = this;
	if (Input::get_singleton()) {
		Input::get_singleton()->connect("joy_connection_changed", callable_mp(this, &PlatformServices::_on_joy_connection_changed));
	}
	_refresh_users();
}

PlatformServices::~PlatformServices() {
	if (provider.is_valid()) {
		provider->shutdown();
	}
	if (Input::get_singleton()) {
		Input::get_singleton()->disconnect("joy_connection_changed", callable_mp(this, &PlatformServices::_on_joy_connection_changed));
	}
	singleton = nullptr;
}

void PlatformServices::report_not_implemented(const String &p_feature) const {
	if (reported_missing.has(p_feature)) {
		return;
	}
	reported_missing.insert(p_feature);
	if (provider.is_valid()) {
		WARN_PRINT(vformat("PlatformServices: provider \"%s\" does not implement \"%s\".", provider->get_provider_name(), p_feature));
	} else {
		print_verbose(vformat("PlatformServices: no provider set, \"%s\" does nothing.", p_feature));
	}
}

// Provider.

void PlatformServices::set_provider(const Ref<PlatformServicesProvider> &p_provider) {
	if (provider == p_provider) {
		return;
	}
	if (provider.is_valid()) {
		provider->shutdown();
	}
	provider = p_provider;
	reported_missing.clear();
	if (provider.is_valid()) {
		provider->initialize();
	}
	_refresh_users();
}

Ref<PlatformServicesProvider> PlatformServices::get_provider() const {
	return provider;
}

String PlatformServices::get_provider_name() const {
	return provider.is_valid() ? provider->get_provider_name() : String("Default (local)");
}

PackedStringArray PlatformServices::get_capabilities() const {
	PackedStringArray caps;
	// The engine always offers these on top of any provider.
	caps.push_back("controller_assignment");
	caps.push_back("lifecycle");
	caps.push_back("language");
	if (provider.is_valid()) {
		const PackedStringArray from_provider = provider->get_capabilities();
		for (const String &c : from_provider) {
			if (!caps.has(c)) {
				caps.push_back(c);
			}
		}
	} else {
		caps.push_back("users");
		caps.push_back("local_achievements");
	}
	return caps;
}

bool PlatformServices::has_capability(const String &p_capability) const {
	return get_capabilities().has(p_capability);
}

// Users.

void PlatformServices::_refresh_users() {
	Vector<Dictionary> found;
	if (provider.is_valid() && provider->provides_users()) {
		TypedArray<Dictionary> list = provider->get_users();
		for (int i = 0; i < list.size(); i++) {
			Dictionary u = list[i];
			if (u.has("id")) {
				found.push_back(u);
			}
		}
	} else {
		Dictionary local;
		local["id"] = "local";
		local["display_name"] = "Player";
		local["is_guest"] = false;
		local["signed_in"] = true;
		found.push_back(local);
	}

	HashSet<String> now;
	for (const Dictionary &u : found) {
		const String id = u["id"];
		now.insert(id);
		const bool is_new = !users.has(id);
		if (is_new) {
			user_order.push_back(id);
		}
		const bool was_in = !is_new && bool(users[id].get("signed_in", true));
		Dictionary stored = u.duplicate();
		if (!stored.has("signed_in")) {
			stored["signed_in"] = true;
		}
		users[id] = stored;
		const bool is_in = stored["signed_in"];
		if (is_in && !was_in) {
			emit_signal(SNAME("user_signed_in"), stored);
		} else if (!is_in && was_in) {
			emit_signal(SNAME("user_signed_out"), id);
		}
	}
	// Users that are gone count as signed out.
	for (int i = user_order.size() - 1; i >= 0; i--) {
		const String id = user_order[i];
		if (!now.has(id)) {
			const bool was_in = bool(users[id].get("signed_in", true));
			users.erase(id);
			user_order.remove_at(i);
			for (KeyValue<int, String> &kv : controller_users) {
				if (kv.value == id) {
					kv.value = String();
				}
			}
			if (was_in) {
				emit_signal(SNAME("user_signed_out"), id);
			}
		}
	}

	String new_primary;
	for (const String &id : user_order) {
		if (bool(users[id].get("signed_in", true))) {
			new_primary = id;
			break;
		}
	}
	primary_user_id = new_primary;
}

TypedArray<Dictionary> PlatformServices::get_users() const {
	TypedArray<Dictionary> ret;
	for (const String &id : user_order) {
		ret.push_back(users[id].duplicate());
	}
	return ret;
}

Dictionary PlatformServices::get_primary_user() const {
	if (primary_user_id.is_empty() || !users.has(primary_user_id)) {
		return Dictionary();
	}
	return users[primary_user_id].duplicate();
}

bool PlatformServices::is_signed_in() const {
	return !primary_user_id.is_empty();
}

void PlatformServices::request_sign_in(bool p_interactive) {
	if (provider.is_valid() && provider->request_sign_in(p_interactive)) {
		return;
	}
	report_not_implemented("sign_in");
	_refresh_users();
}

void PlatformServices::request_user_switch(int p_controller) {
	if (provider.is_valid() && provider->request_user_switch(p_controller)) {
		return;
	}
	report_not_implemented("user_switch");
}

String PlatformServices::_resolve_user(const String &p_user_id) const {
	return p_user_id.is_empty() ? primary_user_id : p_user_id;
}

void PlatformServices::notify_user_signed_in(const Dictionary &p_user) {
	ERR_FAIL_COND_MSG(!p_user.has("id"), "PlatformServices.notify_user_signed_in(): the user needs an \"id\".");
	const String id = p_user["id"];
	const bool is_new = !users.has(id);
	if (is_new) {
		user_order.push_back(id);
	}
	const bool was_in = !is_new && bool(users[id].get("signed_in", true));
	Dictionary stored = p_user.duplicate();
	stored["signed_in"] = true;
	users[id] = stored;
	if (primary_user_id.is_empty()) {
		primary_user_id = id;
	}
	if (!was_in) {
		emit_signal(SNAME("user_signed_in"), stored);
	}
}

void PlatformServices::notify_user_signed_out(const String &p_user_id) {
	if (!users.has(p_user_id) || !bool(users[p_user_id].get("signed_in", true))) {
		return;
	}
	users[p_user_id]["signed_in"] = false;
	// A signed out user loses the controllers.
	Vector<int> freed;
	for (const KeyValue<int, String> &kv : controller_users) {
		if (kv.value == p_user_id) {
			freed.push_back(kv.key);
		}
	}
	for (int d : freed) {
		unassign_controller(d);
	}
	if (primary_user_id == p_user_id) {
		primary_user_id = String();
		for (const String &id : user_order) {
			if (bool(users[id].get("signed_in", true))) {
				primary_user_id = id;
				break;
			}
		}
	}
	emit_signal(SNAME("user_signed_out"), p_user_id);
}

// Controllers.

void PlatformServices::assign_controller(int p_device, const String &p_user_id) {
	ERR_FAIL_COND_MSG(p_user_id.is_empty() || !users.has(p_user_id), vformat("PlatformServices.assign_controller(): unknown user \"%s\".", p_user_id));
	if (controller_users.has(p_device) && controller_users[p_device] == p_user_id) {
		return;
	}
	controller_users[p_device] = p_user_id;
	lost_controllers.erase(p_device);
	if (Input::get_singleton() && !Input::get_singleton()->get_connected_joypads().has(p_device)) {
		lost_controllers.insert(p_device);
	}
	emit_signal(SNAME("controller_user_changed"), p_device, p_user_id);
}

void PlatformServices::unassign_controller(int p_device) {
	if (!controller_users.has(p_device)) {
		return;
	}
	controller_users.erase(p_device);
	lost_controllers.erase(p_device);
	emit_signal(SNAME("controller_user_changed"), p_device, String());
}

String PlatformServices::get_controller_user(int p_device) const {
	const String *u = controller_users.getptr(p_device);
	return u ? *u : String();
}

PackedInt32Array PlatformServices::get_user_controllers(const String &p_user_id) const {
	PackedInt32Array ret;
	for (const KeyValue<int, String> &kv : controller_users) {
		if (kv.value == p_user_id) {
			ret.push_back(kv.key);
		}
	}
	ret.sort();
	return ret;
}

PackedInt32Array PlatformServices::get_unassigned_controllers() const {
	PackedInt32Array ret;
	if (Input::get_singleton()) {
		const TypedArray<int> pads = Input::get_singleton()->get_connected_joypads();
		for (int i = 0; i < pads.size(); i++) {
			const int d = pads[i];
			if (!controller_users.has(d)) {
				ret.push_back(d);
			}
		}
	}
	return ret;
}

void PlatformServices::_on_joy_connection_changed(int p_device, bool p_connected) {
	const String *u = controller_users.getptr(p_device);
	if (!u || u->is_empty()) {
		return;
	}
	if (p_connected) {
		if (lost_controllers.has(p_device)) {
			lost_controllers.erase(p_device);
			emit_signal(SNAME("controller_restored"), p_device, *u);
		}
	} else if (!lost_controllers.has(p_device)) {
		lost_controllers.insert(p_device);
		emit_signal(SNAME("controller_lost"), p_device, *u);
	}
}

// Lifecycle.

void PlatformServices::notify_suspend() {
	if (suspended) {
		return;
	}
	suspended = true;
	// Games get the chance to write their save data before anything else; then the writer thread is drained.
	Object *save = Engine::get_singleton()->get_singleton_object("SaveSystem");
	if (save) {
		save->call("emit_autosave_requested", "suspend");
	}
	emit_signal(SNAME("suspending"));
	if (save) {
		save->call("flush", 2000);
	}
}

void PlatformServices::notify_resume() {
	if (!suspended) {
		return;
	}
	suspended = false;
	emit_signal(SNAME("resumed"));
}

void PlatformServices::notify_constrained(bool p_constrained) {
	if (constrained == p_constrained) {
		return;
	}
	constrained = p_constrained;
	emit_signal(SNAME("constrained_changed"), constrained);
}

// Save data.

Dictionary PlatformServices::get_save_limits() const {
	Dictionary ret;
	ret["max_slots"] = -1;
	ret["max_slot_bytes"] = -1;
	ret["max_total_bytes"] = -1;
	if (provider.is_valid()) {
		const Dictionary from_provider = provider->get_save_limits();
		for (const Variant &k : from_provider.keys()) {
			ret[k] = from_provider[k];
		}
	}
	return ret;
}

bool PlatformServices::apply_save_limits() {
	if (!ProjectSettings::get_singleton()->has_setting("savegame/max_size_mb")) {
		return false; // The save module is not in this build.
	}
	const int64_t bytes = get_save_limits().get("max_slot_bytes", -1);
	if (bytes <= 0) {
		return true;
	}
	const int64_t mb = bytes / (1024 * 1024);
	if (mb < 1) {
		WARN_PRINT("PlatformServices: the save limit is below 1 MB and cannot be set in savegame/max_size_mb. Keep slots smaller in the game.");
		return false;
	}
	const int64_t current = ProjectSettings::get_singleton()->get_setting("savegame/max_size_mb");
	if (current == 0 || current > mb) {
		ProjectSettings::get_singleton()->set_setting("savegame/max_size_mb", mb);
	}
	return true;
}

// Achievements.

void PlatformServices::_load_local_achievements() {
	if (local_achievements_loaded) {
		return;
	}
	local_achievements_loaded = true;
	if (!FileAccess::exists(LOCAL_ACHIEVEMENTS_PATH)) {
		return;
	}
	const String text = FileAccess::get_file_as_string(LOCAL_ACHIEVEMENTS_PATH);
	Variant v = JSON::parse_string(text);
	if (v.get_type() == Variant::DICTIONARY) {
		local_achievements = v;
	}
}

void PlatformServices::_save_local_achievements() {
	Ref<FileAccess> f = FileAccess::open(LOCAL_ACHIEVEMENTS_PATH, FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string(JSON::stringify(local_achievements, "\t"));
	}
}

void PlatformServices::unlock_achievement(const String &p_achievement, const String &p_user_id) {
	set_achievement_progress(p_achievement, 100.0f, p_user_id);
}

void PlatformServices::set_achievement_progress(const String &p_achievement, float p_percent, const String &p_user_id) {
	ERR_FAIL_COND_MSG(p_achievement.is_empty(), "PlatformServices.set_achievement_progress(): empty achievement id.");
	const String user = _resolve_user(p_user_id);
	const float percent = CLAMP(p_percent, 0.0f, 100.0f);
	if (provider.is_valid() && provider->set_achievement_progress(user, p_achievement, percent)) {
		return;
	}
	if (provider.is_valid()) {
		report_not_implemented("achievements");
		return;
	}
	// Default: keep a local record so a game can be developed and tested without any platform.
	_load_local_achievements();
	Dictionary mine = local_achievements.get(user, Dictionary());
	const float old = mine.get(p_achievement, 0.0f);
	if (percent <= old) {
		return; // Progress never goes back.
	}
	mine[p_achievement] = percent;
	local_achievements[user] = mine;
	_save_local_achievements();
	notify_achievement_changed(user, p_achievement, percent);
}

TypedArray<Dictionary> PlatformServices::get_achievements(const String &p_user_id) const {
	const String user = _resolve_user(p_user_id);
	if (provider.is_valid()) {
		return provider->get_achievements(user);
	}
	PlatformServices *self = const_cast<PlatformServices *>(this);
	self->_load_local_achievements();
	TypedArray<Dictionary> ret;
	const Dictionary mine = local_achievements.get(user, Dictionary());
	for (const Variant &k : mine.keys()) {
		Dictionary e;
		e["id"] = k;
		e["percent"] = mine[k];
		e["unlocked"] = float(mine[k]) >= 100.0f;
		ret.push_back(e);
	}
	return ret;
}

void PlatformServices::notify_achievement_changed(const String &p_user_id, const String &p_achievement, float p_percent) {
	emit_signal(SNAME("achievement_changed"), p_user_id, p_achievement, p_percent);
}

// Presence.

void PlatformServices::set_presence(const String &p_status, const Dictionary &p_data, const String &p_user_id) {
	if (provider.is_valid() && provider->set_presence(_resolve_user(p_user_id), p_status, p_data)) {
		return;
	}
	report_not_implemented("presence");
}

// On-screen keyboard.

void PlatformServices::request_text_input(const String &p_title, const String &p_initial_text, int p_max_length, bool p_multiline, const String &p_hint) {
	Dictionary request;
	request["title"] = p_title;
	request["initial_text"] = p_initial_text;
	request["max_length"] = p_max_length;
	request["multiline"] = p_multiline;
	request["hint"] = p_hint;
	if (provider.is_valid() && provider->request_text_input(request)) {
		return;
	}
	report_not_implemented("text_input");
	// Answer right away (deferred, so the caller can connect first) so a game can fall back to its own text field.
	call_deferred(SNAME("notify_text_input_finished"), false, String());
}

void PlatformServices::notify_text_input_finished(bool p_accepted, const String &p_text) {
	emit_signal(SNAME("text_input_finished"), p_accepted, p_text);
}

// Safe area.

Rect2 PlatformServices::get_safe_area(const Size2 &p_size) const {
	Size2 size = p_size;
	if (size.x <= 0 || size.y <= 0) {
		DisplayServer *ds = DisplayServer::get_singleton();
		size = ds ? Size2(ds->window_get_size()) : Size2(1, 1);
	}
	Rect2 fraction(0, 0, 1, 1);
	if (provider.is_valid()) {
		fraction = provider->get_safe_area();
	} else if (DisplayServer *ds = DisplayServer::get_singleton()) {
		// Phones report a safe area (notch, rounded corners) in screen pixels.
		const Rect2i safe = ds->get_display_safe_area();
		const Size2i screen = ds->screen_get_size();
		if (safe.has_area() && screen.x > 0 && screen.y > 0) {
			fraction = Rect2(Vector2(safe.position) / Vector2(screen), Vector2(safe.size) / Vector2(screen));
		}
	}
	fraction = fraction.intersection(Rect2(0, 0, 1, 1));
	return Rect2(fraction.position * size, fraction.size * size);
}

// Language, content restrictions, permissions.

String PlatformServices::get_system_language() const {
	const PackedStringArray langs = get_preferred_languages();
	if (!langs.is_empty()) {
		return langs[0].get_slicec('_', 0).get_slicec('-', 0);
	}
	return OS::get_singleton()->get_locale_language();
}

PackedStringArray PlatformServices::get_preferred_languages() const {
	if (provider.is_valid()) {
		return provider->get_preferred_languages();
	}
	return OS::get_singleton()->get_preferred_locales();
}

Dictionary PlatformServices::get_content_restrictions(const String &p_user_id) const {
	Dictionary ret;
	ret["age_limit"] = -1; // -1: unknown.
	ret["rating_system"] = String();
	ret["chat_allowed"] = true;
	ret["user_content_allowed"] = true;
	ret["purchases_allowed"] = true;
	if (provider.is_valid()) {
		const Dictionary from_provider = provider->get_content_restrictions(_resolve_user(p_user_id));
		for (const Variant &k : from_provider.keys()) {
			ret[k] = from_provider[k];
		}
	}
	return ret;
}

PlatformServices::Permission PlatformServices::check_permission(const String &p_permission, const String &p_user_id) const {
	if (!provider.is_valid()) {
		return PERMISSION_ALLOWED;
	}
	return Permission(CLAMP(provider->check_permission(_resolve_user(p_user_id), p_permission), 0, 2));
}

void PlatformServices::notify_permission_changed(const String &p_user_id, const String &p_permission) {
	emit_signal(SNAME("permission_changed"), p_user_id, p_permission);
}

void PlatformServices::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_provider", "provider"), &PlatformServices::set_provider);
	ClassDB::bind_method(D_METHOD("get_provider"), &PlatformServices::get_provider);
	ClassDB::bind_method(D_METHOD("get_provider_name"), &PlatformServices::get_provider_name);
	ClassDB::bind_method(D_METHOD("get_capabilities"), &PlatformServices::get_capabilities);
	ClassDB::bind_method(D_METHOD("has_capability", "capability"), &PlatformServices::has_capability);

	ClassDB::bind_method(D_METHOD("get_users"), &PlatformServices::get_users);
	ClassDB::bind_method(D_METHOD("get_primary_user"), &PlatformServices::get_primary_user);
	ClassDB::bind_method(D_METHOD("is_signed_in"), &PlatformServices::is_signed_in);
	ClassDB::bind_method(D_METHOD("request_sign_in", "interactive"), &PlatformServices::request_sign_in, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("request_user_switch", "controller"), &PlatformServices::request_user_switch, DEFVAL(-1));

	ClassDB::bind_method(D_METHOD("assign_controller", "device", "user_id"), &PlatformServices::assign_controller);
	ClassDB::bind_method(D_METHOD("unassign_controller", "device"), &PlatformServices::unassign_controller);
	ClassDB::bind_method(D_METHOD("get_controller_user", "device"), &PlatformServices::get_controller_user);
	ClassDB::bind_method(D_METHOD("get_user_controllers", "user_id"), &PlatformServices::get_user_controllers);
	ClassDB::bind_method(D_METHOD("get_unassigned_controllers"), &PlatformServices::get_unassigned_controllers);
	ClassDB::bind_method(D_METHOD("is_controller_lost", "device"), &PlatformServices::is_controller_lost);
	ClassDB::bind_method(D_METHOD("is_pause_recommended"), &PlatformServices::is_pause_recommended);

	ClassDB::bind_method(D_METHOD("notify_suspend"), &PlatformServices::notify_suspend);
	ClassDB::bind_method(D_METHOD("notify_resume"), &PlatformServices::notify_resume);
	ClassDB::bind_method(D_METHOD("is_suspended"), &PlatformServices::is_suspended);
	ClassDB::bind_method(D_METHOD("notify_constrained", "constrained"), &PlatformServices::notify_constrained);
	ClassDB::bind_method(D_METHOD("is_constrained"), &PlatformServices::is_constrained);

	ClassDB::bind_method(D_METHOD("get_save_limits"), &PlatformServices::get_save_limits);
	ClassDB::bind_method(D_METHOD("apply_save_limits"), &PlatformServices::apply_save_limits);

	ClassDB::bind_method(D_METHOD("unlock_achievement", "achievement", "user_id"), &PlatformServices::unlock_achievement, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("set_achievement_progress", "achievement", "percent", "user_id"), &PlatformServices::set_achievement_progress, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("get_achievements", "user_id"), &PlatformServices::get_achievements, DEFVAL(String()));

	ClassDB::bind_method(D_METHOD("set_presence", "status", "data", "user_id"), &PlatformServices::set_presence, DEFVAL(Dictionary()), DEFVAL(String()));

	ClassDB::bind_method(D_METHOD("request_text_input", "title", "initial_text", "max_length", "multiline", "hint"), &PlatformServices::request_text_input, DEFVAL(String()), DEFVAL(-1), DEFVAL(false), DEFVAL(String()));

	ClassDB::bind_method(D_METHOD("get_safe_area", "size"), &PlatformServices::get_safe_area, DEFVAL(Size2()));
	ClassDB::bind_method(D_METHOD("get_system_language"), &PlatformServices::get_system_language);
	ClassDB::bind_method(D_METHOD("get_preferred_languages"), &PlatformServices::get_preferred_languages);
	ClassDB::bind_method(D_METHOD("get_content_restrictions", "user_id"), &PlatformServices::get_content_restrictions, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("check_permission", "permission", "user_id"), &PlatformServices::check_permission, DEFVAL(String()));

	ClassDB::bind_method(D_METHOD("notify_user_signed_in", "user"), &PlatformServices::notify_user_signed_in);
	ClassDB::bind_method(D_METHOD("notify_user_signed_out", "user_id"), &PlatformServices::notify_user_signed_out);
	ClassDB::bind_method(D_METHOD("notify_text_input_finished", "accepted", "text"), &PlatformServices::notify_text_input_finished);
	ClassDB::bind_method(D_METHOD("notify_permission_changed", "user_id", "permission"), &PlatformServices::notify_permission_changed);
	ClassDB::bind_method(D_METHOD("notify_achievement_changed", "user_id", "achievement", "percent"), &PlatformServices::notify_achievement_changed);

	ADD_SIGNAL(MethodInfo("user_signed_in", PropertyInfo(Variant::DICTIONARY, "user")));
	ADD_SIGNAL(MethodInfo("user_signed_out", PropertyInfo(Variant::STRING, "user_id")));
	ADD_SIGNAL(MethodInfo("controller_user_changed", PropertyInfo(Variant::INT, "device"), PropertyInfo(Variant::STRING, "user_id")));
	ADD_SIGNAL(MethodInfo("controller_lost", PropertyInfo(Variant::INT, "device"), PropertyInfo(Variant::STRING, "user_id")));
	ADD_SIGNAL(MethodInfo("controller_restored", PropertyInfo(Variant::INT, "device"), PropertyInfo(Variant::STRING, "user_id")));
	ADD_SIGNAL(MethodInfo("suspending"));
	ADD_SIGNAL(MethodInfo("resumed"));
	ADD_SIGNAL(MethodInfo("constrained_changed", PropertyInfo(Variant::BOOL, "constrained")));
	ADD_SIGNAL(MethodInfo("text_input_finished", PropertyInfo(Variant::BOOL, "accepted"), PropertyInfo(Variant::STRING, "text")));
	ADD_SIGNAL(MethodInfo("permission_changed", PropertyInfo(Variant::STRING, "user_id"), PropertyInfo(Variant::STRING, "permission")));
	ADD_SIGNAL(MethodInfo("achievement_changed", PropertyInfo(Variant::STRING, "user_id"), PropertyInfo(Variant::STRING, "achievement"), PropertyInfo(Variant::FLOAT, "percent")));

	BIND_ENUM_CONSTANT(PERMISSION_ALLOWED);
	BIND_ENUM_CONSTANT(PERMISSION_DENIED);
	BIND_ENUM_CONSTANT(PERMISSION_UNKNOWN);
}
