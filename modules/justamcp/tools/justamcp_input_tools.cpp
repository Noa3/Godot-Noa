/**************************************************************************/
/*  justamcp_input_tools.cpp                                              */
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

#include "justamcp_input_tools.h"

#include "core/os/keyboard.h"
#include "core/os/os.h"

#include "../justamcp_mcp_tool_macros.h"
#include "../justamcp_runtime.h"

#ifdef TOOLS_ENABLED
#include "justamcp_debugger_tools.h"

#include "editor/editor_interface.h"
#endif

// Input for the running game. The events go to the game process over the debugger connection (the same
// channel the other runtime tools use), where the module's runtime injects them. A call succeeds only
// when the game confirms the injection; it never reports "sent" for something nobody received.

void JustAMCPInputTools::_bind_methods() {}

JustAMCPInputTools::JustAMCPInputTools() {}
JustAMCPInputTools::~JustAMCPInputTools() {}

static bool _justamcp_game_input_bridge_active() {
#ifdef TOOLS_ENABLED
	return EditorInterface::get_singleton() && EditorInterface::get_singleton()->is_playing_scene();
#else
	return JustAMCPRuntime::get_singleton() != nullptr;
#endif
}

static Dictionary _justamcp_input_bridge_inactive_error() {
	return MCP_ERROR(-32000, "Game input bridge inactive. Start play mode with MCP enabled before simulating input.");
}

static Vector2 _event_position(const Dictionary &p_event) {
	const Dictionary pos = p_event.get("position", Dictionary());
	return Vector2(float(pos.get("x", p_event.get("x", 0.0))), float(pos.get("y", p_event.get("y", 0.0))));
}

// Asks the game to run one runtime command and checks its answer.
static String _send_command(const String &p_command, const Dictionary &p_params) {
#ifdef TOOLS_ENABLED
	Dictionary reply;
	String error;
	if (!JustAMCPDebuggerBridge::send_game_command(p_command, p_params, 10000, reply, error)) {
		return error.is_empty() ? String("The game did not answer.") : error;
	}
	if (String(reply.get("type", "")) == "error" || (reply.has("ok") && !bool(reply["ok"]))) {
		return String(reply.get("message", reply.get("error", "The game refused the command.")));
	}
	return String();
#else
	JustAMCPRuntime *runtime = JustAMCPRuntime::get_singleton();
	if (!runtime) {
		return "Game control is not available.";
	}
	const Dictionary reply = runtime->execute_command(p_command, p_params);
	if (String(reply.get("type", "")) == "error") {
		return String(reply.get("message", "The game refused the command."));
	}
	return String();
#endif
}

static int _keycode_from_variant(const Variant &p_key) {
	if (p_key.get_type() == Variant::INT || p_key.get_type() == Variant::FLOAT) {
		return int(p_key);
	}
	const String name = String(p_key).strip_edges();
	if (name.is_empty()) {
		return -1;
	}
	int code = int(find_keycode(name));
	if (code == 0 && name.length() == 1) {
		code = int(name.to_upper()[0]);
	}
	return code == 0 ? -1 : code;
}

String JustAMCPInputTools::_deliver_to_game(const Dictionary &p_event, bool p_tap) {
	const String type = String(p_event.get("type", ""));
	Dictionary params;
	String command;
	bool has_pressed = p_event.has("pressed");
	bool pressed = bool(p_event.get("pressed", true));

	if (type == "key") {
		const int code = _keycode_from_variant(p_event.get("keycode", Variant()));
		if (code < 0) {
			return "Unknown keycode: " + String(p_event.get("keycode", ""));
		}
		command = "inject_key";
		params["keycode"] = code;
	} else if (type == "action") {
		command = "inject_action";
		params["action"] = p_event.get("action", "");
	} else if (type == "mouse_button") {
		const Vector2 pos = _event_position(p_event);
		command = "inject_mouse_click";
		params["x"] = pos.x;
		params["y"] = pos.y;
		params["button"] = int(p_event.get("button", 1));
	} else if (type == "mouse_motion") {
		const Vector2 pos = _event_position(p_event);
		const Dictionary rel = p_event.get("relative", Dictionary());
		Dictionary d;
		d["x"] = pos.x;
		d["y"] = pos.y;
		d["relative_x"] = float(rel.get("x", p_event.get("relative_x", 0.0)));
		d["relative_y"] = float(rel.get("y", p_event.get("relative_y", 0.0)));
		return _send_command("inject_mouse_motion", d);
	} else if (type == "joypad_button" || type == "joypad_motion") {
		command = "inject_gamepad";
		params["device"] = int(p_event.get("device", 0));
		if (type == "joypad_button") {
			params["type"] = "button";
			params["index"] = int(p_event.get("button_index", 0));
			params["pressure"] = float(p_event.get("pressure", 1.0));
			params["pressed"] = pressed;
		} else {
			params["type"] = "axis";
			params["index"] = int(p_event.get("axis", 0));
			params["value"] = float(p_event.get("axis_value", 0.0));
		}
		return _send_command(command, params);
	} else {
		return "Event type '" + type + "' is not supported for the running game (key, action, mouse_button, mouse_motion, joypad_button and joypad_motion are).";
	}

	if (p_tap && (!has_pressed || pressed)) {
		// A tap: press, let the game run a few frames, release. A same-frame press and release is lost to
		// code that polls Input.
		params["pressed"] = true;
		String err = _send_command(command, params);
		if (!err.is_empty()) {
			return err;
		}
		OS::get_singleton()->delay_usec(70000);
		params["pressed"] = false;
		return _send_command(command, params);
	}
	if (has_pressed) {
		params["pressed"] = pressed;
	}
	return _send_command(command, params);
}

Dictionary JustAMCPInputTools::_deliver_result(const Dictionary &p_event, const String &p_error) {
	if (!p_error.is_empty()) {
		return MCP_ERROR(-32000, p_error);
	}
	Dictionary res;
	res["sent"] = true;
	res["delivered"] = true;
	res["event"] = p_event;
	return MCP_SUCCESS(res);
}

Dictionary JustAMCPInputTools::execute_tool(const String &p_tool_name, const Dictionary &p_args) {
	if (p_tool_name == "simulate_key") {
		return _simulate_key(p_args);
	}
	if (p_tool_name == "simulate_mouse_click") {
		return _simulate_mouse_click(p_args);
	}
	if (p_tool_name == "simulate_mouse_move") {
		return _simulate_mouse_move(p_args);
	}
	if (p_tool_name == "simulate_action") {
		return _simulate_action(p_args);
	}
	if (p_tool_name == "simulate_touch") {
		return _simulate_touch(p_args);
	}
	if (p_tool_name == "simulate_gamepad") {
		return _simulate_gamepad(p_args);
	}
	if (p_tool_name == "simulate_sequence") {
		return _simulate_sequence(p_args);
	}
	if (p_tool_name == "input_record") {
		return _input_record(p_args);
	}
	if (p_tool_name == "input_replay") {
		return _input_replay(p_args);
	}
	if (p_tool_name == "simulate_text") {
		return _simulate_text(p_args);
	}
	if (p_tool_name == "editor_ui_text") {
		return _editor_ui_text(p_args);
	}
	if (p_tool_name == "editor_ui_windows") {
		return _editor_ui_windows(p_args);
	}
	if (p_tool_name == "editor_ui_menu_open") {
		return _editor_ui_menu_open(p_args);
	}
	if (p_tool_name == "editor_ui_menu_item") {
		return _editor_ui_menu_item(p_args);
	}
	if (p_tool_name == "editor_ui_screenshot") {
		return _editor_ui_screenshot(p_args);
	}
	if (p_tool_name == "editor_ui_click") {
		return _editor_ui_click(p_args);
	}
	if (p_tool_name == "editor_ui_key") {
		return _editor_ui_key(p_args);
	}

	return MCP_ERROR(-32601, "Method not found: " + p_tool_name);
}

Dictionary JustAMCPInputTools::_simulate_key(const Dictionary &p_params) {
	if (!_justamcp_game_input_bridge_active()) {
		return _justamcp_input_bridge_inactive_error();
	}
	if (!p_params.has("keycode")) {
		return MCP_INVALID_PARAMS("Missing param: keycode");
	}
	Dictionary event;
	event["type"] = "key";
	event["keycode"] = p_params["keycode"];
	if (p_params.has("pressed")) {
		event["pressed"] = bool(p_params["pressed"]);
	}
	return _deliver_result(event, _deliver_to_game(event, true));
}

Dictionary JustAMCPInputTools::_simulate_mouse_click(const Dictionary &p_params) {
	if (!_justamcp_game_input_bridge_active()) {
		return _justamcp_input_bridge_inactive_error();
	}
	Dictionary event;
	event["type"] = "mouse_button";
	event["button"] = p_params.has("button") ? int(p_params["button"]) : 1;
	Dictionary pos;
	pos["x"] = p_params.has("x") ? float(p_params["x"]) : 0.0f;
	pos["y"] = p_params.has("y") ? float(p_params["y"]) : 0.0f;
	event["position"] = pos;
	const bool pressed = p_params.has("pressed") ? bool(p_params["pressed"]) : true;
	const bool auto_release = p_params.has("auto_release") ? bool(p_params["auto_release"]) : true;
	if (!pressed || !auto_release) {
		event["pressed"] = pressed;
	}
	return _deliver_result(event, _deliver_to_game(event, true));
}

Dictionary JustAMCPInputTools::_simulate_mouse_move(const Dictionary &p_params) {
	if (!_justamcp_game_input_bridge_active()) {
		return _justamcp_input_bridge_inactive_error();
	}
	Dictionary event;
	event["type"] = "mouse_motion";
	Dictionary pos;
	pos["x"] = p_params.has("x") ? float(p_params["x"]) : 0.0f;
	pos["y"] = p_params.has("y") ? float(p_params["y"]) : 0.0f;
	event["position"] = pos;
	Dictionary rel;
	rel["x"] = p_params.has("relative_x") ? float(p_params["relative_x"]) : 0.0f;
	rel["y"] = p_params.has("relative_y") ? float(p_params["relative_y"]) : 0.0f;
	event["relative"] = rel;
	return _deliver_result(event, _deliver_to_game(event, false));
}

Dictionary JustAMCPInputTools::_simulate_action(const Dictionary &p_params) {
	if (!_justamcp_game_input_bridge_active()) {
		return _justamcp_input_bridge_inactive_error();
	}
	if (!p_params.has("action")) {
		return MCP_INVALID_PARAMS("Missing param: action");
	}
	Dictionary event;
	event["type"] = "action";
	event["action"] = String(p_params["action"]);
	if (p_params.has("pressed")) {
		event["pressed"] = bool(p_params["pressed"]);
	}
	return _deliver_result(event, _deliver_to_game(event, true));
}

Dictionary JustAMCPInputTools::_simulate_touch(const Dictionary &p_params) {
	if (!_justamcp_game_input_bridge_active()) {
		return _justamcp_input_bridge_inactive_error();
	}
	return MCP_ERROR(-32000, "simulate_touch is not supported yet. Use simulate_mouse_click for taps; the game treats the mouse as a touch when emulation is on.");
}

Dictionary JustAMCPInputTools::_simulate_gamepad(const Dictionary &p_params) {
	if (!_justamcp_game_input_bridge_active()) {
		return _justamcp_input_bridge_inactive_error();
	}
	Dictionary event;
	if (p_params.has("button_index") || p_params.has("button")) {
		event["type"] = "joypad_button";
		event["button_index"] = p_params.has("button_index") ? int(p_params["button_index"]) : int(p_params["button"]);
		event["pressed"] = p_params.has("pressed") ? bool(p_params["pressed"]) : true;
		event["pressure"] = p_params.has("pressure") ? float(p_params["pressure"]) : 1.0f;
	} else if (p_params.has("axis")) {
		event["type"] = "joypad_motion";
		event["axis"] = int(p_params["axis"]);
		event["axis_value"] = p_params.has("axis_value") ? float(p_params["axis_value"]) : 0.0f;
	} else {
		return MCP_INVALID_PARAMS("Missing joypad parameters (button_index or axis).");
	}
	event["device"] = p_params.has("device") ? int(p_params["device"]) : 0;
	return _deliver_result(event, _deliver_to_game(event, false));
}

Dictionary JustAMCPInputTools::_simulate_sequence(const Dictionary &p_params) {
	if (!_justamcp_game_input_bridge_active()) {
		return _justamcp_input_bridge_inactive_error();
	}
	if (!p_params.has("events") || p_params["events"].get_type() != Variant::ARRAY) {
		return MCP_INVALID_PARAMS("Missing required parameter: events (Array)");
	}
	const Array events = p_params["events"];
	if (events.is_empty()) {
		return MCP_INVALID_PARAMS("Events array is empty");
	}
	const int frame_delay = p_params.has("frame_delay") ? int(p_params["frame_delay"]) : 1;

	for (int i = 0; i < events.size(); i++) {
		if (events[i].get_type() != Variant::DICTIONARY || String(Dictionary(events[i]).get("type", "")).is_empty()) {
			return MCP_INVALID_PARAMS("Invalid event in sequence");
		}
	}
	for (int i = 0; i < events.size(); i++) {
		// Events of a sequence are single edges (press or release) as written; no automatic tap.
		const String err = _deliver_to_game(events[i], false);
		if (!err.is_empty()) {
			return MCP_ERROR(-32000, vformat("Event %d of the sequence failed: %s", i, err));
		}
		if (frame_delay > 0 && i + 1 < events.size()) {
			OS::get_singleton()->delay_usec(uint64_t(frame_delay) * 17000);
		}
	}
	Dictionary res;
	res["sent"] = true;
	res["delivered"] = true;
	res["event_count"] = events.size();
	res["frame_delay"] = frame_delay;
	return MCP_SUCCESS(res);
}

Dictionary JustAMCPInputTools::_input_record(const Dictionary &p_args) {
	return MCP_ERROR(-32000, "input_record is not available: this build does not record input. Use simulate_sequence with the events you want.");
}

Dictionary JustAMCPInputTools::_input_replay(const Dictionary &p_args) {
	return MCP_ERROR(-32000, "input_replay is not available: this build does not record input. Use simulate_sequence with the events you want.");
}

// Tools for the editor's own window (not the game): they use the module's runtime inside the editor process,
// which exists when the editor was started with --enable-mcp-game-control.
static Dictionary _editor_runtime_command(const String &p_command, const Dictionary &p_params) {
	JustAMCPRuntime *runtime = JustAMCPRuntime::get_singleton();
	if (!runtime || !runtime->is_enabled()) {
		return MCP_ERROR(-32000, "Editor window tools need the editor to run with --enable-mcp-game-control (and a window, not --headless).");
	}
	Dictionary reply = runtime->execute_command(p_command, p_params);
	if (String(reply.get("type", "")) == "error" || (reply.has("ok") && !bool(reply["ok"]))) {
		return MCP_ERROR(-32000, String(reply.get("message", reply.get("error", "The editor window refused the command."))));
	}
	if (!reply.has("ok")) {
		reply["ok"] = true;
	}
	return reply;
}

Dictionary JustAMCPInputTools::_editor_ui_screenshot(const Dictionary &p_params) {
	return _editor_runtime_command("capture_screenshot", p_params);
}

Dictionary JustAMCPInputTools::_editor_ui_click(const Dictionary &p_params) {
	Dictionary params;
	params["x"] = p_params.has("x") ? float(p_params["x"]) : 0.0f;
	params["y"] = p_params.has("y") ? float(p_params["y"]) : 0.0f;
	params["button"] = p_params.has("button") ? int(p_params["button"]) : 1;
	if (p_params.has("close_popups")) {
		params["close_popups"] = p_params["close_popups"];
	}
	if (p_params.has("window")) {
		params["window"] = p_params["window"];
	}
	return _editor_runtime_command("inject_mouse_click", params);
}

Dictionary JustAMCPInputTools::_editor_ui_key(const Dictionary &p_params) {
	if (!p_params.has("keycode")) {
		return MCP_INVALID_PARAMS("Missing param: keycode");
	}
	const int code = _keycode_from_variant(p_params["keycode"]);
	if (code < 0) {
		return MCP_INVALID_PARAMS("Unknown keycode: " + String(p_params["keycode"]));
	}
	Dictionary params;
	params["keycode"] = code;
	for (const String key : { "pressed", "window", "unicode", "shift", "ctrl", "alt" }) {
		if (p_params.has(key)) {
			params[key] = p_params[key];
		}
	}
	return _editor_runtime_command("inject_key", params);
}

Dictionary JustAMCPInputTools::_editor_ui_text(const Dictionary &p_params) {
	if (!p_params.has("text")) {
		return MCP_INVALID_PARAMS("Missing param: text");
	}
	Dictionary params;
	params["text"] = p_params["text"];
	if (p_params.has("window")) {
		params["window"] = p_params["window"];
	}
	return _editor_runtime_command("inject_text", params);
}

Dictionary JustAMCPInputTools::_editor_ui_windows(const Dictionary &p_params) {
	Dictionary params;
	if (p_params.has("visible_only")) {
		params["visible_only"] = p_params["visible_only"];
	}
	return _editor_runtime_command("list_windows", params);
}

Dictionary JustAMCPInputTools::_editor_ui_menu_open(const Dictionary &p_params) {
	if (!p_params.has("text")) {
		return MCP_INVALID_PARAMS("Missing param: text");
	}
	Dictionary params;
	params["text"] = p_params["text"];
	return _editor_runtime_command("open_menu", params);
}

Dictionary JustAMCPInputTools::_editor_ui_menu_item(const Dictionary &p_params) {
	if (!p_params.has("text") && !p_params.has("index")) {
		return MCP_INVALID_PARAMS("Missing param: text or index");
	}
	Dictionary params;
	for (const String key : { "text", "index", "open_only" }) {
		if (p_params.has(key)) {
			params[key] = p_params[key];
		}
	}
	if (p_params.has("window")) {
		params["window"] = p_params["window"];
	}
	return _editor_runtime_command("activate_menu_item", params);
}

Dictionary JustAMCPInputTools::_simulate_text(const Dictionary &p_params) {
	if (!_justamcp_game_input_bridge_active()) {
		return _justamcp_input_bridge_inactive_error();
	}
	if (!p_params.has("text")) {
		return MCP_INVALID_PARAMS("Missing param: text");
	}
	Dictionary params;
	params["text"] = p_params["text"];
	Dictionary event;
	event["type"] = "text";
	event["text"] = p_params["text"];
	return _deliver_result(event, _send_command("inject_text", params));
}
