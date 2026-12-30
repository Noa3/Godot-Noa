extends SceneTree
## Runs a play script against the project's main scene (or another scene), in a window or headless:
##
##   godot --path <project> -s res://addons/test_framework/playtest_cli.gd -- --play=res://tests/play_jump.gd [options]
##   godot --headless --path <project> -s res://addons/test_framework/playtest_cli.gd -- --play=res://tests/play_jump.gd
##
## Options (after the --):
##   --play=<script>        GDScript with a function run(p) that may await; p is a Playtest. Required.
##   --scene=<scene>        Scene to start. Default: the project's main scene. --scene= (empty) starts none.
##   --out=<folder>         Folder for pictures, node dumps and result.json. Default user://playtest.
##   --seed=<n>             Seeds the global random generator. Default 1.
##   --timeout=<seconds>    Whole run. Default 300. Ends with exit code 3.
##   --stall=<seconds>      No frame drawn for this long: the process is killed (PLAYTEST HANG). Default 30. 0 = off.
##   --update-baselines     check_screenshot writes missing or changed baselines instead of failing.
##   --json                 Prints the result as one JSON line at the end.
## For repeatable timing add the engine flag --fixed-fps 60 before -s.
## Exit code: 0 passed, 1 a check failed or the engine printed an error, 2 wrong usage or the script did not load,
## 3 timeout. A hang (no frames) is killed by the watchdog: the process ends by signal (shell status 137) after
## printing PLAYTEST HANG.

const PlaytestScript := preload("playtest.gd")

var _args := {}


func _init() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--"):
			var kv := arg.substr(2).split("=", true, 1)
			_args[kv[0]] = kv[1] if kv.size() > 1 else "true"
	_start.call_deferred()


func _usage(message: String) -> void:
	printerr("playtest: " + message)
	printerr("usage: godot --path <project> -s res://addons/test_framework/playtest_cli.gd -- --play=res://tests/play_x.gd [--scene=res://x.tscn] [--out=dir] [--seed=1] [--timeout=300] [--stall=30] [--update-baselines] [--json]")
	quit(2)


func _start() -> void:
	if not _args.has("play"):
		_usage("--play=<script> is required")
		return
	var script: Script = load(_args["play"])
	if script == null or not script.can_instantiate():
		_usage("could not load the play script %s (syntax error? see the messages above)" % _args["play"])
		return
	var p: Node = PlaytestScript.new()
	p.out_dir = _args.get("out", "user://playtest")
	p.timeout_seconds = float(_args.get("timeout", 300))
	p.stall_seconds = float(_args.get("stall", 30))
	p.update_baselines = _args.has("update-baselines")
	root.add_child(p)
	p.seed_random(int(_args.get("seed", 1)))
	var timed_out := [false]
	p.finished.connect(func(_ok): timed_out[0] = true)

	var scene_path: String = _args.get("scene", str(ProjectSettings.get_setting("application/run/main_scene", "")))
	if not scene_path.is_empty():
		var packed: PackedScene = load(scene_path)
		if packed == null:
			p.fail("could not load the scene %s" % scene_path)
			_finish(p, false)
			return
		var scene := packed.instantiate()
		root.add_child(scene)
		current_scene = scene
	await p.step(2)

	var obj = script.new()
	if obj is Node:
		root.add_child(obj)
	var run := _run_script(obj, p)
	# The play script runs in its own coroutine; wait for it or for the timeout.
	while not run["done"] and not timed_out[0]:
		await process_frame
	p.check_no_engine_errors()
	_finish(p, timed_out[0])


func _run_script(obj: Object, p: Node) -> Dictionary:
	var state := {"done": false}
	if not obj.has_method("run"):
		p.fail("the play script has no function run(p)")
		state["done"] = true
		return state
	_call_run(obj, p, state)
	return state


func _call_run(obj: Object, p: Node, state: Dictionary) -> void:
	await obj.run(p)
	state["done"] = true


func _finish(p: Node, timed_out: bool) -> void:
	var r: Dictionary = p.result()
	print("Playtest: %d checks, %d failures, %d pictures%s" % [r["checks"], r["failures"].size(), r["pictures"].size(), "" if r["pictures"].is_empty() else " in " + ProjectSettings.globalize_path(p.out_dir)])
	if _args.has("json"):
		print(JSON.stringify(r))
	quit(3 if timed_out else (0 if r["ok"] else 1))
