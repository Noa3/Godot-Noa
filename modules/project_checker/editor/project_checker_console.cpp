/**************************************************************************/
/*  project_checker_console.cpp                                           */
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

#ifdef TOOLS_ENABLED

#include "project_checker.h"
#include "project_checker_context.h"

#include "core/input/input_event.h"
#include "core/io/config_file.h"

// Console readiness checks (off by default, see ProjectChecker::Options::console_checks).
//
// They are based on what is generally known about console platforms and on Godot's own documentation: consoles have a
// controller and no mouse, suspend a game at any time, have no shell and no free file system, and a game is a fixed
// program. They are NOT the requirement list of any manufacturer. Those lists are only given to licensed developers, and
// they decide. A finding here is a hint to look, never a verdict.

static bool _is_ident_char(char32_t p_c) {
	return is_ascii_alphanumeric_char(p_c) || p_c == '_';
}

// True if p_token is in the code and no name character is right before it ("KEY_" matches KEY_A but not MY_KEY_A).
static bool _has_token(const String &p_code, const String &p_token) {
	int from = 0;
	while (true) {
		const int pos = p_code.find(p_token, from);
		if (pos < 0) {
			return false;
		}
		from = pos + 1;
		if (pos == 0 || !_is_ident_char(p_code[pos - 1])) {
			return true;
		}
	}
}

static bool _has_any_token(const String &p_code, const char *const *p_tokens) {
	for (int i = 0; p_tokens[i]; i++) {
		if (_has_token(p_code, p_tokens[i])) {
			return true;
		}
	}
	return false;
}

// A quoted Windows or Unix absolute path such as "C:\games\x" or "/home/me/x".
static bool _has_absolute_path_literal(const String &p_line) {
	static const char *const unix_starts[] = { "\"/home/", "\"/Users/", "\"/mnt/", "\"/tmp/", "\"/var/", "\"/etc/", "\"/opt/", nullptr };
	for (int i = 0; unix_starts[i]; i++) {
		if (p_line.contains(unix_starts[i])) {
			return true;
		}
	}
	for (int i = 0; i + 3 < p_line.length(); i++) {
		if (p_line[i] == '"' && is_ascii_alphabet_char(p_line[i + 1]) && p_line[i + 2] == ':' && (p_line[i + 3] == '\\' || p_line[i + 3] == '/')) {
			return true;
		}
	}
	return false;
}

namespace {
struct ScriptRule {
	const char *check;
	ProjectChecker::Severity severity;
	const char *const *tokens;
	const char *title;
	const char *explanation;
};
} //namespace

static const char *const MOUSE_TOKENS[] = { "get_global_mouse_position", "get_local_mouse_position", "InputEventMouse", "InputEventMouseButton", "InputEventMouseMotion", "is_mouse_button_pressed", "warp_mouse", "MOUSE_BUTTON_LEFT", "MOUSE_BUTTON_RIGHT", "MOUSE_MODE_CAPTURED", "MOUSE_MODE_CONFINED", nullptr };
static const char *const KEY_TOKENS[] = { "is_key_pressed", "is_physical_key_pressed", "InputEventKey", "KEY_", nullptr };
static const char *const PROCESS_TOKENS[] = { "OS.execute", "OS.create_process", "OS.create_instance", "OS.shell_open", "OS.shell_show_in_file_manager", "OS.kill", nullptr };

static const ScriptRule SCRIPT_RULES[] = {
	{ "console_mouse_input", ProjectChecker::SEVERITY_INFO, MOUSE_TOKENS,
			"This script reads the mouse",
			"Consoles have a controller and usually no mouse. If this is the only way to do something (aim, click, drag, hover), the game needs a controller path for it. To try it on the PC, run the game with the console simulator (--console-profile=home_like), which drops mouse and keyboard input." },
	{ "console_keyboard_input", ProjectChecker::SEVERITY_INFO, KEY_TOKENS,
			"This script reads the keyboard",
			"Consoles have a controller and usually no keyboard. Keys used for gameplay or menus need a controller button as well. Prefer input actions (Project Settings > Input Map) with a controller event over reading keys directly. Debug keys are fine if they are removed from console builds." },
	{ "console_os_process", ProjectChecker::SEVERITY_WARNING, PROCESS_TOKENS,
			"This script starts programs or opens the system's file manager or browser",
			"A console has no shell, no other programs to start and no file manager. These calls fail there. Remove them from console builds (for example behind OS.has_feature(\"pc\")) and use the platform's own functions for links and stores." },
};

void ProjectChecker::_check_console(Context &p_ctx) {
	const String category = TTR("Console");

	Vector<String> script_paths;
	for (const KeyValue<String, String> &kv : p_ctx.scripts) {
		if (!kv.key.begins_with("res://addons/")) {
			script_paths.push_back(kv.key);
		}
	}
	script_paths.sort();

	bool any_suspend = false;
	bool any_controller_loss = false;
	bool any_safe_area = false;
	bool any_permission = false;
	String first_online_script;
	int first_online_line = -1;
	static const char *const SUSPEND_TOKENS[] = { "NOTIFICATION_APPLICATION_PAUSED", "NOTIFICATION_APPLICATION_FOCUS_OUT", "NOTIFICATION_WM_WINDOW_FOCUS_OUT", "PlatformServices", "SaveSystem", "autosave_requested", nullptr };
	static const char *const LOSS_TOKENS[] = { "joy_connection_changed", "controller_lost", "PlatformServices", nullptr };
	static const char *const SAFE_TOKENS[] = { "get_safe_area", "get_display_safe_area", "safe_area", "SafeArea", nullptr };
	static const char *const ONLINE_TOKENS[] = { "HTTPRequest", "HTTPClient", "WebSocketPeer", "ENetMultiplayerPeer", "WebRTCPeerConnection", "StreamPeerTCP", "TCPServer", "PacketPeerUDP", "UDPServer", nullptr };

	for (const String &path : script_paths) {
		const Vector<String> lines = p_ctx.scripts[path].split("\n");
		Vector<String> code;
		code.resize(lines.size());
		for (int i = 0; i < lines.size(); i++) {
			code.write[i] = ProjectCheckerUtil::strip_gdscript_line(lines[i], true);
		}

		for (const ScriptRule &rule : SCRIPT_RULES) {
			if (!p_ctx.enabled(rule.check)) {
				continue;
			}
			for (int i = 0; i < code.size(); i++) {
				if (_has_any_token(code[i], rule.tokens)) {
					p_ctx.report(rule.check, rule.severity, category, path, i + 1, TTR(rule.title), TTR(rule.explanation));
					break;
				}
			}
		}

		if (p_ctx.enabled("console_quit_item")) {
			for (int i = 0; i < code.size(); i++) {
				if (!code[i].contains(".quit(")) {
					continue;
				}
				bool guarded = false;
				for (int j = MAX(0, i - 4); j <= i; j++) {
					if (code[j].contains("has_feature") || code[j].contains("OS.get_name")) {
						guarded = true;
					}
				}
				if (!guarded) {
					p_ctx.report("console_quit_item", SEVERITY_INFO, category, path, i + 1,
							TTR("This script ends the game"),
							TTR("Many console platforms do not want a \"Quit\" entry in a game's menu, because the system's home menu closes the game. Check the rules of your platform. If the game has a quit button, hide it on console builds (for example behind OS.has_feature(\"pc\"))."));
					break;
				}
			}
		}

		if (p_ctx.enabled("console_absolute_path") || p_ctx.enabled("console_write_res")) {
			for (int i = 0; i < lines.size(); i++) {
				const String plain = ProjectCheckerUtil::strip_gdscript_line(lines[i], false);
				if (p_ctx.enabled("console_absolute_path") && _has_absolute_path_literal(plain)) {
					p_ctx.report("console_absolute_path", SEVERITY_WARNING, category, path, i + 1,
							TTR("A file path of a PC is written into the script"),
							TTR("A console has its own file system layout and no folders such as /home or C:\\. Use res:// for files of the game and user:// for saves and settings."));
					break;
				}
			}
			for (int i = 0; i < lines.size(); i++) {
				const String plain = ProjectCheckerUtil::strip_gdscript_line(lines[i], false);
				if (p_ctx.enabled("console_write_res") && plain.contains("FileAccess.open(\"res://") && (plain.contains("FileAccess.WRITE") || plain.contains("FileAccess.READ_WRITE") || plain.contains("FileAccess.WRITE_READ"))) {
					p_ctx.report("console_write_res", SEVERITY_WARNING, category, path, i + 1,
							TTR("The script writes into res://"),
							TTR("The game's own files are read-only in an exported game on every platform, and on a console they are on read-only storage. Save to user://. Console platforms also limit the size and number of save files; PlatformServices.get_save_limits() tells the limits of the platform."));
					break;
				}
			}
		}

		for (int i = 0; i < code.size(); i++) {
			if (!any_suspend && _has_any_token(code[i], SUSPEND_TOKENS)) {
				any_suspend = true;
			}
			if (!any_controller_loss && _has_any_token(code[i], LOSS_TOKENS)) {
				any_controller_loss = true;
			}
			if (!any_safe_area && _has_any_token(code[i], SAFE_TOKENS)) {
				any_safe_area = true;
			}
			if (!any_permission && (code[i].contains("check_permission") || code[i].contains("online_play"))) {
				any_permission = true;
			}
			if (first_online_script.is_empty() && _has_any_token(code[i], ONLINE_TOKENS)) {
				first_online_script = path;
				first_online_line = i + 1;
			}
		}
	}

	// Things about the whole project. Only when GDScript was read; a project with C# code is judged by its scripts only for the rules above.
	bool has_csharp = false;
	Vector<String> gdextensions;
	Vector<String> text_scenes;
	for (const String &path : p_ctx.files) {
		const String ext = path.get_extension().to_lower();
		if (ext == "cs" || ext == "csproj" || ext == "sln") {
			has_csharp = true;
		} else if (ext == "gdextension") {
			gdextensions.push_back(path);
		} else if (ext == "tscn" && !path.begins_with("res://addons/")) {
			text_scenes.push_back(path);
		}
	}
	gdextensions.sort();
	text_scenes.sort();

	if (!script_paths.is_empty() && !has_csharp) {
		if (!any_suspend && p_ctx.enabled("console_no_suspend_handling")) {
			p_ctx.report("console_no_suspend_handling", SEVERITY_INFO, category, "res://project.godot", -1,
					TTR("Nothing in the scripts reacts to the game being suspended"),
					TTR("A console suspends a game at any moment (home button, sleep, another user). The game should save and pause then. Use PlatformServices.suspending and PlatformServices.resumed, or NOTIFICATION_APPLICATION_PAUSED, and SaveSystem for the save. Test it with the console simulator (F9 suspends and resumes)."));
		}
		if (!any_controller_loss && p_ctx.enabled("console_no_controller_loss")) {
			p_ctx.report("console_no_controller_loss", SEVERITY_INFO, category, "res://project.godot", -1,
					TTR("Nothing in the scripts reacts to a controller being disconnected"),
					TTR("Consoles expect the game to pause and ask for the controller when the player's controller disconnects (empty battery, another user takes it). Use PlatformServices.controller_lost and controller_restored, or Input.joy_connection_changed. Test it with the console simulator (F11 unplugs the controller)."));
		}
		if (!any_safe_area && p_ctx.enabled("console_no_safe_area")) {
			p_ctx.report("console_no_safe_area", SEVERITY_INFO, category, "res://project.godot", -1,
					TTR("Nothing in the scripts uses a safe area"),
					TTR("On televisions the picture's edges can be cut off. Keep HUD and text inside PlatformServices.get_safe_area() (or DisplayServer.get_display_safe_area()). If the game has no HUD near the screen edges, ignore this note. The console simulator draws the safe area."));
		}
		if (!first_online_script.is_empty() && !any_permission && p_ctx.enabled("console_online_permission")) {
			p_ctx.report("console_online_permission", SEVERITY_INFO, category, first_online_script, first_online_line,
					TTR("Online features without a permission check"),
					TTR("Console platforms let a user or a parent switch off online play, chat and user content. Ask PlatformServices.check_permission(\"online_play\") (and \"chat\", \"user_content\") before the game goes online, and handle a denied answer without an error. The console simulator can deny permissions to test it."));
		}
	}

	if (p_ctx.enabled("console_text_input")) {
		for (const String &path : text_scenes) {
			const Vector<String> lines = p_ctx.read_text(path).split("\n");
			for (int i = 0; i < lines.size(); i++) {
				if (lines[i].begins_with("[node ") && (lines[i].contains("type=\"LineEdit\"") || lines[i].contains("type=\"TextEdit\"") || lines[i].contains("type=\"CodeEdit\""))) {
					p_ctx.report("console_text_input", SEVERITY_INFO, category, path, i + 1,
							TTR("This scene has a text field"),
							TTR("Without a keyboard the player types with the platform's on-screen keyboard, which the game has to ask for. Use PlatformServices.request_text_input() and listen to text_input_finished. If the text field is only for PC builds, ignore this note."));
					break;
				}
			}
		}
	}

	if (p_ctx.enabled("console_gdextension")) {
		for (const String &path : gdextensions) {
			p_ctx.report("console_gdextension", SEVERITY_WARNING, category, path, -1,
					TTR("A GDExtension is loaded from a library file"),
					TTR("Consoles usually cannot load libraries from files while the game runs. The extension has to be built into the console version of the game, which only its author or the port provider can do. Check this before the game depends on it."));
		}
	}

	if (has_csharp && p_ctx.enabled("console_csharp")) {
		p_ctx.report("console_csharp", SEVERITY_INFO, category, "res://project.godot", -1,
				TTR("The project uses C#"),
				TTR("Whether C# (.NET) runs on a console depends on the port you use. Ask the provider of your console port before building the game on it. The scripts checks above only read GDScript."));
	}

	// Project settings.
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (cf->load(p_ctx.disk("res://project.godot")) != OK) {
		return;
	}

	if (p_ctx.enabled("console_action_without_pad") && cf->has_section("input")) {
		Vector<String> actions = cf->get_section_keys("input");
		actions.sort();
		for (const String &action : actions) {
			if (action.begins_with("ui_")) {
				continue;
			}
			const Dictionary d = cf->get_value("input", action, Dictionary());
			const Array events = d.get("events", Array());
			if (events.is_empty()) {
				continue;
			}
			bool has_pad = false;
			for (int i = 0; i < events.size(); i++) {
				if (Object::cast_to<InputEventJoypadButton>(events[i]) || Object::cast_to<InputEventJoypadMotion>(events[i])) {
					has_pad = true;
				}
			}
			if (!has_pad) {
				p_ctx.report("console_action_without_pad", SEVERITY_WARNING, category, "res://project.godot", -1,
						vformat(TTR("The input action \"%s\" has no controller button"), action),
						TTR("This action can only be triggered with a keyboard or mouse, so nobody can do it on a console. Add a controller button or stick direction to it under Project Settings > Input Map."));
			}
		}
	}

	const String stretch = cf->get_value("display", "window/stretch/mode", "disabled");
	if (stretch == "disabled" && p_ctx.enabled("console_window_stretch") && (!script_paths.is_empty() || !text_scenes.is_empty())) {
		p_ctx.report("console_window_stretch", SEVERITY_INFO, category, "res://project.godot", -1,
				TTR("The window stretch mode is off"),
				TTR("A console shows the game at a fixed output resolution (often changing between handheld and docked modes) that is not the size you designed for. With the stretch mode off the picture does not adapt. Set Project Settings > Display > Window > Stretch > Mode to canvas_items or viewport and the aspect to keep or expand. The console simulator switches between fixed resolutions (F6)."));
	}
}

#endif // TOOLS_ENABLED
