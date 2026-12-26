extends Node

var scene_node: Node # The current scene (launcher.gd); the level is added below it.
# Measures what a scene change leaves behind in the process.
# Run: godot --headless --path . -- [nodes=N] [threads=T] [trim=0|1] [out=file.json]
# "change=1" frees the level by a real change_scene_to_packed (then the project setting decides).
# "second=1" builds the level again on the main thread afterwards and times it.
# "trim=1" calls OS.trim_memory() by hand after the old scene was freed (the engine setting
# godot_noa/memory/trim_after_scene_change does the same on its own).

var max_delta_ms := 0.0
var track_frames := false

func _process(delta: float) -> void:
	if track_frames:
		max_delta_ms = max(max_delta_ms, delta * 1000.0)

func rss_kb() -> int:
	var f := FileAccess.open("/proc/self/status", FileAccess.READ)
	if f == null:
		return -1
	while not f.eof_reached():
		var l := f.get_line()
		if l.begins_with("VmRSS:"):
			return int(l.get_slice(":", 1).strip_edges().get_slice(" ", 0))
	return -1

func make_scene(n: int, seed_: int) -> Node:
	# A level: many nodes, each with a few strings and small arrays (what scripts and resources are made of).
	var root := Node.new()
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_
	for i in n:
		var c := Node.new()
		c.name = "N%d" % i
		var v := PackedFloat32Array()
		v.resize(8 + rng.randi() % 120)
		c.set_meta("data", v)
		c.set_meta("label", "node %d %s" % [i, "x".repeat(rng.randi() % 60)])
		c.set_meta("pos", [Vector3(i, 0, 0), {"a": i, "b": "text%d" % i}])
		root.add_child(c)
	return root

func _ready() -> void:
	var args := {}
	for a in OS.get_cmdline_user_args():
		if "=" in a:
			args[a.get_slice("=", 0)] = a.get_slice("=", 1)
	var n := int(args.get("nodes", 200000))
	var threads := int(args.get("threads", 4))
	var trim := int(args.get("trim", 0)) == 1

	var r0 := rss_kb()
	# Build the level on worker threads (like a background loading screen) and on the main thread.
	var built: Array = []
	built.resize(threads)
	var tasks: Array = []
	for t in threads:
		tasks.append(WorkerThreadPool.add_task(func(): built[t] = make_scene(n / threads, t)))
	for t in tasks:
		WorkerThreadPool.wait_for_task_completion(t)
	var level := Node.new()
	for b in built:
		level.add_child(b)
	scene_node.add_child(level)
	await get_tree().process_frame
	var r_loaded := rss_kb()
	var static_loaded := OS.get_static_memory_usage()

	# "Scene change": drop the level, as change_scene does.
	track_frames = true
	if int(args.get("change", 0)) == 1:
		# Real scene change: the engine frees this scene (and the level inside it) itself.
		var empty := Node.new()
		var ps := PackedScene.new()
		ps.pack(empty)
		get_tree().change_scene_to_packed(ps)
		await get_tree().process_frame
		await get_tree().process_frame
	else:
		level.queue_free()
		await get_tree().process_frame
		await get_tree().process_frame
	var r_freed := rss_kb()
	var static_freed := OS.get_static_memory_usage()
	var trim_ms := 0.0
	var trim_ok := false
	if trim:
		var t0 := Time.get_ticks_usec()
		trim_ok = OS.trim_memory()
		trim_ms = (Time.get_ticks_usec() - t0) / 1000.0
	var r_after := rss_kb()
	# The next level: how long does it take to load when the freed pages have to be fetched again?
	var second_ms := 0.0
	var r_second := 0
	if int(args.get("second", 0)) == 1:
		await get_tree().create_timer(float(args.get("wait", 0.5))).timeout # Time for a background trim to finish.
		var t1 := Time.get_ticks_usec()
		var lvl2 := make_scene(n, 99)
		second_ms = (Time.get_ticks_usec() - t1) / 1000.0
		get_tree().root.add_child(lvl2)
		await get_tree().process_frame
		r_second = rss_kb()
	var res := {
		"nodes": n, "threads": threads, "trim": trim, "trim_supported": trim_ok,
		"rss_start_mb": r0 / 1024.0, "rss_loaded_mb": r_loaded / 1024.0,
		"rss_after_free_mb": r_freed / 1024.0, "rss_after_trim_mb": r_after / 1024.0,
		"engine_static_loaded_mb": static_loaded / 1048576.0, "engine_static_after_free_mb": static_freed / 1048576.0,
		"trim_ms": trim_ms, "max_frame_ms_around_change": max_delta_ms,
		"second_level_load_ms": second_ms, "rss_second_level_mb": r_second / 1024.0,
	}
	print(JSON.stringify(res))
	if args.has("out"):
		var f := FileAccess.open(args["out"], FileAccess.WRITE)
		f.store_string(JSON.stringify(res, "  "))
	get_tree().quit()
