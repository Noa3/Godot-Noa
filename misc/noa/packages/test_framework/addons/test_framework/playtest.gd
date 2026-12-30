class_name Playtest
extends Node
## Scripted play test for a running game: press keys and buttons, wait frames, look at named nodes as data,
## take pictures, compare them with stored baselines. Works in a window and without one.
##
## Usage from a test (TestCase) or from playtest_cli.gd:
##
##   var p := Playtest.new()
##   add_child(p)
##   p.seed_random(1)
##   await p.step(30)
##   p.action("jump")
##   await p.wait_until(func(): return p.find("Player").global_position.y > 2.0, 120)
##   await p.screenshot("jump")                       # PNG plus a JSON file with the node dump
##   p.check_screenshot("jump", "res://tests/baselines/jump.png")
##
## Every check is recorded; nothing stops at the first failure. Without a display (--headless) there is no
## picture: screenshots are skipped with a note and do not count as a failure.
##
## A watchdog thread watches the frame counter. When no frame is drawn for stall_seconds (a covered window that
## the desktop suspended, a hung driver) it prints "PLAYTEST HANG" and kills the process, so a script never
## waits forever. Nothing in this file is part of an exported game unless the project includes the addon.

signal finished(ok: bool)

## Folder for pictures, dumps and result.json.
var out_dir := "user://playtest"
## Seconds without a new frame before the watchdog kills the process. 0 turns it off.
var stall_seconds := 30.0
## Seconds for the whole run before the run is ended with a failure. 0 turns it off.
var timeout_seconds := 300.0
## When true, check_screenshot writes a missing or different baseline instead of failing.
var update_baselines := false
## Nodes below this one are dumped. Empty: the current scene, or the root when there is none.
var dump_root: Node = null

var failures := PackedStringArray()
var checks := 0
var pictures := PackedStringArray()

var _frames := 0
var _start_msec := 0
var _watch_thread: Thread
var _watch_stop := false
var _errors := PackedStringArray()
var _error_mutex := Mutex.new()
var _logger: Logger = null


class _ErrorLogger:
	extends Logger
	var owner_ref: WeakRef

	func _log_error(function: String, file: String, line: int, code: String, rationale: String, _editor_notify: bool, error_type: int, _backtraces: Array[ScriptBacktrace]) -> void:
		var p: Playtest = owner_ref.get_ref()
		if p == null:
			return
		var kind := "ERROR"
		match error_type:
			Logger.ERROR_TYPE_WARNING:
				return
			Logger.ERROR_TYPE_SCRIPT:
				kind = "SCRIPT ERROR"
			Logger.ERROR_TYPE_SHADER:
				kind = "SHADER ERROR"
		p._add_engine_error("%s: %s (%s:%d in %s)" % [kind, rationale if not rationale.is_empty() else code, file, line, function])


func _enter_tree() -> void:
	_start_msec = Time.get_ticks_msec()
	_logger = _ErrorLogger.new()
	_logger.owner_ref = weakref(self)
	OS.add_logger(_logger)
	if stall_seconds > 0.0:
		_watch_thread = Thread.new()
		_watch_thread.start(_watch)


func _exit_tree() -> void:
	_watch_stop = true
	if _watch_thread != null and _watch_thread.is_started():
		_watch_thread.wait_to_finish()
	if _logger != null:
		OS.remove_logger(_logger)
		_logger = null


func _process(_delta: float) -> void:
	_frames += 1
	if timeout_seconds > 0.0 and not _timed_out and (Time.get_ticks_msec() - _start_msec) / 1000.0 > timeout_seconds:
		_timed_out = true
		fail("PLAYTEST TIMEOUT after %.0f s" % timeout_seconds)
		finished.emit(false)


var _timed_out := false


func _add_engine_error(text: String) -> void:
	_error_mutex.lock()
	_errors.append(text)
	_error_mutex.unlock()


func _watch() -> void:
	var last_frames := -1
	var last_change := Time.get_ticks_msec()
	while not _watch_stop:
		OS.delay_msec(200)
		var f := _frames
		var now := Time.get_ticks_msec()
		if f != last_frames:
			last_frames = f
			last_change = now
		elif (now - last_change) / 1000.0 > stall_seconds:
			printerr("PLAYTEST HANG: no frame for %.0f s (frame %d). A covered or suspended window draws nothing; run in a visible window or with --headless. Killing the process." % [stall_seconds, f])
			OS.kill(OS.get_process_id())
			return


# ---------------------------------------------------------------- time

## Waits n frames.
func step(n := 1) -> void:
	for i in n:
		await get_tree().process_frame


## Waits game time (it follows Engine.time_scale and --fixed-fps).
func wait_seconds(seconds: float) -> void:
	await get_tree().create_timer(seconds, true, false, false).timeout


## Waits until the callable returns true; true if it did within max_frames, else a failure is recorded.
func wait_until(condition: Callable, max_frames := 600, what := "condition") -> bool:
	for i in max_frames:
		if condition.call():
			return true
		await get_tree().process_frame
	fail("wait_until: %s not true after %d frames" % [what, max_frames])
	return false


## Makes random numbers repeatable (the global generator).
func seed_random(value: int) -> void:
	seed(value)


# ---------------------------------------------------------------- input

## Presses a key (physical keycode, for example KEY_SPACE) for hold_frames frames, then releases it.
func key(keycode: Key, hold_frames := 2) -> void:
	var ev := InputEventKey.new()
	ev.physical_keycode = keycode
	ev.keycode = keycode
	ev.pressed = true
	Input.parse_input_event(ev)
	await step(hold_frames)
	var up := ev.duplicate() as InputEventKey
	up.pressed = false
	Input.parse_input_event(up)
	await step(1)


## Presses an input action from the Input Map for hold_frames frames.
func action(action_name: StringName, hold_frames := 2, strength := 1.0) -> void:
	if not InputMap.has_action(action_name):
		fail("action: no input action called '%s'" % action_name)
		return
	var ev := InputEventAction.new()
	ev.action = action_name
	ev.pressed = true
	ev.strength = strength
	Input.parse_input_event(ev)
	await step(hold_frames)
	var up := InputEventAction.new()
	up.action = action_name
	up.pressed = false
	Input.parse_input_event(up)
	await step(1)


func mouse_move(position: Vector2, relative := Vector2.ZERO) -> void:
	var ev := InputEventMouseMotion.new()
	ev.position = position
	ev.global_position = position
	ev.relative = relative
	Input.parse_input_event(ev)
	await step(1)


func click(position: Vector2, button: MouseButton = MOUSE_BUTTON_LEFT) -> void:
	await mouse_move(position)
	var ev := InputEventMouseButton.new()
	ev.position = position
	ev.global_position = position
	ev.button_index = button
	ev.pressed = true
	ev.button_mask = 1 << (button - 1)
	Input.parse_input_event(ev)
	await step(2)
	var up := ev.duplicate() as InputEventMouseButton
	up.pressed = false
	up.button_mask = 0
	Input.parse_input_event(up)
	await step(1)


func touch(position: Vector2, hold_frames := 3, index := 0) -> void:
	var ev := InputEventScreenTouch.new()
	ev.index = index
	ev.position = position
	ev.pressed = true
	Input.parse_input_event(ev)
	await step(hold_frames)
	var up := ev.duplicate() as InputEventScreenTouch
	up.pressed = false
	Input.parse_input_event(up)
	await step(1)


func gamepad_button(button: JoyButton, hold_frames := 2, device := 0) -> void:
	var ev := InputEventJoypadButton.new()
	ev.device = device
	ev.button_index = button
	ev.pressed = true
	Input.parse_input_event(ev)
	await step(hold_frames)
	var up := ev.duplicate() as InputEventJoypadButton
	up.pressed = false
	Input.parse_input_event(up)
	await step(1)


func gamepad_axis(axis: JoyAxis, value: float, hold_frames := 2, device := 0) -> void:
	var ev := InputEventJoypadMotion.new()
	ev.device = device
	ev.axis = axis
	ev.axis_value = value
	Input.parse_input_event(ev)
	await step(hold_frames)
	ev = InputEventJoypadMotion.new()
	ev.device = device
	ev.axis = axis
	ev.axis_value = 0.0
	Input.parse_input_event(ev)
	await step(1)


# ---------------------------------------------------------------- looking at the game

func _dump_base() -> Node:
	if dump_root != null and is_instance_valid(dump_root):
		return dump_root
	var cs := get_tree().current_scene
	return cs if cs != null else get_tree().root


## The first node with this name (or the node at this path below the scene). Null and a recorded failure if there is none.
func find(name_or_path: String) -> Node:
	var base := _dump_base()
	var n: Node = base.get_node_or_null(name_or_path)
	if n == null:
		n = base.find_child(name_or_path, true, false)
	if n == null:
		fail("find: no node '%s' below %s" % [name_or_path, base.get_path()])
	return n


## The scene as data: one entry per node with its class, path, visibility and where it is.
## Keys: path (below the scene), class, visible, script, groups, text, and position (Node3D: global_position and
## screen position + on_screen when a camera is current; Node2D: global_position; Control: rect in the viewport).
## Skips internal nodes and nodes named like "@Foo@2"; stops at max_nodes.
func dump(max_nodes := 2000) -> Dictionary:
	var base := _dump_base()
	var camera := base.get_viewport().get_camera_3d() if base.get_viewport() != null else null
	var list: Array[Dictionary] = []
	_dump_node(base, base, camera, list, max_nodes)
	return {
		"scene": String(base.scene_file_path),
		"frame": Engine.get_process_frames(),
		"time": snappedf(float(Time.get_ticks_msec() - _start_msec) / 1000.0, 0.001),
		"truncated": list.size() >= max_nodes,
		"nodes": list,
	}


func _dump_node(n: Node, base: Node, camera: Camera3D, list: Array[Dictionary], max_nodes: int) -> void:
	if list.size() >= max_nodes:
		return
	if n != self and not String(n.name).begins_with("@"):
		var entry := {"path": str(base.get_path_to(n)), "class": n.get_class()}
		if n is CanvasItem:
			entry["visible"] = (n as CanvasItem).is_visible_in_tree()
		elif n is Node3D:
			entry["visible"] = (n as Node3D).is_visible_in_tree()
		var s: Script = n.get_script()
		if s != null:
			entry["script"] = s.resource_path
		var groups: Array = []
		for g in n.get_groups():
			if not String(g).begins_with("_"):
				groups.append(String(g))
		if not groups.is_empty():
			entry["groups"] = groups
		if n is Node3D:
			var pos := (n as Node3D).global_position
			entry["global_position"] = _round_vec(pos)
			if camera != null:
				var behind := camera.is_position_behind(pos)
				entry["on_screen"] = (not behind) and camera.get_viewport().get_visible_rect().has_point(camera.unproject_position(pos))
				if not behind:
					entry["screen"] = _round_vec(camera.unproject_position(pos))
		elif n is Node2D:
			entry["global_position"] = _round_vec((n as Node2D).global_position)
		elif n is Control:
			var r := (n as Control).get_global_rect()
			entry["rect"] = [snappedf(r.position.x, 0.1), snappedf(r.position.y, 0.1), snappedf(r.size.x, 0.1), snappedf(r.size.y, 0.1)]
		if n is Label or n is Button or n is RichTextLabel:
			entry["text"] = n.text
		elif n is Range:
			entry["value"] = (n as Range).value
		list.append(entry)
	for c in n.get_children():
		_dump_node(c, base, camera, list, max_nodes)


## The dump as text with one node per line (easy to read and to grep).
static func dump_to_text(d: Dictionary) -> String:
	var lines := PackedStringArray()
	lines.append('{"scene": %s, "frame": %d, "time": %s, "truncated": %s, "nodes": [' % [JSON.stringify(d["scene"]), d["frame"], d["time"], d["truncated"]])
	var nodes: Array = d["nodes"]
	for i in nodes.size():
		lines.append("  " + JSON.stringify(nodes[i]) + ("," if i < nodes.size() - 1 else ""))
	lines.append("]}")
	return "\n".join(lines) + "\n"


static func _round_vec(v: Variant) -> Array:
	if v is Vector3:
		return [snappedf(v.x, 0.001), snappedf(v.y, 0.001), snappedf(v.z, 0.001)]
	return [snappedf(v.x, 0.001), snappedf(v.y, 0.001)]


## Waits for the frame to be drawn, saves the picture as out_dir/<name>.png and the node dump as <name>.json.
## Returns the PNG path, or "" when there is no picture (no display).
func screenshot(shot_name: String) -> String:
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(out_dir))
	var json_path := out_dir.path_join(shot_name + ".json")
	var f := FileAccess.open(json_path, FileAccess.WRITE)
	if f != null:
		f.store_string(dump_to_text(dump()))
	if DisplayServer.get_name() == "headless":
		print("playtest: no picture for '%s' without a display (node dump only)" % shot_name)
		return ""
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	if img == null or img.is_empty():
		fail("screenshot '%s': the viewport gave no picture" % shot_name)
		return ""
	var png_path := out_dir.path_join(shot_name + ".png")
	var err := img.save_png(png_path)
	if err != OK:
		fail("screenshot '%s': could not write %s (%s)" % [shot_name, png_path, error_string(err)])
		return ""
	pictures.append(png_path)
	return png_path


## Compares a picture with a baseline. Both are shrunk to at most 256 pixels wide, so small noise does not count.
## Returns {"ok", "mean" (0..1, average difference per colour channel), "over" (share of pixels that differ by more than 0.1)}.
func compare_images(path_a: String, path_b: String, mean_limit := 0.01, over_limit := 0.005) -> Dictionary:
	var a := Image.load_from_file(path_a)
	var b := Image.load_from_file(path_b)
	if a == null or b == null or a.is_empty() or b.is_empty():
		return {"ok": false, "reason": "could not read %s or %s" % [path_a, path_b]}
	if a.get_size() != b.get_size():
		return {"ok": false, "reason": "sizes differ: %s and %s" % [a.get_size(), b.get_size()]}
	a.convert(Image.FORMAT_RGB8)
	b.convert(Image.FORMAT_RGB8)
	var w := mini(a.get_width(), 256)
	var h := maxi(1, int(a.get_height() * float(w) / a.get_width()))
	a.resize(w, h, Image.INTERPOLATE_BILINEAR)
	b.resize(w, h, Image.INTERPOLATE_BILINEAR)
	var da := a.get_data()
	var db := b.get_data()
	var sum := 0.0
	var over := 0
	for i in range(0, da.size(), 3):
		var m := 0.0
		for c in 3:
			var d := absf(float(da[i + c]) - float(db[i + c])) / 255.0
			sum += d
			m = maxf(m, d)
		if m > 0.1:
			over += 1
	var count := float(w * h)
	var mean := sum / (count * 3.0)
	var over_share := float(over) / count
	return {"ok": mean <= mean_limit and over_share <= over_limit, "mean": snappedf(mean, 0.0001), "over": snappedf(over_share, 0.0001)}


## Compares the picture taken by screenshot(name) with a baseline file (res:// or absolute path).
## With update_baselines the baseline is written when it is missing or differs. Without a picture (no display) it does nothing.
func check_screenshot(shot_name: String, baseline: String, mean_limit := 0.01, over_limit := 0.005) -> bool:
	var png_path := out_dir.path_join(shot_name + ".png")
	if not FileAccess.file_exists(png_path):
		if DisplayServer.get_name() == "headless":
			return true
		fail("check_screenshot '%s': take it with screenshot() first" % shot_name)
		return false
	checks += 1
	if not FileAccess.file_exists(baseline):
		if update_baselines:
			DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(baseline.get_base_dir()))
			Image.load_from_file(png_path).save_png(baseline)
			print("playtest: wrote baseline ", baseline)
			return true
		fail("check_screenshot '%s': no baseline at %s (run once with --update-baselines)" % [shot_name, baseline])
		return false
	var r := compare_images(png_path, baseline, mean_limit, over_limit)
	if r["ok"]:
		return true
	if update_baselines:
		Image.load_from_file(png_path).save_png(baseline)
		print("playtest: updated baseline ", baseline)
		return true
	fail("check_screenshot '%s' differs from %s: %s" % [shot_name, baseline, JSON.stringify(r)])
	return false


## Puts pictures side by side in one PNG (for a quick look at many shots). Returns the path or "".
func contact_sheet(sheet_name: String, paths: PackedStringArray, columns := 3, cell_width := 320) -> String:
	var cells: Array[Image] = []
	for p in paths:
		if not FileAccess.file_exists(p):
			continue
		var im := Image.load_from_file(p)
		if im != null and not im.is_empty():
			cells.append(im)
	if cells.is_empty():
		return ""
	var cell_h := 0
	for im in cells:
		im.convert(Image.FORMAT_RGBA8)
		im.resize(cell_width, maxi(1, int(im.get_height() * float(cell_width) / im.get_width())), Image.INTERPOLATE_BILINEAR)
		cell_h = maxi(cell_h, im.get_height())
	var rows := int(ceil(cells.size() / float(columns)))
	var sheet := Image.create(columns * cell_width, rows * cell_h, false, Image.FORMAT_RGBA8)
	sheet.fill(Color(0.1, 0.1, 0.1))
	for i in cells.size():
		sheet.blit_rect(cells[i], Rect2i(Vector2i.ZERO, cells[i].get_size()), Vector2i((i % columns) * cell_width, (i / columns) * cell_h))
	var out := out_dir.path_join(sheet_name + ".png")
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(out_dir))
	if sheet.save_png(out) != OK:
		return ""
	return out


# ---------------------------------------------------------------- checks and result

func fail(message: String) -> void:
	failures.append(message)
	printerr("PLAYTEST FAIL: ", message)


func check(condition: bool, message := "check failed") -> bool:
	checks += 1
	if not condition:
		fail(message)
	return condition


func check_eq(actual: Variant, expected: Variant, message := "") -> bool:
	return check(actual == expected, "%sexpected %s, got %s" % [message + ": " if message != "" else "", var_to_str(expected), var_to_str(actual)])


func check_near(actual: float, expected: float, epsilon := 0.001, message := "") -> bool:
	return check(absf(actual - expected) <= epsilon, "%sexpected %s +-%s, got %s" % [message + ": " if message != "" else "", expected, epsilon, actual])


## Engine errors printed since the last call (script, shader and engine errors, not warnings).
func take_engine_errors() -> PackedStringArray:
	_error_mutex.lock()
	var e := _errors.duplicate()
	_errors.clear()
	_error_mutex.unlock()
	return e


## Fails the run when the engine printed errors since the last call. Use at the end of a scenario.
func check_no_engine_errors() -> bool:
	var e := take_engine_errors()
	for line in e:
		fail("engine printed: " + line)
	checks += 1
	return e.is_empty()


## Writes out_dir/result.json and returns it.
func result() -> Dictionary:
	var r := {
		"ok": failures.is_empty(),
		"checks": checks,
		"failures": Array(failures),
		"pictures": Array(pictures),
		"frames": Engine.get_process_frames(),
	}
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(out_dir))
	var f := FileAccess.open(out_dir.path_join("result.json"), FileAccess.WRITE)
	if f != null:
		f.store_string(JSON.stringify(r, "\t"))
	return r
