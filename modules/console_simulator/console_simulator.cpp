/**************************************************************************/
/*  console_simulator.cpp                                                 */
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

#include "console_simulator.h"

#include "console_overlay.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/main_loop.h"
#include "core/os/os.h"
#include "scene/main/canvas_layer.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "servers/display/display_server.h"
#include "servers/rendering/rendering_server.h"

#include "modules/platform_services/platform_services.h"

ConsoleSimulator *ConsoleSimulator::singleton = nullptr;

static constexpr uint64_t MB = 1024ull * 1024ull;

// ---------------------------------------------------------------------------------------------------------------------
// Provider

Dictionary ConsoleSimulatorProvider::user_to_dictionary(int p_index) const {
	Dictionary d;
	d["id"] = users[p_index].id;
	d["display_name"] = users[p_index].display_name;
	d["is_guest"] = false;
	d["signed_in"] = users[p_index].signed_in;
	return d;
}

int ConsoleSimulatorProvider::find_user(const String &p_id) const {
	for (int i = 0; i < users.size(); i++) {
		if (users[i].id == p_id) {
			return i;
		}
	}
	return -1;
}

String ConsoleSimulatorProvider::get_provider_name() const {
	return "Console simulator (" + profile.name + ")";
}

PackedStringArray ConsoleSimulatorProvider::get_capabilities() const {
	PackedStringArray caps;
	caps.push_back("users");
	caps.push_back("achievements");
	caps.push_back("presence");
	caps.push_back("text_input");
	caps.push_back("save_limits");
	caps.push_back("content_restrictions");
	caps.push_back("permissions");
	caps.push_back("safe_area");
	return caps;
}

TypedArray<Dictionary> ConsoleSimulatorProvider::get_users() const {
	TypedArray<Dictionary> ret;
	for (int i = 0; i < users.size(); i++) {
		ret.push_back(user_to_dictionary(i));
	}
	return ret;
}

bool ConsoleSimulatorProvider::request_sign_in(bool p_interactive) {
	for (int i = 0; i < users.size(); i++) {
		if (!users[i].signed_in) {
			users.write[i].signed_in = true;
			PlatformServices::get_singleton()->notify_user_signed_in(user_to_dictionary(i));
			return true;
		}
	}
	return true; // Everybody is signed in already.
}

bool ConsoleSimulatorProvider::request_user_switch(int p_controller) {
	if (ConsoleSimulator::get_singleton()) {
		ConsoleSimulator::get_singleton()->switch_user();
	}
	return true;
}

Dictionary ConsoleSimulatorProvider::get_save_limits() const {
	Dictionary d;
	if (profile.save_max_slot_bytes > 0) {
		d["max_slot_bytes"] = profile.save_max_slot_bytes;
	}
	if (profile.save_max_slots > 0) {
		d["max_slots"] = profile.save_max_slots;
	}
	return d;
}

TypedArray<Dictionary> ConsoleSimulatorProvider::get_achievements(const String &p_user_id) const {
	TypedArray<Dictionary> ret;
	const HashMap<String, float> *mine = achievements.getptr(p_user_id);
	if (mine) {
		for (const KeyValue<String, float> &kv : *mine) {
			Dictionary e;
			e["id"] = kv.key;
			e["percent"] = kv.value;
			e["unlocked"] = kv.value >= 100.0f;
			ret.push_back(e);
		}
	}
	return ret;
}

bool ConsoleSimulatorProvider::set_achievement_progress(const String &p_user_id, const String &p_achievement, float p_percent) {
	float &stored = achievements[p_user_id][p_achievement];
	if (p_percent > stored) {
		stored = p_percent;
		print_line(vformat("[ConsoleSimulator] achievement %s of %s: %d %%", p_achievement, p_user_id, (int)p_percent));
		PlatformServices::get_singleton()->notify_achievement_changed(p_user_id, p_achievement, p_percent);
	}
	return true;
}

bool ConsoleSimulatorProvider::set_presence(const String &p_user_id, const String &p_status, const Dictionary &p_data) {
	print_line(vformat("[ConsoleSimulator] presence of %s: %s %s", p_user_id, p_status, String(Variant(p_data))));
	return true;
}

bool ConsoleSimulatorProvider::request_text_input(const Dictionary &p_request) {
	// The simulated keyboard "types" the initial text, or a fixed text, and accepts.
	String text = p_request.get("initial_text", "");
	if (text.is_empty()) {
		text = "SimText";
	}
	const int max_length = p_request.get("max_length", -1);
	if (max_length > 0 && text.length() > max_length) {
		text = text.substr(0, max_length);
	}
	print_line("[ConsoleSimulator] on-screen keyboard answers: " + text);
	PlatformServices::get_singleton()->call_deferred(SNAME("notify_text_input_finished"), true, text);
	return true;
}

PackedStringArray ConsoleSimulatorProvider::get_preferred_languages() const {
	if (profile.language.is_empty()) {
		return PlatformServicesProvider::get_preferred_languages();
	}
	PackedStringArray ret;
	ret.push_back(profile.language);
	return ret;
}

Dictionary ConsoleSimulatorProvider::get_content_restrictions(const String &p_user_id) const {
	Dictionary d;
	d["age_limit"] = profile.age_limit;
	d["rating_system"] = "simulated";
	d["chat_allowed"] = profile.chat_allowed;
	d["user_content_allowed"] = profile.user_content_allowed;
	d["purchases_allowed"] = profile.purchases_allowed;
	return d;
}

int ConsoleSimulatorProvider::check_permission(const String &p_user_id, const String &p_permission) const {
	if (profile.denied_permissions.has(p_permission)) {
		return PlatformServices::PERMISSION_DENIED;
	}
	return PlatformServices::PERMISSION_ALLOWED;
}

Rect2 ConsoleSimulatorProvider::get_safe_area() const {
	const float margin = (1.0f - profile.safe_area_percent / 100.0f) * 0.5f;
	return Rect2(margin, margin, 1.0f - 2.0f * margin, 1.0f - 2.0f * margin);
}

// ---------------------------------------------------------------------------------------------------------------------
// Simulator

void ConsoleSimulator::register_settings() {
	GLOBAL_DEF(PropertyInfo(Variant::STRING, "console_simulator/profile", PROPERTY_HINT_ENUM_SUGGESTION, "home_like,handheld_like,low_spec"), String());
}

ConsoleSimulator::ConsoleSimulator() {
	singleton = this;
}

ConsoleSimulator::~ConsoleSimulator() {
	if (active) {
		stop();
	}
	singleton = nullptr;
}

void ConsoleSimulator::_log(const String &p_text) const {
	print_line("[ConsoleSimulator] " + p_text);
}

void ConsoleSimulator::_auto_start() {
	if (active || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	String name;
	for (const String &arg : OS::get_singleton()->get_cmdline_args()) {
		if (arg.begins_with("--console-profile=")) {
			name = arg.substr(String("--console-profile=").length());
		}
	}
	if (name.is_empty()) {
		name = GLOBAL_GET("console_simulator/profile");
	}
	if (!name.is_empty()) {
		start(name);
	}
}

PackedStringArray ConsoleSimulator::get_builtin_profiles() const {
	return ConsoleProfile::get_builtin_names();
}

Error ConsoleSimulator::start(const String &p_profile_name_or_path) {
	ERR_FAIL_COND_V_MSG(active, ERR_ALREADY_IN_USE, "ConsoleSimulator is running already.");
	ERR_FAIL_NULL_V_MSG(PlatformServices::get_singleton(), ERR_UNCONFIGURED, "ConsoleSimulator needs the platform_services module.");
	SceneTree *tree = SceneTree::get_singleton();
	ERR_FAIL_NULL_V_MSG(tree, ERR_UNCONFIGURED, "ConsoleSimulator can only start when the game runs.");

	String message;
	ConsoleProfile p;
	const Error err = ConsoleProfile::resolve(p_profile_name_or_path, p, message);
	ERR_FAIL_COND_V_MSG(err != OK, err, message);

	profile = p;
	active = true;
	suspended = false;
	mode_index = 0;
	active_user = 0;
	next_timeline = 0;
	keys_down.clear();
	for (int i = 0; i < 6; i++) {
		last_axis[i] = 0.0f;
	}
	start_msec = OS::get_singleton()->get_ticks_msec();
	last_hud_msec = 0;
	saved_max_fps = Engine::get_singleton()->get_max_fps();

	Input *input = Input::get_singleton();
	input->set_event_filter_function(&ConsoleSimulator::_input_filter);
	input->connect("joy_connection_changed", callable_mp(this, &ConsoleSimulator::_on_joy_connection_changed));

	// Virtual controller: a keyboard-driven pad, so a developer without a real controller can test.
	virtual_device = -1;
	virtual_connected = false;
	if (profile.controller_only && profile.virtual_controller) {
		const TypedArray<int> pads = input->get_connected_joypads();
		for (int i = 0; i < 16 && virtual_device < 0; i++) {
			if (!pads.has(i)) {
				virtual_device = i;
			}
		}
		Dictionary info;
		info["mapping_handled"] = true;
		input->joy_connection_changed(virtual_device, true, "Simulated controller", "console_simulator_virtual", info);
		virtual_connected = true;
	}

	// Services.
	provider.instantiate();
	provider->profile = profile;
	for (int i = 0; i < profile.user_count; i++) {
		ConsoleSimulatorProvider::SimUser u;
		u.id = vformat("sim_user_%d", i + 1);
		u.display_name = vformat("Player %d", i + 1);
		u.signed_in = i == 0 && profile.sign_in_at_start;
		provider->users.push_back(u);
	}
	PlatformServices *ps = PlatformServices::get_singleton();
	ps->set_provider(provider);
	if (provider->users[0].signed_in) {
		const int dev = _pad_device();
		if (dev >= 0) {
			ps->assign_controller(dev, provider->users[0].id);
		}
	}
	ps->apply_save_limits();

	// Display.
	if (!profile.display_modes.is_empty()) {
		_apply_display_mode(0);
	}

	// HUD and safe area.
	CanvasLayer *layer = memnew(CanvasLayer);
	layer->set_layer(128);
	layer->set_process_mode(Node::PROCESS_MODE_ALWAYS);
	ConsoleSimulatorOverlay *overlay = memnew(ConsoleSimulatorOverlay);
	overlay->configure(profile.safe_area_percent, profile.show_safe_area, profile.hud);
	layer->add_child(overlay);
	layer_id = layer->get_instance_id();
	overlay_id = overlay->get_instance_id();
	tree->get_root()->call_deferred(SNAME("add_child"), layer);

	tree->connect("process_frame", callable_mp(this, &ConsoleSimulator::_frame));
	_log(vformat("started with profile \"%s\" (controller only: %s, hotkeys: %s)", profile.name, profile.controller_only ? "yes" : "no", profile.hotkeys ? "F6 mode, F8 memory warning, F9 suspend/resume, F10 switch user, F11 unplug controller" : "off"));
	return OK;
}

void ConsoleSimulator::stop() {
	if (!active) {
		return;
	}
	if (suspended) {
		resume();
	}
	SceneTree *tree = SceneTree::get_singleton();
	if (tree && tree->is_connected("process_frame", callable_mp(this, &ConsoleSimulator::_frame))) {
		tree->disconnect("process_frame", callable_mp(this, &ConsoleSimulator::_frame));
	}
	Input *input = Input::get_singleton();
	if (input) {
		input->set_event_filter_function(nullptr);
		if (input->is_connected("joy_connection_changed", callable_mp(this, &ConsoleSimulator::_on_joy_connection_changed))) {
			input->disconnect("joy_connection_changed", callable_mp(this, &ConsoleSimulator::_on_joy_connection_changed));
		}
		if (virtual_connected) {
			input->joy_connection_changed(virtual_device, false, "", "");
		}
	}
	virtual_connected = false;
	if (PlatformServices::get_singleton()) {
		PlatformServices::get_singleton()->set_provider(Ref<PlatformServicesProvider>());
	}
	provider.unref();
	if (Node *layer = Object::cast_to<Node>(ObjectDB::get_instance(layer_id))) {
		if (layer->is_inside_tree()) {
			layer->queue_free();
		} else {
			memdelete(layer);
		}
	}
	layer_id = ObjectID();
	overlay_id = ObjectID();
	Engine::get_singleton()->set_max_fps(saved_max_fps);
	if (DisplayServer::get_singleton()) {
		DisplayServer::get_singleton()->window_set_flag(DisplayServerEnums::WINDOW_FLAG_RESIZE_DISABLED, false);
	}
	active = false;
	_log("stopped");
}

ConsoleSimulatorOverlay *ConsoleSimulator::_get_overlay() const {
	return Object::cast_to<ConsoleSimulatorOverlay>(ObjectDB::get_instance(overlay_id));
}

// Input.

bool ConsoleSimulator::_input_filter(const Ref<InputEvent> &p_event) {
	return singleton && singleton->_filter(p_event);
}

bool ConsoleSimulator::_filter(const Ref<InputEvent> &p_event) {
	if (!active) {
		return false;
	}
	Ref<InputEventKey> key = p_event;
	if (key.is_valid()) {
		if (profile.hotkeys) {
			const Key code = key->get_keycode();
			const bool is_hotkey = code == Key::F6 || code == Key::F8 || code == Key::F9 || code == Key::F10 || code == Key::F11;
			if (is_hotkey) {
				if (key->is_pressed() && !key->is_echo()) {
					// Deferred: the game's signal handlers must not run inside the input path.
					switch (code) {
						case Key::F6:
							callable_mp(this, &ConsoleSimulator::cycle_display_mode).call_deferred();
							break;
						case Key::F8:
							callable_mp(this, &ConsoleSimulator::trigger_memory_warning).call_deferred();
							break;
						case Key::F9:
							if (suspended) {
								callable_mp(this, &ConsoleSimulator::resume).call_deferred();
							} else {
								callable_mp(this, &ConsoleSimulator::suspend).call_deferred();
							}
							break;
						case Key::F10:
							callable_mp(this, &ConsoleSimulator::switch_user).call_deferred();
							break;
						case Key::F11:
							if (virtual_connected || unplugged_device < 0) {
								callable_mp(this, &ConsoleSimulator::disconnect_controller).call_deferred();
							} else {
								callable_mp(this, &ConsoleSimulator::reconnect_controller).call_deferred();
							}
							break;
						default:
							break;
					}
				}
				return true;
			}
		}
		if (suspended) {
			return true;
		}
		if (profile.controller_only) {
			if (profile.virtual_controller) {
				_virtual_key(key);
			}
			return true;
		}
		return false;
	}
	if (suspended) {
		return true;
	}
	if (profile.controller_only) {
		if (Object::cast_to<InputEventMouse>(p_event.ptr()) || Object::cast_to<InputEventScreenTouch>(p_event.ptr()) || Object::cast_to<InputEventScreenDrag>(p_event.ptr()) || Object::cast_to<InputEventGesture>(p_event.ptr())) {
			return true;
		}
	}
	return false;
}

void ConsoleSimulator::_send_virtual_button(int p_button, bool p_pressed) {
	Ref<InputEventJoypadButton> e;
	e.instantiate();
	e->set_device(virtual_device);
	e->set_button_index((JoyButton)p_button);
	e->set_pressed(p_pressed);
	e->set_pressure(p_pressed ? 1.0f : 0.0f);
	Input::get_singleton()->parse_input_event(e);
}

void ConsoleSimulator::_send_virtual_axis(int p_axis, float p_value) {
	ERR_FAIL_INDEX(p_axis, 6);
	if (last_axis[p_axis] == p_value) {
		return;
	}
	last_axis[p_axis] = p_value;
	Ref<InputEventJoypadMotion> e;
	e.instantiate();
	e->set_device(virtual_device);
	e->set_axis((JoyAxis)p_axis);
	e->set_axis_value(p_value);
	Input::get_singleton()->parse_input_event(e);
}

void ConsoleSimulator::_virtual_key(const Ref<InputEventKey> &p_key) {
	if (!virtual_connected || p_key->is_echo()) {
		return;
	}
	struct ButtonKey {
		Key key;
		JoyButton button;
	};
	static const ButtonKey buttons[] = {
		{ Key::ENTER, JoyButton::A },
		{ Key::KP_ENTER, JoyButton::A },
		{ Key::SPACE, JoyButton::A },
		{ Key::BACKSPACE, JoyButton::B },
		{ Key::X, JoyButton::X },
		{ Key::C, JoyButton::Y },
		{ Key::Q, JoyButton::LEFT_SHOULDER },
		{ Key::E, JoyButton::RIGHT_SHOULDER },
		{ Key::TAB, JoyButton::BACK },
		{ Key::P, JoyButton::START },
		{ Key::R, JoyButton::LEFT_STICK },
		{ Key::F, JoyButton::RIGHT_STICK },
		{ Key::UP, JoyButton::DPAD_UP },
		{ Key::DOWN, JoyButton::DPAD_DOWN },
		{ Key::LEFT, JoyButton::DPAD_LEFT },
		{ Key::RIGHT, JoyButton::DPAD_RIGHT },
	};
	const Key code = p_key->get_keycode();
	const bool pressed = p_key->is_pressed();
	if (pressed) {
		keys_down.insert((int64_t)code);
	} else {
		keys_down.erase((int64_t)code);
	}
	for (const ButtonKey &b : buttons) {
		if (b.key == code) {
			_send_virtual_button((int)b.button, pressed);
		}
	}
	if (code == Key::KEY_1) {
		_send_virtual_axis((int)JoyAxis::TRIGGER_LEFT, pressed ? 1.0f : 0.0f);
	} else if (code == Key::KEY_3) {
		_send_virtual_axis((int)JoyAxis::TRIGGER_RIGHT, pressed ? 1.0f : 0.0f);
	}
	const auto down = [&](Key p_k) { return keys_down.has((int64_t)p_k) ? 1.0f : 0.0f; };
	if (code == Key::A || code == Key::D) {
		_send_virtual_axis((int)JoyAxis::LEFT_X, down(Key::D) - down(Key::A));
	} else if (code == Key::W || code == Key::S) {
		_send_virtual_axis((int)JoyAxis::LEFT_Y, down(Key::S) - down(Key::W));
	} else if (code == Key::J || code == Key::L) {
		_send_virtual_axis((int)JoyAxis::RIGHT_X, down(Key::L) - down(Key::J));
	} else if (code == Key::I || code == Key::K) {
		_send_virtual_axis((int)JoyAxis::RIGHT_Y, down(Key::K) - down(Key::I));
	}
}

int ConsoleSimulator::_pad_device() const {
	if (virtual_connected) {
		return virtual_device;
	}
	const TypedArray<int> pads = Input::get_singleton()->get_connected_joypads();
	if (!pads.is_empty()) {
		return pads[0];
	}
	return -1;
}

void ConsoleSimulator::_on_joy_connection_changed(int p_device, bool p_connected) {
	// A controller that appears while nobody holds it goes to the active user, like on a console.
	if (!active || !p_connected || !provider.is_valid()) {
		return;
	}
	PlatformServices *ps = PlatformServices::get_singleton();
	if (ps->get_controller_user(p_device).is_empty() && provider->users[active_user].signed_in) {
		ps->assign_controller(p_device, provider->users[active_user].id);
		_log(vformat("controller %d goes to %s", p_device, provider->users[active_user].id));
	}
}

// Lifecycle and users.

void ConsoleSimulator::suspend() {
	if (!active || suspended) {
		return;
	}
	SceneTree *tree = SceneTree::get_singleton();
	suspended = true;
	paused_before_suspend = tree->is_paused();
	_log("suspend");
	PlatformServices::get_singleton()->notify_suspend();
	tree->notification(MainLoop::NOTIFICATION_APPLICATION_PAUSED);
	tree->set_pause(true);
	if (ConsoleSimulatorOverlay *overlay = _get_overlay()) {
		overlay->set_banner_text(profile.hotkeys ? "SUSPENDED   (F9 to resume)" : "SUSPENDED");
	}
}

void ConsoleSimulator::resume() {
	if (!active || !suspended) {
		return;
	}
	SceneTree *tree = SceneTree::get_singleton();
	suspended = false;
	tree->set_pause(paused_before_suspend);
	_log("resume");
	tree->notification(MainLoop::NOTIFICATION_APPLICATION_RESUMED);
	PlatformServices::get_singleton()->notify_resume();
	if (ConsoleSimulatorOverlay *overlay = _get_overlay()) {
		overlay->set_banner_text(String());
	}
}

void ConsoleSimulator::switch_user() {
	if (!active || !provider.is_valid()) {
		return;
	}
	PlatformServices *ps = PlatformServices::get_singleton();
	const int previous = active_user;
	active_user = (active_user + 1) % provider->users.size();
	ConsoleSimulatorProvider::SimUser &u = provider->users.write[active_user];
	if (!u.signed_in) {
		u.signed_in = true;
		ps->notify_user_signed_in(provider->user_to_dictionary(active_user));
	}
	const int dev = _pad_device();
	if (dev >= 0) {
		ps->assign_controller(dev, u.id);
	}
	_log(vformat("user switch %s -> %s", provider->users[previous].id, u.id));
}

void ConsoleSimulator::sign_out_current_user() {
	if (!active || !provider.is_valid()) {
		return;
	}
	ConsoleSimulatorProvider::SimUser &u = provider->users.write[active_user];
	if (!u.signed_in) {
		return;
	}
	u.signed_in = false;
	_log("sign out " + u.id);
	PlatformServices::get_singleton()->notify_user_signed_out(u.id);
}

void ConsoleSimulator::disconnect_controller() {
	if (!active) {
		return;
	}
	Input *input = Input::get_singleton();
	if (virtual_connected) {
		for (int a = 0; a < 6; a++) {
			last_axis[a] = 0.0f;
		}
		keys_down.clear();
		unplugged_device = virtual_device;
		unplugged_name = "Simulated controller";
		unplugged_guid = "console_simulator_virtual";
		virtual_connected = false;
		input->joy_connection_changed(virtual_device, false, "", "");
		_log("controller unplugged (virtual)");
		return;
	}
	const int dev = _pad_device();
	if (dev < 0) {
		return;
	}
	// A real pad: the services and the game see it disappear, but the driver keeps sending its input.
	unplugged_device = dev;
	unplugged_name = input->get_joy_name(dev);
	unplugged_guid = input->get_joy_guid(dev);
	input->joy_connection_changed(dev, false, "", "");
	_log(vformat("controller %d unplugged (a physical pad still sends input)", dev));
}

void ConsoleSimulator::reconnect_controller() {
	if (!active || unplugged_device < 0) {
		return;
	}
	Dictionary info;
	info["mapping_handled"] = unplugged_guid == "console_simulator_virtual";
	Input::get_singleton()->joy_connection_changed(unplugged_device, true, unplugged_name, unplugged_guid, info);
	if (unplugged_guid == "console_simulator_virtual") {
		virtual_connected = true;
		virtual_device = unplugged_device;
	}
	_log(vformat("controller %d plugged in again", unplugged_device));
	unplugged_device = -1;
}

void ConsoleSimulator::trigger_memory_warning() {
	if (!active) {
		return;
	}
	_log("memory warning (NOTIFICATION_OS_MEMORY_WARNING)");
	SceneTree::get_singleton()->notification(MainLoop::NOTIFICATION_OS_MEMORY_WARNING);
}

void ConsoleSimulator::cycle_display_mode() {
	if (!active || profile.display_modes.size() < 2) {
		return;
	}
	_apply_display_mode((mode_index + 1) % profile.display_modes.size());
}

void ConsoleSimulator::_apply_display_mode(int p_index) {
	ERR_FAIL_INDEX(p_index, profile.display_modes.size());
	mode_index = p_index;
	const ConsoleProfile::DisplayMode &m = profile.display_modes[p_index];
	if (DisplayServer *ds = DisplayServer::get_singleton()) {
		ds->window_set_flag(DisplayServerEnums::WINDOW_FLAG_RESIZE_DISABLED, true);
	}
	SceneTree *tree = SceneTree::get_singleton();
	if (tree && tree->get_root()) {
		tree->get_root()->set_size(m.size);
	}
	Engine::get_singleton()->set_max_fps(m.fps);
	_log(vformat("display mode %dx%d at %d fps", m.size.x, m.size.y, m.fps));
}

// Frame work.

void ConsoleSimulator::_run_timeline_action(const String &p_action, const String &p_argument) {
	_log("timeline: " + p_action);
	if (p_action == "suspend") {
		suspend();
	} else if (p_action == "resume") {
		resume();
	} else if (p_action == "switch_user") {
		switch_user();
	} else if (p_action == "sign_out") {
		sign_out_current_user();
	} else if (p_action == "disconnect_controller") {
		disconnect_controller();
	} else if (p_action == "reconnect_controller") {
		reconnect_controller();
	} else if (p_action == "memory_warning") {
		trigger_memory_warning();
	} else if (p_action == "display_mode") {
		if (p_argument.is_valid_int() && p_argument.to_int() >= 0 && p_argument.to_int() < profile.display_modes.size()) {
			_apply_display_mode(p_argument.to_int());
		} else {
			cycle_display_mode();
		}
	} else if (p_action == "quit") {
		SceneTree::get_singleton()->quit(p_argument.is_valid_int() ? p_argument.to_int() : 0);
	}
}

void ConsoleSimulator::_check_memory() {
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	if (profile.memory_limit_mb > 0) {
		const uint64_t used = OS::get_singleton()->get_static_memory_usage();
		const uint64_t limit = (uint64_t)profile.memory_limit_mb * MB;
		if (used * 10 >= limit * 9 && now - last_memory_warning_msec > 10000) {
			last_memory_warning_msec = now;
			trigger_memory_warning();
		}
		if (used > limit) {
			if (profile.memory_action == ConsoleProfile::MEMORY_QUIT) {
				ERR_PRINT(vformat("[ConsoleSimulator] memory limit exceeded: %d MB used, limit %d MB. A console would end the game here.", used / MB, profile.memory_limit_mb));
				SceneTree::get_singleton()->quit(77);
			} else if (now - last_memory_log_msec > 10000) {
				last_memory_log_msec = now;
				ERR_PRINT(vformat("[ConsoleSimulator] memory limit exceeded: %d MB used, limit %d MB.", used / MB, profile.memory_limit_mb));
			}
		}
	}
	if (profile.video_memory_limit_mb > 0 && RenderingServer::get_singleton()) {
		const uint64_t used = RenderingServer::get_singleton()->get_rendering_info(RSE::RENDERING_INFO_VIDEO_MEM_USED);
		if (used > (uint64_t)profile.video_memory_limit_mb * MB) {
			if (profile.memory_action == ConsoleProfile::MEMORY_QUIT) {
				ERR_PRINT(vformat("[ConsoleSimulator] video memory limit exceeded: %d MB used, limit %d MB.", used / MB, profile.video_memory_limit_mb));
				SceneTree::get_singleton()->quit(77);
			} else if (now - last_video_log_msec > 10000) {
				last_video_log_msec = now;
				ERR_PRINT(vformat("[ConsoleSimulator] video memory limit exceeded: %d MB used, limit %d MB.", used / MB, profile.video_memory_limit_mb));
			}
		}
	}
}

void ConsoleSimulator::_update_hud() {
	ConsoleSimulatorOverlay *overlay = _get_overlay();
	if (!overlay || !provider.is_valid()) {
		return;
	}
	String mode = "window as is";
	if (!profile.display_modes.is_empty()) {
		const ConsoleProfile::DisplayMode &m = profile.display_modes[mode_index];
		mode = vformat("%dx%d@%d", m.size.x, m.size.y, m.fps);
	}
	String mem = vformat("RAM %d MB", OS::get_singleton()->get_static_memory_usage() / MB);
	if (profile.memory_limit_mb > 0) {
		mem += vformat("/%d", profile.memory_limit_mb);
	}
	const int dev = _pad_device();
	const String pad = dev >= 0 ? vformat("pad %d", dev) : String("NO CONTROLLER");
	overlay->set_hud_text(vformat("SIM %s | %s | %s | %s | %s", profile.name, mode, mem, provider->users[active_user].id, pad));
}

void ConsoleSimulator::_frame() {
	if (!active) {
		return;
	}
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	const double elapsed = double(now - start_msec) / 1000.0;
	while (next_timeline < profile.timeline.size() && profile.timeline[next_timeline].time <= elapsed) {
		const ConsoleProfile::TimelineEvent e = profile.timeline[next_timeline++];
		_run_timeline_action(e.action, e.argument);
	}
	_check_memory();
	if (now - last_hud_msec >= 250) {
		last_hud_msec = now;
		_update_hud();
	}
}

Dictionary ConsoleSimulator::get_status() const {
	Dictionary d;
	d["active"] = active;
	if (!active) {
		return d;
	}
	d["profile"] = profile.name;
	d["suspended"] = suspended;
	d["display_mode_index"] = mode_index;
	d["memory_mb"] = (int64_t)(OS::get_singleton()->get_static_memory_usage() / MB);
	d["memory_limit_mb"] = profile.memory_limit_mb;
	d["active_user"] = provider.is_valid() ? provider->users[active_user].id : String();
	d["controller_device"] = _pad_device();
	d["controller_unplugged"] = unplugged_device >= 0;
	return d;
}

void ConsoleSimulator::_bind_methods() {
	ClassDB::bind_method(D_METHOD("start", "profile"), &ConsoleSimulator::start);
	ClassDB::bind_method(D_METHOD("stop"), &ConsoleSimulator::stop);
	ClassDB::bind_method(D_METHOD("is_active"), &ConsoleSimulator::is_active);
	ClassDB::bind_method(D_METHOD("get_profile_name"), &ConsoleSimulator::get_profile_name);
	ClassDB::bind_method(D_METHOD("get_profile"), &ConsoleSimulator::get_profile);
	ClassDB::bind_method(D_METHOD("get_builtin_profiles"), &ConsoleSimulator::get_builtin_profiles);
	ClassDB::bind_method(D_METHOD("suspend"), &ConsoleSimulator::suspend);
	ClassDB::bind_method(D_METHOD("resume"), &ConsoleSimulator::resume);
	ClassDB::bind_method(D_METHOD("is_suspended"), &ConsoleSimulator::is_suspended);
	ClassDB::bind_method(D_METHOD("switch_user"), &ConsoleSimulator::switch_user);
	ClassDB::bind_method(D_METHOD("sign_out_current_user"), &ConsoleSimulator::sign_out_current_user);
	ClassDB::bind_method(D_METHOD("disconnect_controller"), &ConsoleSimulator::disconnect_controller);
	ClassDB::bind_method(D_METHOD("reconnect_controller"), &ConsoleSimulator::reconnect_controller);
	ClassDB::bind_method(D_METHOD("trigger_memory_warning"), &ConsoleSimulator::trigger_memory_warning);
	ClassDB::bind_method(D_METHOD("cycle_display_mode"), &ConsoleSimulator::cycle_display_mode);
	ClassDB::bind_method(D_METHOD("get_status"), &ConsoleSimulator::get_status);
}
