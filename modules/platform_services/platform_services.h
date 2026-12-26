/**************************************************************************/
/*  platform_services.h                                                   */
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

#include "core/input/input.h"
#include "core/object/object.h"
#include "core/object/ref_counted.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"

class PlatformServicesProvider;

// Generic platform services: users, controller-to-user assignment, lifecycle, achievements, presence, text input,
// language, content restrictions and permissions. It is a neutral layer: it knows no platform. A platform port, a store
// package or the console simulator sets a PlatformServicesProvider; without one the services behave like a PC with one
// always signed-in local user. See docs/godot-noa/CONSOLES.md.
class PlatformServices : public Object {
	GDCLASS(PlatformServices, Object);

public:
	enum Permission {
		PERMISSION_ALLOWED,
		PERMISSION_DENIED,
		PERMISSION_UNKNOWN,
	};

private:
	static PlatformServices *singleton;

	Ref<PlatformServicesProvider> provider;

	// Registry of users, filled from the provider and the notify_* calls.
	Vector<String> user_order;
	HashMap<String, Dictionary> users;
	String primary_user_id;

	HashMap<int, String> controller_users; // device -> user id
	HashSet<int> lost_controllers; // assigned devices that are currently disconnected

	bool suspended = false;
	bool constrained = false;

	mutable HashSet<String> reported_missing;
	Dictionary local_achievements; // user id -> { achievement id -> percent }, used when the provider has no achievements.
	bool local_achievements_loaded = false;

	void _refresh_users();
	void _on_joy_connection_changed(int p_device, bool p_connected);
	String _resolve_user(const String &p_user_id) const;
	void _load_local_achievements();
	void _save_local_achievements();

protected:
	static void _bind_methods();

public:
	static PlatformServices *get_singleton() { return singleton; }
	static void register_settings();

	// Provider.
	void set_provider(const Ref<PlatformServicesProvider> &p_provider);
	Ref<PlatformServicesProvider> get_provider() const;
	String get_provider_name() const;
	PackedStringArray get_capabilities() const;
	bool has_capability(const String &p_capability) const;
	bool is_default_provider() const { return provider.is_null(); }

	// Users.
	TypedArray<Dictionary> get_users() const;
	Dictionary get_primary_user() const;
	String get_primary_user_id() const { return primary_user_id; }
	bool is_signed_in() const;
	void request_sign_in(bool p_interactive = true);
	void request_user_switch(int p_controller = -1);

	// Controllers.
	void assign_controller(int p_device, const String &p_user_id);
	void unassign_controller(int p_device);
	String get_controller_user(int p_device) const;
	PackedInt32Array get_user_controllers(const String &p_user_id) const;
	PackedInt32Array get_unassigned_controllers() const;
	bool is_controller_lost(int p_device) const { return lost_controllers.has(p_device); }
	bool is_pause_recommended() const { return !lost_controllers.is_empty(); }

	// Lifecycle.
	void notify_suspend();
	void notify_resume();
	bool is_suspended() const { return suspended; }
	void notify_constrained(bool p_constrained);
	bool is_constrained() const { return constrained; }

	// Save data.
	Dictionary get_save_limits() const;
	bool apply_save_limits();

	// Achievements.
	void unlock_achievement(const String &p_achievement, const String &p_user_id = String());
	void set_achievement_progress(const String &p_achievement, float p_percent, const String &p_user_id = String());
	TypedArray<Dictionary> get_achievements(const String &p_user_id = String()) const;

	// Presence.
	void set_presence(const String &p_status, const Dictionary &p_data = Dictionary(), const String &p_user_id = String());

	// On-screen keyboard.
	void request_text_input(const String &p_title, const String &p_initial_text = String(), int p_max_length = -1, bool p_multiline = false, const String &p_hint = String());

	// Safe area: the part of a window of the given size (default: the main window) in which important things (HUD, text) are shown. Pixels.
	Rect2 get_safe_area(const Size2 &p_size = Size2()) const;

	// Language, content restrictions, permissions.
	String get_system_language() const;
	PackedStringArray get_preferred_languages() const;
	Dictionary get_content_restrictions(const String &p_user_id = String()) const;
	Permission check_permission(const String &p_permission, const String &p_user_id = String()) const;

	// Called by providers and platform ports to report events.
	void notify_user_signed_in(const Dictionary &p_user);
	void notify_user_signed_out(const String &p_user_id);
	void notify_text_input_finished(bool p_accepted, const String &p_text);
	void notify_permission_changed(const String &p_user_id, const String &p_permission);
	void notify_achievement_changed(const String &p_user_id, const String &p_achievement, float p_percent);

	// C++ only: say once that a feature has no implementation on this platform.
	void report_not_implemented(const String &p_feature) const;

	PlatformServices();
	~PlatformServices();
};

VARIANT_ENUM_CAST(PlatformServices::Permission);
