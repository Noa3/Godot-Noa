/**************************************************************************/
/*  justamcp_render_snapshot.cpp                                          */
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


#include "justamcp_render_snapshot.h"

#include "../justamcp_mcp_tool_macros.h"
#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_uid.h"
#include "core/os/os.h"
#include "core/os/thread.h"

static const int SNAPSHOT_DEFAULT_FRAME = 10;
static const int SNAPSHOT_MAX_FRAME = 36000;
static const int SNAPSHOT_MAX_LOG = 262144;
static const int SNAPSHOT_MAX_ISSUES = 100;
static const int SNAPSHOT_MAX_INLINE_PNG = 3 * 1024 * 1024;

String justamcp_snapshot_check_project_path(const String &p_path, const String &p_extensions) {
	const String path = p_path.strip_edges();
	if (!path.begins_with("res://")) {
		return "Path must start with res:// (only files of the opened project can be run): " + p_path;
	}
	if (path.contains("..") || path.contains("\\") || path.contains("\n") || path.contains("\r")) {
		return "Path must not contain '..', backslashes or line breaks: " + p_path;
	}
	const String ext = path.get_extension().to_lower();
	for (const String &allowed : p_extensions.split(",")) {
		if (ext == allowed.strip_edges()) {
			return String();
		}
	}
	return "Unsupported file type '." + ext + "', expected one of: " + p_extensions;
}

String justamcp_snapshot_check_renderer(const String &p_method, const String &p_driver) {
	if (!p_method.is_empty()) {
		const Vector<String> methods = String("forward_plus,mobile,gl_compatibility").split(",");
		if (!methods.has(p_method)) {
			return "renderer must be one of forward_plus, mobile, gl_compatibility (got '" + p_method + "').";
		}
	}
	if (!p_driver.is_empty()) {
		const Vector<String> drivers = String("vulkan,d3d12,metal,opengl3,opengl3_es,opengl3_angle").split(",");
		if (!drivers.has(p_driver)) {
			return "driver must be one of vulkan, d3d12, metal, opengl3, opengl3_es, opengl3_angle (got '" + p_driver + "').";
		}
	}
	return String();
}

int justamcp_snapshot_target_frame(const Dictionary &p_params, int p_fps) {
	int frame = SNAPSHOT_DEFAULT_FRAME;
	if (p_params.has("frame")) {
		frame = int(p_params["frame"]);
	} else if (p_params.has("time_sec")) {
		frame = int(Math::ceil(double(p_params["time_sec"]) * MAX(1, p_fps)));
	}
	return CLAMP(frame, 1, SNAPSHOT_MAX_FRAME);
}

bool justamcp_snapshot_script_is_main_loop(const String &p_source) {
	for (const String &raw : p_source.split("\n")) {
		String line = raw.strip_edges();
		if (line.is_empty() || line.begins_with("#") || line.begins_with("@") || line.begins_with("class_name")) {
			continue;
		}
		if (!line.begins_with("extends ")) {
			return false;
		}
		String base = line.substr(8).strip_edges();
		const int comment = base.find("#");
		if (comment >= 0) {
			base = base.substr(0, comment).strip_edges();
		}
		return base == "SceneTree" || base == "MainLoop";
	}
	return false;
}

static String _strip_ansi(const String &p_text) {
	if (!p_text.contains("\x1b")) {
		return p_text;
	}
	String out;
	const int n = p_text.length();
	int i = 0;
	while (i < n) {
		if (p_text[i] == 0x1b && i + 1 < n && p_text[i + 1] == '[') {
			i += 2;
			while (i < n && !((p_text[i] >= 'A' && p_text[i] <= 'Z') || (p_text[i] >= 'a' && p_text[i] <= 'z'))) {
				i++;
			}
			i++;
			continue;
		}
		out += p_text[i];
		i++;
	}
	return out;
}

static void _parse_at_line(const String &p_text, Dictionary &r_issue) {
	// "func (res://main.gd:12)" or "(res://main.gd:12)"
	const int open = p_text.rfind("(");
	const int close = p_text.rfind(")");
	if (open < 0 || close < open) {
		return;
	}
	const String where = p_text.substr(open + 1, close - open - 1);
	const int colon = where.rfind(":");
	if (colon > 0 && where.substr(colon + 1).is_valid_int()) {
		r_issue["file"] = where.substr(0, colon);
		r_issue["line"] = where.substr(colon + 1).to_int();
	} else {
		r_issue["file"] = where;
	}
	r_issue["function"] = p_text.substr(0, open).strip_edges();
}

Array justamcp_snapshot_parse_log(const String &p_log) {
	static const char *prefixes[] = { "USER SCRIPT ERROR:", "USER ERROR:", "USER WARNING:", "SCRIPT ERROR:", "SCRIPT WARNING:", "SHADER ERROR:", "ERROR:", "WARNING:" };
	Array issues;
	Dictionary current;
	auto flush = [&]() {
		if (current.is_empty()) {
			return;
		}
		for (int i = 0; i < issues.size(); i++) {
			Dictionary other = issues[i];
			if (other["message"] == current["message"] && String(other.get("file", "")) == String(current.get("file", "")) && int(other.get("line", 0)) == int(current.get("line", 0))) {
				other["count"] = int(other["count"]) + 1;
				current.clear();
				return;
			}
		}
		if (issues.size() < SNAPSHOT_MAX_ISSUES) {
			current["count"] = 1;
			issues.push_back(current.duplicate());
		}
		current.clear();
	};
	for (const String &raw : _strip_ansi(p_log).split("\n")) {
		const String line = raw.strip_edges(false, true).replace("\r", "");
		const String trimmed = line.strip_edges();
		bool started = false;
		for (const char *prefix : prefixes) {
			if (line.begins_with(prefix)) {
				flush();
				const String kind = String(prefix).trim_suffix(":");
				current["kind"] = kind;
				current["severity"] = kind.contains("WARNING") ? "warning" : "error";
				current["message"] = line.substr(String(prefix).length()).strip_edges();
				started = true;
				break;
			}
		}
		if (started || current.is_empty()) {
			continue;
		}
		if (trimmed.begins_with("at:")) {
			_parse_at_line(trimmed.substr(3).strip_edges(), current);
			flush();
		} else if (!trimmed.is_empty() && (line.begins_with(" ") || line.begins_with("\t"))) {
			// Detail line of the same message.
			current["details"] = (String(current.get("details", "")) + (current.has("details") ? "\n" : "") + trimmed);
		} else {
			flush();
		}
	}
	flush();
	return issues;
}

String justamcp_snapshot_runner_source() {
	return R"GDS(extends SceneTree
# Generated by the MCP tool render_snapshot. Sets the scene up, waits until the renderer has compiled shaders and
# pipelines for several frames in a row, saves the viewport as PNG and quits.

var _cfg: Dictionary = {}
var _frame := 0
var _ready_streak := 0
var _done := false
var _node: Node


func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--justamcp-config="):
			var parsed = JSON.parse_string(FileAccess.get_file_as_string(a.substr(18)))
			if parsed is Dictionary:
				_cfg = parsed
	if _cfg.is_empty():
		_finish(false, "render_snapshot runner: configuration missing.")
		return
	if DisplayServer.get_name() == "headless":
		_finish(false, "No display or GPU available for rendering: the engine started with the headless display driver, which draws nothing.")
		return
	var scene_path := String(_cfg.get("scene", ""))
	if not scene_path.is_empty():
		var packed = load(scene_path)
		if not (packed is PackedScene):
			_finish(false, "Could not load scene " + scene_path + " (see the errors in the log).")
			return
		_node = packed.instantiate()
	else:
		var script_path := String(_cfg.get("script", ""))
		var s = load(script_path)
		if s == null or not (s is Script) or not s.can_instantiate():
			_finish(false, "Could not load script " + script_path + " (see the errors in the log).")
			return
		var inst = s.new()
		if not (inst is Node):
			_finish(false, "The script must extend Node (a script that extends SceneTree or MainLoop runs as the main loop instead).")
			return
		_node = inst
	root.add_child(_node)
	_apply_camera()


func _apply_camera() -> void:
	var cam = _cfg.get("camera", null)
	if not (cam is Dictionary):
		return
	var pos = cam.get("position", null)
	if pos is Array and pos.size() == 3:
		var c := Camera3D.new()
		root.add_child(c)
		var p := Vector3(pos[0], pos[1], pos[2])
		var look = cam.get("look_at", [0, 0, 0])
		var t := Vector3.ZERO
		if look is Array and look.size() == 3:
			t = Vector3(look[0], look[1], look[2])
		if p.is_equal_approx(t):
			c.position = p
		else:
			c.look_at_from_position(p, t, Vector3.UP)
		if cam.has("fov"):
			c.fov = float(cam["fov"])
		c.make_current()
	elif pos is Array and pos.size() == 2:
		var c2 := Camera2D.new()
		root.add_child(c2)
		c2.position = Vector2(pos[0], pos[1])
		if cam.has("zoom"):
			c2.zoom = Vector2.ONE * float(cam["zoom"])
		c2.make_current()


func _process(_delta: float) -> bool:
	if _done or _cfg.is_empty():
		return false
	_frame += 1
	var target := int(_cfg.get("frame", 10))
	if _frame < target:
		return false
	if RenderingServer.get_rendering_not_ready_reasons() == 0:
		_ready_streak += 1
	else:
		_ready_streak = 0
	var needed := int(_cfg.get("ready_frames", 5))
	var limit := int(_cfg.get("max_wait_frames", 600))
	if _ready_streak >= needed or _frame - target >= limit:
		_done = true
		_capture(_ready_streak >= needed)
	return false


func _capture(p_shaders_ready: bool) -> void:
	await RenderingServer.frame_post_draw
	var img := root.get_texture().get_image()
	if img == null or img.is_empty():
		_finish(false, "The viewport returned no image (is a display and GPU available? The headless mode draws nothing).")
		return
	var err := img.save_png(String(_cfg.get("output", "")))
	if err != OK:
		_finish(false, "Could not save the PNG (error %d)." % err)
		return
	_finish(true, "", {
		"shaders_ready": p_shaders_ready,
		"waited_frames": _frame - int(_cfg.get("frame", 10)),
		"width": img.get_width(),
		"height": img.get_height(),
	})


func _finish(p_ok: bool, p_error: String, p_extra: Dictionary = {}) -> void:
	_done = true
	var res := {
		"ok": p_ok,
		"error": p_error,
		"frames": _frame,
		"rendering_method": RenderingServer.get_current_rendering_method(),
		"rendering_driver": RenderingServer.get_current_rendering_driver_name(),
		"adapter": RenderingServer.get_video_adapter_name(),
	}
	res.merge(p_extra)
	var f := FileAccess.open(String(_cfg.get("result", "")), FileAccess.WRITE)
	if f:
		f.store_string(JSON.stringify(res))
	quit(0 if p_ok else 1)
)GDS";
}

static void _drain_pipe(const Ref<FileAccess> &p_pipe, String &r_output) {
	if (p_pipe.is_null() || !p_pipe->is_open()) {
		return;
	}
	while (true) {
		const uint64_t available = p_pipe->get_length();
		if (available == 0) {
			break;
		}
		Vector<uint8_t> buf;
		buf.resize(int(MIN(available, (uint64_t)4096)));
		const uint64_t got = p_pipe->get_buffer(buf.ptrw(), buf.size());
		if (got == 0 || got > (uint64_t)buf.size()) {
			break;
		}
		if (r_output.length() < SNAPSHOT_MAX_LOG) {
			r_output += String::utf8((const char *)buf.ptr(), (int)got);
		}
	}
}

static void _write_text(const String &p_path, const String &p_text) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string(p_text);
	}
}

static Dictionary _read_json(const String &p_path) {
	if (!FileAccess::exists(p_path)) {
		return Dictionary();
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(FileAccess::get_file_as_string(p_path)) != OK) {
		return Dictionary();
	}
	return json->get_data();
}

static Dictionary _fail(const String &p_error) {
	Dictionary err;
	err["ok"] = false;
	err["error"] = p_error;
	return err;
}

Dictionary justamcp_render_snapshot(const Dictionary &p_params) {
	if (Thread::is_main_thread()) {
		return _fail("render_snapshot refuses to block the main thread.");
	}
	String scene = String(p_params.get("scene", "")).strip_edges();
	String script = String(p_params.get("script", "")).strip_edges();
	bool from_project_settings = false;
	if (scene.is_empty() && script.is_empty()) {
		// Nothing given: run what the project runs, the main scene or else the main script.
		String main_scene = String(GLOBAL_GET("application/run/main_scene"));
		if (main_scene.begins_with("uid://")) {
			const ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(main_scene);
			main_scene = ResourceUID::get_singleton()->has_id(uid) ? ResourceUID::get_singleton()->get_id_path(uid) : String();
		}
		if (!main_scene.is_empty()) {
			scene = main_scene;
		} else {
			script = String(GLOBAL_GET("application/run/main_script"));
		}
		from_project_settings = true;
		if (scene.is_empty() && script.is_empty()) {
			return MCP_INVALID_PARAMS("Give 'script' (res://….gd) or 'scene' (res://….tscn), or set application/run/main_scene or application/run/main_script in the project.");
		}
	} else if (!scene.is_empty() && !script.is_empty()) {
		return MCP_INVALID_PARAMS("Give only one of 'script' (res://….gd) or 'scene' (res://….tscn).");
	}
	String check = scene.is_empty() ? justamcp_snapshot_check_project_path(script, "gd") : justamcp_snapshot_check_project_path(scene, "tscn,scn");
	if (!check.is_empty()) {
		return MCP_INVALID_PARAMS(check);
	}
	const String main_file = scene.is_empty() ? script : scene;
	if (!FileAccess::exists(main_file)) {
		return MCP_NOT_FOUND(main_file);
	}
	const String method = String(p_params.get("renderer", "")).strip_edges();
	const String driver = String(p_params.get("driver", "")).strip_edges();
	check = justamcp_snapshot_check_renderer(method, driver);
	if (!check.is_empty()) {
		return MCP_INVALID_PARAMS(check);
	}
	const int width = CLAMP(int(p_params.get("width", 1280)), 16, 4096);
	const int height = CLAMP(int(p_params.get("height", 720)), 16, 4096);
	const int fps = CLAMP(int(p_params.get("fps", 30)), 1, 240);
	const int frame = justamcp_snapshot_target_frame(p_params, fps);
	const int timeout_ms = CLAMP(int(p_params.get("timeout_ms", 60000)), 1000, 600000);

	ProjectSettings *ps = ProjectSettings::get_singleton();
	const String dir = "user://justamcp_snapshots";
	DirAccess::make_dir_recursive_absolute(ps->globalize_path(dir));
	const String id = itos(OS::get_singleton()->get_ticks_msec()) + "_" + itos(OS::get_singleton()->get_process_id());
	String output = String(p_params.get("output", "")).strip_edges();
	if (output.is_empty()) {
		output = dir + "/snapshot_" + id + ".png";
	} else if (!(output.begins_with("res://") || output.begins_with("user://")) || output.contains("..") || output.get_extension().to_lower() != "png") {
		return MCP_INVALID_PARAMS("output must be a res:// or user:// path ending in .png.");
	}
	const String runner_path = dir + "/runner_" + id + ".gd";
	const String config_path = dir + "/config_" + id + ".json";
	const String result_path = dir + "/result_" + id + ".json";

	// A script that extends SceneTree/MainLoop is itself the main loop: it runs with --script and --still.
	const bool main_loop_script = scene.is_empty() && justamcp_snapshot_script_is_main_loop(FileAccess::get_file_as_string(script));

	List<String> args;
	args.push_back("--path");
	args.push_back(ps->globalize_path("res://").trim_suffix("/"));
	args.push_back("--resolution");
	args.push_back(itos(width) + "x" + itos(height));
	args.push_back("--fixed-fps");
	args.push_back(itos(fps));
	args.push_back("--disable-vsync");
	if (!method.is_empty()) {
		args.push_back("--rendering-method");
		args.push_back(method);
	}
	if (!driver.is_empty()) {
		args.push_back("--rendering-driver");
		args.push_back(driver);
	}
	if (main_loop_script) {
		// --still renders until the renderer reports nothing pending, keeps the last frame and writes the PNG.
		args.push_back("--still");
		args.push_back(ps->globalize_path(output));
		args.push_back("--quit-after");
		args.push_back(itos(frame));
		args.push_back("--script");
		args.push_back(script);
	} else {
		Dictionary cfg;
		cfg["scene"] = scene;
		cfg["script"] = script;
		cfg["frame"] = frame;
		cfg["output"] = output;
		cfg["result"] = result_path;
		cfg["ready_frames"] = CLAMP(int(p_params.get("ready_frames", 5)), 1, 120);
		cfg["max_wait_frames"] = CLAMP(int(p_params.get("max_wait_frames", 600)), 0, 6000);
		if (p_params.has("camera") && p_params["camera"].get_type() == Variant::DICTIONARY) {
			cfg["camera"] = p_params["camera"];
		}
		_write_text(runner_path, justamcp_snapshot_runner_source());
		_write_text(config_path, JSON::stringify(cfg));
		// Safety net in case the runner never finishes.
		args.push_back("--quit-after");
		args.push_back(itos(frame + 6000 + 100));
		args.push_back("--script");
		args.push_back(runner_path);
		args.push_back("--");
		args.push_back("--justamcp-config=" + config_path);
	}

	const uint64_t started = OS::get_singleton()->get_ticks_msec();
	const Dictionary launched = OS::get_singleton()->execute_with_pipe(OS::get_singleton()->get_executable_path(), args);
	const ProcessID pid = launched.get("pid", (int64_t)0);
	if (pid == 0) {
		return _fail("Could not start the engine process.");
	}
	Ref<FileAccess> out_pipe = launched.get("stdio", Variant());
	Ref<FileAccess> err_pipe = launched.get("stderr", Variant());
	String log;
	bool timed_out = false;
	while (OS::get_singleton()->is_process_running(pid)) {
		_drain_pipe(out_pipe, log);
		_drain_pipe(err_pipe, log);
		if (int(OS::get_singleton()->get_ticks_msec() - started) >= timeout_ms) {
			timed_out = true;
			OS::get_singleton()->kill(pid);
			break;
		}
		OS::get_singleton()->delay_usec(30000);
	}
	_drain_pipe(out_pipe, log);
	_drain_pipe(err_pipe, log);
	const int exit_code = timed_out ? -1 : OS::get_singleton()->get_process_exit_code(pid);

	const Dictionary result = _read_json(result_path);
	DirAccess::remove_absolute(ps->globalize_path(runner_path));
	DirAccess::remove_absolute(ps->globalize_path(config_path));
	DirAccess::remove_absolute(ps->globalize_path(result_path));

	log = _strip_ansi(log);
	const Array issues = justamcp_snapshot_parse_log(log);
	Array errors;
	Array warnings;
	for (int i = 0; i < issues.size(); i++) {
		Dictionary issue = issues[i];
		(String(issue["severity"]) == "warning" ? warnings : errors).push_back(issue);
	}

	Dictionary res;
	res["scene"] = scene;
	res["script"] = script;
	res["frame"] = frame;
	res["width"] = width;
	res["height"] = height;
	res["exit_code"] = exit_code;
	res["timed_out"] = timed_out;
	res["duration_ms"] = int64_t(OS::get_singleton()->get_ticks_msec() - started);
	res["mode"] = main_loop_script ? "main_loop_script" : "runner";
	res["from_project_settings"] = from_project_settings;
	res["errors"] = errors;
	res["warnings"] = warnings;
	res["error_count"] = errors.size();
	res["warning_count"] = warnings.size();
	for (const KeyValue<Variant, Variant> &kv : result) {
		if (String(kv.key) != "ok" && String(kv.key) != "error") {
			res[kv.key] = kv.value;
		}
	}
	if (main_loop_script) {
		// The engine waits for the renderer itself and warns when it gave up.
		res["shaders_ready"] = !log.contains("still reported pending shaders");
	}
	const bool created = FileAccess::exists(output) && (main_loop_script || bool(result.get("ok", false)));
	res["image_created"] = created;
	String failure;
	if (created) {
		const String absolute = ps->globalize_path(output);
		res["path"] = absolute;
		const Vector<uint8_t> png = FileAccess::get_file_as_bytes(output);
		res["size_bytes"] = png.size();
		if (!bool(p_params.get("as_file", false)) && png.size() <= SNAPSHOT_MAX_INLINE_PNG) {
			res["png_base64"] = CryptoCore::b64_encode_str(png.ptr(), png.size());
		}
	} else if (timed_out) {
		failure = "No picture within " + itos(timeout_ms) + " ms (timeout). Raise timeout_ms or lower frame/time_sec.";
	} else if (!result.is_empty() && !String(result.get("error", "")).is_empty()) {
		failure = String(result["error"]);
	} else if (log.contains("has no image yet") || log.contains("Unable to create DisplayServer") || log.contains("Can't create the window") || log.contains("Failed to create") || log.contains("No suitable GPU")) {
		failure = "No display or GPU available for rendering in this environment (the headless mode draws nothing).";
	} else if (errors.size() > 0) {
		failure = "The process ended without a picture; the first error was: " + String(Dictionary(errors[0]).get("message", ""));
	} else {
		failure = "The process ended without a picture (exit code " + itos(exit_code) + ").";
	}
	if (!created) {
		for (int i = 0; i < errors.size() && i < 3; i++) {
			const Dictionary issue = errors[i];
			failure += "\n  " + String(issue.get("file", "")) + ":" + itos(int(issue.get("line", 0))) + " " + String(issue.get("message", ""));
		}
		res["log_tail"] = log.substr(MAX(0, log.length() - 3000));
		return MCP_ERROR_DATA(-32000, failure, res);
	}
	if (bool(p_params.get("include_log", false))) {
		res["log_tail"] = log.substr(MAX(0, log.length() - 3000));
	}
	return MCP_SUCCESS(res);
}
