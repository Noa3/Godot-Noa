/**************************************************************************/
/*  justamcp_runtime_input.cpp                                            */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             BLAZIUM ENGINE                             */
/*                          https://blazium.app                           */
/**************************************************************************/
/* Copyright (c) 2024-present Blazium Engine contributors.                */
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

#include "justamcp_perf_collector.h"
#include "justamcp_runtime.h"

#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/json.h"
#include "core/math/expression.h"
#include "core/object/message_queue.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "main/performance.h"
#include "scene/gui/base_button.h"
#include "scene/gui/control.h"
#include "scene/main/multiplayer_api.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "core/string/translation_server.h"
#include "scene/gui/menu_bar.h"
#include "scene/gui/menu_button.h"
#include "scene/gui/popup_menu.h"
#include "scene/main/window.h"
#include "servers/audio/audio_server.h"

#ifdef TOOLS_ENABLED
#include "editor/settings/editor_settings.h"
#endif

void JustAMCPRuntime::_inject_event(const Ref<InputEvent> &p_event, Window *p_window) {
	if (OS::get_singleton()) {
		JustAMCPPerfCollector::note_input_received(OS::get_singleton()->get_ticks_usec());
	}
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	if (tree && tree->get_root()) {
		Window *target = p_window ? p_window : static_cast<Window *>(tree->get_root());
		target->push_input(p_event);

		static String input_mode = OS::get_singleton()->get_environment("BLAZIUM_MCP_INPUT_MODE");
		if (input_mode == "os") {
			Ref<InputEventMouse> mouse_ev = p_event;
			if (mouse_ev.is_valid() && Input::get_singleton()) {
				Input::get_singleton()->warp_mouse(mouse_ev->get_global_position());
			}
		}
	}
}

Dictionary JustAMCPRuntime::_cmd_inject_action(const Dictionary &p_params) {
	String action = p_params.get("action", "");
	if (action.is_empty()) {
		Dictionary ret;
		ret["type"] = "error";
		ret["message"] = "Missing 'action'";
		return ret;
	}

	const bool has_pressed = p_params.has("pressed") || p_params.has("hold");
	const bool pressed = p_params.has("pressed") ? bool(p_params.get("pressed", true)) : true;

	if (!has_pressed || pressed) {
		Ref<InputEventAction> press;
		press.instantiate();
		press->set_action(action);
		press->set_pressed(true);
		_inject_event(press);
	}
	if (!has_pressed || !pressed) {
		Ref<InputEventAction> release;
		release.instantiate();
		release->set_action(action);
		release->set_pressed(false);
		_inject_event(release);
	}

	Dictionary ret;
	ret["type"] = "input_injected";
	ret["action"] = action;
	return ret;
}

Dictionary JustAMCPRuntime::_cmd_inject_key(const Dictionary &p_params) {
	String action = p_params.get("action", "");
	int keycode = p_params.get("keycode", -1);

	if (!action.is_empty()) {
		return _cmd_inject_action(p_params);
	}

	if (keycode < 0) {
		Dictionary ret;
		ret["type"] = "error";
		ret["message"] = "Provide 'action' or 'keycode'";
		return ret;
	}

	String window_error;
	Window *window = _target_window(p_params, window_error);
	if (!window) {
		Dictionary ret;
		ret["type"] = "error";
		ret["message"] = window_error;
		return ret;
	}
	// A printable key also carries its character, so text fields receive it (not only shortcuts).
	char32_t unicode = 0;
	if (p_params.has("unicode")) {
		const String u = p_params["unicode"];
		unicode = u.is_empty() ? 0 : u[0];
	} else if (keycode >= 32 && keycode < 127 && !p_params.get("no_unicode", false)) {
		unicode = char32_t(keycode);
		const bool shift = p_params.get("shift", false);
		if (unicode >= 'A' && unicode <= 'Z' && !shift) {
			unicode = unicode - 'A' + 'a';
		}
	}

	const bool has_pressed = p_params.has("pressed") || p_params.has("hold");
	const bool pressed = p_params.has("pressed") ? bool(p_params.get("pressed", true)) : true;

	if (!has_pressed || pressed) {
		Ref<InputEventKey> press;
		press.instantiate();
		press->set_keycode((Key)keycode);
		press->set_physical_keycode((Key)keycode);
		press->set_key_label((Key)keycode);
		press->set_unicode(unicode);
		press->set_shift_pressed(p_params.get("shift", false));
		press->set_ctrl_pressed(p_params.get("ctrl", false));
		press->set_alt_pressed(p_params.get("alt", false));
		press->set_pressed(true);
		_inject_event(press, window);
	}
	if (!has_pressed || !pressed) {
		Ref<InputEventKey> release;
		release.instantiate();
		release->set_keycode((Key)keycode);
		release->set_physical_keycode((Key)keycode);
		release->set_key_label((Key)keycode);
		release->set_pressed(false);
		_inject_event(release, window);
	}

	Dictionary ret;
	ret["type"] = "input_injected";
	ret["keycode"] = keycode;
	return ret;
}

static void _collect_popup_menus(Node *p_node, Vector<PopupMenu *> &r_menus);

Dictionary JustAMCPRuntime::_cmd_inject_mouse_click(const Dictionary &p_params) {
	String window_error;
	Window *window = _target_window(p_params, window_error);
	if (!window) {
		Dictionary ret;
		ret["type"] = "error";
		ret["message"] = window_error;
		return ret;
	}
	float x = p_params.get("x", 0.0f);
	float y = p_params.get("y", 0.0f);
	Vector2 pos(x, y);

	// A click outside an open popup menu only closes it. Report that, or close the popups first on request.
	int open_popups = 0;
	if (SceneTree *popup_tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop())) {
		Vector<PopupMenu *> popups;
		_collect_popup_menus(popup_tree->get_root(), popups);
		for (PopupMenu *pm : popups) {
			if (pm->is_visible() && pm != window) {
				open_popups++;
				if (bool(p_params.get("close_popups", false))) {
					pm->hide();
				}
			}
		}
	}

	const bool has_pressed = p_params.has("pressed") || p_params.has("hold");
	const bool pressed = p_params.has("pressed") ? bool(p_params.get("pressed", true)) : true;
	MouseButton button = MouseButton::LEFT;
	const int button_index = int(p_params.get("button", 1));
	if (button_index == 2) {
		button = MouseButton::RIGHT;
	} else if (button_index == 3) {
		button = MouseButton::MIDDLE;
	}

	if (!has_pressed || pressed) {
		Ref<InputEventMouseButton> press;
		press.instantiate();
		press->set_position(pos);
		press->set_global_position(pos);
		press->set_button_index(button);
		press->set_button_mask(MouseButtonMask::LEFT);
		press->set_pressed(true);
		_inject_event(press, window);
	}
	if (!has_pressed || !pressed) {
		Ref<InputEventMouseButton> release;
		release.instantiate();
		release->set_position(pos);
		release->set_global_position(pos);
		release->set_button_index(button);
		release->set_button_mask(MouseButtonMask::NONE);
		release->set_pressed(false);
		_inject_event(release, window);
	}

	Dictionary ret;
	ret["type"] = "input_injected";
	ret["x"] = x;
	ret["y"] = y;
	if (open_popups > 0) {
		if (bool(p_params.get("close_popups", false))) {
			ret["closed_popups"] = open_popups;
		} else {
			ret["popup_open_before_click"] = open_popups;
			ret["note"] = "A popup menu was open: this click may only have closed it. Click again, or pass close_popups=true.";
		}
	}
	return ret;
}

Dictionary JustAMCPRuntime::_cmd_inject_mouse_motion(const Dictionary &p_params) {
	String window_error;
	Window *window = _target_window(p_params, window_error);
	if (!window) {
		Dictionary ret;
		ret["type"] = "error";
		ret["message"] = window_error;
		return ret;
	}
	float x = p_params.get("x", 0.0f);
	float y = p_params.get("y", 0.0f);
	float rel_x = p_params.get("relative_x", 0.0f);
	float rel_y = p_params.get("relative_y", 0.0f);
	Vector2 pos(x, y);

	Ref<InputEventMouseMotion> motion;
	motion.instantiate();
	motion->set_position(pos);
	motion->set_global_position(pos);
	motion->set_relative(Vector2(rel_x, rel_y));
	_inject_event(motion, window);

	Dictionary ret;
	ret["type"] = "input_injected";
	ret["x"] = x;
	ret["y"] = y;
	return ret;
}

Dictionary JustAMCPRuntime::_cmd_inject_drag(const Dictionary &p_params) {
	Variant from_v = p_params.get("from", Variant());
	Variant to_v = p_params.get("to", Variant());

	if (from_v.get_type() != Variant::ARRAY || to_v.get_type() != Variant::ARRAY) {
		Dictionary ret;
		ret["type"] = "error";
		ret["message"] = "'from' and 'to' must be [x, y] arrays";
		return ret;
	}

	Array from_arr = from_v;
	Array to_arr = to_v;
	if (from_arr.size() < 2 || to_arr.size() < 2) {
		Dictionary ret;
		ret["type"] = "error";
		ret["message"] = "'from' and 'to' must each contain at least two numbers [x, y]";
		return ret;
	}

	Vector2 pos_from = Vector2(float(from_arr[0]), float(from_arr[1]));
	Vector2 pos_to = Vector2(float(to_arr[0]), float(to_arr[1]));

	Ref<InputEventMouseMotion> motion_start;
	motion_start.instantiate();
	motion_start->set_position(pos_from);
	motion_start->set_global_position(pos_from);
	motion_start->set_relative(Vector2());
	_inject_event(motion_start);

	Ref<InputEventMouseButton> press;
	press.instantiate();
	press->set_position(pos_from);
	press->set_global_position(pos_from);
	press->set_button_index(MouseButton::LEFT);
	press->set_button_mask(MouseButtonMask::LEFT);
	press->set_pressed(true);
	_inject_event(press);

	Ref<InputEventMouseMotion> motion_drag;
	motion_drag.instantiate();
	motion_drag->set_position(pos_to);
	motion_drag->set_global_position(pos_to);
	motion_drag->set_relative(pos_to - pos_from);
	motion_drag->set_button_mask(MouseButtonMask::LEFT);
	_inject_event(motion_drag);

	Ref<InputEventMouseButton> release;
	release.instantiate();
	release->set_position(pos_to);
	release->set_global_position(pos_to);
	release->set_button_index(MouseButton::LEFT);
	release->set_button_mask(MouseButtonMask::NONE);
	release->set_pressed(false);
	_inject_event(release);

	Dictionary ret;
	ret["type"] = "input_injected";
	ret["command"] = "inject_drag";
	ret["from"] = from_v;
	ret["to"] = to_v;
	return ret;
}

Dictionary JustAMCPRuntime::_cmd_inject_scroll(const Dictionary &p_params) {
	float x = p_params.get("x", 0.0f);
	float y = p_params.get("y", 0.0f);
	float delta = p_params.get("delta", -3.0f);
	Vector2 pos(x, y);

	MouseButton button = delta < 0 ? MouseButton::WHEEL_DOWN : MouseButton::WHEEL_UP;

	Ref<InputEventMouseButton> press;
	press.instantiate();
	press->set_position(pos);
	press->set_global_position(pos);
	press->set_button_index(button);
	press->set_factor(Math::abs(delta));
	press->set_pressed(true);
	_inject_event(press);

	Ref<InputEventMouseButton> release;
	release.instantiate();
	release->set_position(pos);
	release->set_global_position(pos);
	release->set_button_index(button);
	release->set_factor(Math::abs(delta));
	release->set_pressed(false);
	_inject_event(release);

	Dictionary ret;
	ret["type"] = "input_injected";
	ret["command"] = "inject_scroll";
	ret["x"] = x;
	ret["y"] = y;
	ret["delta"] = delta;
	return ret;
}

Dictionary JustAMCPRuntime::_cmd_inject_gesture(const Dictionary &p_params) {
	String gtype = String(p_params.get("type", "")).to_lower();
	Dictionary params_dict = p_params.get("params", Dictionary());

	Variant center_v = params_dict.get("center", Variant());
	Vector2 center;
	if (center_v.get_type() == Variant::ARRAY) {
		Array ca = center_v;
		if (ca.size() >= 2) {
			center = Vector2(float(ca[0]), float(ca[1]));
		}
	}

	if (gtype == "pinch") {
		float scale_val = params_dict.get("scale", 1.1f);
		Ref<InputEventMagnifyGesture> ev;
		ev.instantiate();
		ev->set_position(center);
		ev->set_factor(scale_val);
		_inject_event(ev);

		Dictionary ret;
		ret["type"] = "input_injected";
		ret["command"] = "inject_gesture";
		ret["gesture"] = "pinch";
		return ret;
	} else if (gtype == "swipe") {
		Variant delta_v = params_dict.get("delta", Variant());
		Vector2 delta_vec;
		if (delta_v.get_type() == Variant::ARRAY) {
			Array da = delta_v;
			if (da.size() >= 2) {
				delta_vec = Vector2(float(da[0]), float(da[1]));
			}
		}
		Ref<InputEventPanGesture> ev;
		ev.instantiate();
		ev->set_position(center);
		ev->set_delta(delta_vec);
		_inject_event(ev);

		Dictionary ret;
		ret["type"] = "input_injected";
		ret["command"] = "inject_gesture";
		ret["gesture"] = "swipe";
		return ret;
	}

	Dictionary ret;
	ret["type"] = "error";
	ret["message"] = "gesture 'type' must be 'pinch' or 'swipe'";
	return ret;
}

Dictionary JustAMCPRuntime::_cmd_inject_gamepad(const Dictionary &p_params) {
	int device = p_params.get("device", 0);
	String input_type = p_params.get("type", "button");

	if (input_type == "button") {
		int button_index = p_params.get("index", (int)JoyButton::A);
		float pressure = p_params.get("pressure", 1.0f);
		bool pressed = p_params.get("pressed", true);

		Ref<InputEventJoypadButton> ev;
		ev.instantiate();
		ev->set_device(device);
		ev->set_button_index((JoyButton)button_index);
		ev->set_pressure(pressure);
		ev->set_pressed(pressed);
		_inject_event(ev);

	} else if (input_type == "axis") {
		int axis_index = p_params.get("index", (int)JoyAxis::LEFT_X);
		float value = p_params.get("value", 1.0f);

		Ref<InputEventJoypadMotion> ev;
		ev.instantiate();
		ev->set_device(device);
		ev->set_axis((JoyAxis)axis_index);
		ev->set_axis_value(value);
		_inject_event(ev);
	}

	Dictionary ret;
	ret["type"] = "input_injected";
	ret["device"] = device;
	return ret;
}

// Finds a window by id (instance id), name or title; empty means the main window.
static void _collect_windows(Node *p_node, Vector<Window *> &r_windows) {
	if (Window *w = Object::cast_to<Window>(p_node)) {
		r_windows.push_back(w);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_windows(p_node->get_child(i), r_windows);
	}
}

Window *JustAMCPRuntime::_target_window(const Dictionary &p_params, String &r_error) {
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	if (!tree || !tree->get_root()) {
		r_error = "No SceneTree or window available";
		return nullptr;
	}
	if (!p_params.has("window") || String(p_params["window"]).is_empty() || String(p_params["window"]) == "main") {
		return tree->get_root();
	}
	const Variant wanted = p_params["window"];
	Vector<Window *> windows;
	_collect_windows(tree->get_root(), windows);
	for (Window *w : windows) {
		if (wanted.get_type() == Variant::INT || wanted.get_type() == Variant::FLOAT || String(wanted).is_valid_int()) {
			if (uint64_t(w->get_instance_id()) == uint64_t(int64_t(wanted))) {
				return w;
			}
		} else if (String(w->get_name()) == String(wanted) || w->get_title() == String(wanted)) {
			return w;
		}
	}
	r_error = "Window not found: " + String(wanted) + " (use list_windows)";
	return nullptr;
}

Dictionary JustAMCPRuntime::_cmd_list_windows(const Dictionary &p_params) {
	Dictionary ret;
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	if (!tree || !tree->get_root()) {
		ret["type"] = "error";
		ret["message"] = "No SceneTree available";
		return ret;
	}
	const bool visible_only = p_params.get("visible_only", true);
	Vector<Window *> windows;
	_collect_windows(tree->get_root(), windows);
	Array list;
	for (Window *w : windows) {
		if (visible_only && !w->is_visible()) {
			continue;
		}
		Dictionary d;
		d["id"] = uint64_t(w->get_instance_id());
		d["class"] = w->get_class();
		d["name"] = String(w->get_name());
		d["title"] = w->get_title();
		d["main"] = (w == tree->get_root());
		d["visible"] = w->is_visible();
		d["embedded"] = w->is_embedded();
		d["position"] = Vector2(w->get_position());
		d["size"] = Vector2(w->get_size());
		list.push_back(d);
	}
	ret["type"] = "windows";
	ret["windows"] = list;
	return ret;
}

// Menu texts differ per language, ellipsis and spacing: compare without case, trailing dots/ellipsis and
// (non-breaking) spaces.
static String _menu_norm(const String &p_text) {
	String t = p_text.replace(String::chr(0xA0), " ").replace(String::chr(0x2026), "...").replace("&", "").strip_edges().to_lower();
	while (t.ends_with(".") || t.ends_with(" ")) {
		t = t.substr(0, t.length() - 1);
	}
	return t;
}

struct _MenuHit {
	PopupMenu *menu = nullptr;
	int index = -1;
};

static void _collect_popup_menus(Node *p_node, Vector<PopupMenu *> &r_menus) {
	if (PopupMenu *pm = Object::cast_to<PopupMenu>(p_node)) {
		r_menus.push_back(pm);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_popup_menus(p_node->get_child(i), r_menus);
	}
}

// Candidates: the text as given and its translation by the editor (so English texts work in other languages).
static Vector<String> _menu_candidates(const String &p_text) {
	Vector<String> out;
	out.push_back(_menu_norm(p_text));
	TranslationServer *ts = TranslationServer::get_singleton();
	if (ts && ts->get_editor_domain().is_valid()) {
		for (const String &variant : { p_text, p_text + "...", p_text.strip_edges().trim_suffix("...") + "..." }) {
			const String tr = String(ts->get_editor_domain()->translate(variant, StringName()));
			const String n = _menu_norm(tr);
			if (!n.is_empty() && !out.has(n)) {
				out.push_back(n);
			}
		}
	}
	return out;
}

// Order of preference: exact, unique prefix, unique part of the text. Ambiguous matches give no hit.
static bool _find_menu_entry(const Vector<PopupMenu *> &p_menus, const String &p_text, _MenuHit &r_hit, String &r_ambiguous) {
	const Vector<String> wanted = _menu_candidates(p_text);
	for (int mode = 0; mode < 3; mode++) {
		Vector<_MenuHit> hits;
		for (PopupMenu *pm : p_menus) {
			for (int i = 0; i < pm->get_item_count(); i++) {
				if (pm->is_item_separator(i) || pm->is_item_disabled(i)) {
					continue;
				}
				const String item = _menu_norm(pm->get_item_text(i));
				for (const String &w : wanted) {
					const bool ok = w.is_empty() ? false : (mode == 0 ? item == w : (mode == 1 ? item.begins_with(w) : item.contains(w)));
					if (ok) {
						_MenuHit h;
						h.menu = pm;
						h.index = i;
						hits.push_back(h);
						break;
					}
				}
			}
		}
		if (hits.size() == 1 || (hits.size() > 1 && mode == 0)) {
			r_hit = hits[0];
			return true;
		}
		if (hits.size() > 1) {
			for (const _MenuHit &h : hits) {
				r_ambiguous += (r_ambiguous.is_empty() ? "" : ", ") + h.menu->get_item_text(h.index);
			}
			return false;
		}
	}
	return false;
}

static Array _menu_entry_list(const Vector<PopupMenu *> &p_menus, bool p_visible_only) {
	Array list;
	for (PopupMenu *pm : p_menus) {
		if (p_visible_only && !pm->is_visible()) {
			continue;
		}
		for (int i = 0; i < pm->get_item_count() && list.size() < 80; i++) {
			if (!pm->is_item_separator(i)) {
				Dictionary d;
				d["menu"] = String(pm->get_name());
				d["index"] = i;
				d["text"] = pm->get_item_text(i);
				d["disabled"] = pm->is_item_disabled(i);
				list.push_back(d);
			}
		}
	}
	return list;
}

Dictionary JustAMCPRuntime::_cmd_activate_menu_item(const Dictionary &p_params) {
	Dictionary ret;
	const String text = String(p_params.get("text", "")).strip_edges();
	const bool has_index = p_params.has("index");
	if (text.is_empty() && !has_index) {
		ret["type"] = "error";
		ret["message"] = "Give 'text' (case-insensitive, trailing dots ignored, unique prefix or part of the text, English texts work too) or 'index' (of the open popup menu).";
		return ret;
	}
	String window_error;
	Window *window = _target_window(p_params, window_error);
	if (!window) {
		ret["type"] = "error";
		ret["message"] = window_error;
		return ret;
	}
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	Vector<PopupMenu *> all_menus;
	_collect_popup_menus(tree->get_root(), all_menus);
	Vector<PopupMenu *> open_menus;
	for (PopupMenu *pm : all_menus) {
		if (pm->is_visible()) {
			open_menus.push_back(pm);
		}
	}
	PopupMenu *menu = nullptr;
	int index = -1;
	if (has_index) {
		// An index refers to the open popup menu (the last opened one, or the one given as 'window').
		if (window != tree->get_root()) {
			menu = Object::cast_to<PopupMenu>(window);
		} else if (!open_menus.is_empty()) {
			menu = open_menus[open_menus.size() - 1];
		}
		index = int(p_params["index"]);
		if (!menu || index < 0 || index >= menu->get_item_count() || menu->is_item_disabled(index) || menu->is_item_separator(index)) {
			ret["type"] = "error";
			ret["message"] = "No open popup menu with an enabled entry at that index. Use editor_ui_menu_open first.";
			ret["entries"] = _menu_entry_list(open_menus, true);
			return ret;
		}
	} else {
		_MenuHit hit;
		String ambiguous;
		bool found = _find_menu_entry(open_menus, text, hit, ambiguous);
		if (!found && ambiguous.is_empty() && !bool(p_params.get("open_only", false))) {
			found = _find_menu_entry(all_menus, text, hit, ambiguous);
		}
		if (!found) {
			ret["type"] = "error";
			const Array entries = _menu_entry_list(open_menus.is_empty() ? all_menus : open_menus, !open_menus.is_empty());
			String names;
			for (int i = 0; i < entries.size() && i < 40; i++) {
				names += (i ? " | " : "") + String(Dictionary(entries[i]).get("text", ""));
			}
			ret["message"] = (ambiguous.is_empty() ? "No enabled menu entry matches '" + text + "'." : "'" + text + "' is ambiguous: " + ambiguous + ".") + " Available entries: " + names;
			ret["entries"] = entries;
			return ret;
		}
		menu = hit.menu;
		index = hit.index;
	}
	const String activated = menu->get_item_text(index);
	menu->activate_item(index);
	ret["type"] = "input_injected";
	ret["menu"] = String(menu->get_name());
	ret["index"] = index;
	ret["text"] = activated;
	return ret;
}

// Opens a top level menu (menu bar entry or menu button) by its name; lists the names when none matches.
Dictionary JustAMCPRuntime::_cmd_open_menu(const Dictionary &p_params) {
	Dictionary ret;
	const String text = String(p_params.get("text", "")).strip_edges();
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	if (!tree || !tree->get_root()) {
		ret["type"] = "error";
		ret["message"] = "No SceneTree available";
		return ret;
	}
	struct Entry {
		String title;
		PopupMenu *popup = nullptr;
		Control *anchor = nullptr;
	};
	Vector<Entry> entries;
	List<Node *> stack;
	stack.push_back(tree->get_root());
	while (!stack.is_empty()) {
		Node *n = stack.front()->get();
		stack.pop_front();
		if (MenuBar *bar = Object::cast_to<MenuBar>(n)) {
			for (int i = 0; i < bar->get_menu_count(); i++) {
				Entry e;
				e.title = bar->get_menu_title(i);
				e.popup = bar->get_menu_popup(i);
				e.anchor = bar;
				entries.push_back(e);
			}
		} else if (MenuButton *mb = Object::cast_to<MenuButton>(n)) {
			if (mb->is_visible_in_tree() && !mb->get_text().is_empty()) {
				Entry e;
				e.title = mb->get_text();
				e.popup = mb->get_popup();
				e.anchor = mb;
				entries.push_back(e);
			}
		}
		for (int i = 0; i < n->get_child_count(); i++) {
			stack.push_back(n->get_child(i));
		}
	}
	const Vector<String> wanted = _menu_candidates(text);
	int chosen = -1;
	for (int mode = 0; mode < 3 && chosen < 0; mode++) {
		int hits = 0;
		int last = -1;
		for (int i = 0; i < entries.size(); i++) {
			const String t = _menu_norm(entries[i].title);
			for (const String &w : wanted) {
				if (!w.is_empty() && (mode == 0 ? t == w : (mode == 1 ? t.begins_with(w) : t.contains(w)))) {
					hits++;
					last = i;
					break;
				}
			}
		}
		if (hits == 1 || (hits > 1 && mode == 0)) {
			chosen = last;
		}
	}
	if (chosen < 0) {
		Array names;
		for (const Entry &e : entries) {
			names.push_back(e.title);
		}
		ret["type"] = "error";
		String joined;
		for (int i = 0; i < names.size(); i++) {
			joined += (i ? " | " : "") + String(names[i]);
		}
		ret["message"] = (text.is_empty() ? String("Give the menu name in 'text'.") : "No menu matches '" + text + "'.") + " Available menus: " + joined;
		ret["menus"] = names;
		return ret;
	}
	Entry &e = entries.write[chosen];
	if (MenuButton *mb = Object::cast_to<MenuButton>(e.anchor)) {
		mb->show_popup();
	} else {
		// The popup of a menu bar entry is placed below the bar.
		const Rect2 rect = e.anchor->get_global_rect();
		e.popup->popup_on_parent(Rect2i(Point2i(rect.position.x, rect.position.y + rect.size.y), Size2i()));
	}
	ret["type"] = "input_injected";
	ret["menu"] = e.title;
	ret["window"] = uint64_t(e.popup->get_instance_id());
	Array items;
	for (int i = 0; i < e.popup->get_item_count(); i++) {
		if (!e.popup->is_item_separator(i)) {
			items.push_back(e.popup->get_item_text(i));
		}
	}
	ret["entries"] = items;
	return ret;
}

Dictionary JustAMCPRuntime::_cmd_inject_text(const Dictionary &p_params) {
	Dictionary ret;
	const String text = p_params.get("text", "");
	if (text.is_empty()) {
		ret["type"] = "error";
		ret["message"] = "Missing 'text'";
		return ret;
	}
	String window_error;
	Window *window = _target_window(p_params, window_error);
	if (!window) {
		ret["type"] = "error";
		ret["message"] = window_error;
		return ret;
	}
	for (int i = 0; i < text.length(); i++) {
		const char32_t c = text[i];
		Key key = Key::NONE;
		if (c >= 'a' && c <= 'z') {
			key = (Key)(c - 'a' + 'A');
		} else if (c < 127 && c >= 32) {
			key = (Key)c;
		}
		for (int phase = 0; phase < 2; phase++) {
			Ref<InputEventKey> ev;
			ev.instantiate();
			ev->set_keycode(key);
			ev->set_physical_keycode(key);
			ev->set_key_label(key);
			ev->set_unicode(phase == 0 ? c : 0);
			ev->set_shift_pressed(c >= 'A' && c <= 'Z');
			ev->set_pressed(phase == 0);
			_inject_event(ev, window);
		}
	}
	ret["type"] = "input_injected";
	ret["characters"] = text.length();
	return ret;
}
