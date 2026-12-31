extends SceneTree
# Serial against parallel loading: same result? Where do script side effects run? Errors? Stress.
#   godotn --headless --path tools/godot-noa/tests/parallel_scene_load --import     (once, builds the class cache)
#   godotn --headless --path tools/godot-noa/tests/parallel_scene_load
# Prints one line per check and "RESULT: PASS" or "RESULT: FAIL"; exit code 1 on failure.
# Every load runs in its own process (child=...), so the resource cache of one load never helps the other.

var fails := 0


func check(name: String, ok: bool, detail := "") -> void:
	print(("PASS  " if ok else "FAIL  ") + name + ("  " + detail if detail != "" else ""))
	if not ok:
		fails += 1


func dump(n: Node, depth := 0) -> String:
	# Everything that describes the loaded scene, in one string.
	var s := "%s%s:%s script=%s" % ["  ".repeat(depth), n.name, n.get_class(), n.get_script().resource_path if n.get_script() else "-"]
	if "amount" in n:
		s += " amount=%d" % n.amount
	for k in n.get_meta_list():
		var v = n.get_meta(k)
		if v is Resource:
			s += " %s=%s(%s,value=%s)" % [k, v.get_class(), v.resource_path, str(v.get("value"))]
		else:
			s += " %s=%s" % [k, str(v)]
	s += "\n"
	for c in n.get_children():
		s += dump(c, depth + 1)
	return s


func _initialize() -> void:
	var args := {}
	for a in OS.get_cmdline_user_args():
		var kv := a.split("=", true, 1)
		args[kv[0]] = kv[1] if kv.size() == 2 else ""
	if args.has("child"):
		_child(args)
	else:
		_parent()


# ---------------------------------------------------------------- child: one load in this process

func _child(args: Dictionary) -> void:
	var mode: String = args["child"]
	var path: String = args.get("path", "res://ok.tscn")
	var main_thread := OS.get_thread_caller_id()
	var fmt := TestFmtLoader.new()
	ResourceLoader.add_resource_format_loader(fmt, true)
	SideEffectResource.init_threads.clear()
	TestFmtLoader.load_threads.clear()

	if mode == "stress":
		_child_stress(int(args.get("count", "300")))
		return

	var packed: PackedScene
	if mode == "serial":
		packed = ResourceLoader.load(path)
	elif mode == "parallel":
		ResourceLoader.load_threaded_request(path, "", true)
		packed = ResourceLoader.load_threaded_get(path)
	elif mode == "ignore_deep" or mode == "ignore_deep_sub":
		# A cyclic scene loaded with the cache ignored used to recurse until the stack ran out (no sub-threads)
		# or hang at exit (sub-threads).
		ResourceLoader.load_threaded_request(path, "", mode == "ignore_deep_sub", ResourceLoader.CACHE_MODE_IGNORE_DEEP)
		packed = ResourceLoader.load_threaded_get(path)
	elif mode == "change_scene":
		# SceneTree.change_scene_to_file; the project setting comes in as an argument.
		ProjectSettings.set_setting("application/run/parallel_scene_loading", args.get("setting", "false") == "true")
		var err := change_scene_to_file(path)
		print("CHILD error=", err)
		await process_frame
		await process_frame
		print("CHILD dump_begin")
		print(dump(current_scene) if current_scene else "NULL")
		print("CHILD dump_end")
		quit(0)
		return
	print("CHILD loaded=", packed != null)
	if packed:
		var inst := packed.instantiate()
		print("CHILD dump_begin")
		print(dump(inst))
		print("CHILD dump_end")
	var on_main := func(l: Array) -> int:
		return l.filter(func(t): return t == main_thread).size()
	print("CHILD init_calls=%d" % SideEffectResource.init_threads.size())
	print("CHILD init_on_main=%d" % on_main.call(SideEffectResource.init_threads))
	print("CHILD fmt_calls=%d" % TestFmtLoader.load_threads.size())
	print("CHILD fmt_on_main=%d" % on_main.call(TestFmtLoader.load_threads))
	quit(0)


func _child_stress(count: int) -> void:
	# `count` different scene files that share the same dependencies, all requested at once.
	var src := FileAccess.get_file_as_string("res://ok.tscn")
	for i in range(count):
		var f := FileAccess.open("user://stress_%d.tscn" % i, FileAccess.WRITE)
		f.store_string(src)
		f.close()
	var t0 := Time.get_ticks_msec()
	for i in range(count):
		ResourceLoader.load_threaded_request("user://stress_%d.tscn" % i, "", true)
	var got := 0
	for i in range(count):
		var r = ResourceLoader.load_threaded_get("user://stress_%d.tscn" % i)
		if r != null and r.instantiate().get_child_count() == 2:
			got += 1
	print("CHILD stress_ok=%d of %d in %d ms" % [got, count, Time.get_ticks_msec() - t0])
	quit(0)


# ---------------------------------------------------------------- parent: runs the children, compares

func run_child(extra: Array) -> Dictionary:
	var out := []
	var exit_code := OS.execute(OS.get_executable_path(), ["--headless", "--path", ProjectSettings.globalize_path("res://"), "--"] + extra, out, true)
	var text: String = out[0] if out.size() > 0 else ""
	var d := {"exit": exit_code, "text": text, "dump": "", "lines": {}}
	var in_dump := false
	for line in text.split("\n"):
		if line == "CHILD dump_begin":
			in_dump = true
		elif line == "CHILD dump_end":
			in_dump = false
		elif in_dump:
			d["dump"] += line + "\n"
		elif line.begins_with("CHILD "):
			var kv: PackedStringArray = line.substr(6).split("=", true, 1)
			if kv.size() == 2:
				d["lines"][kv[0]] = kv[1]
	return d


func _parent() -> void:
	for scene in ["res://ok.tscn", "res://leaf.tscn"]:
		var s := run_child(["child=serial", "path=" + scene])
		var p := run_child(["child=parallel", "path=" + scene])
		check("%s: serial child ends normally" % scene, s["exit"] == 0 and s["lines"].get("loaded") == "true", "exit %d" % s["exit"])
		check("%s: parallel child ends normally" % scene, p["exit"] == 0 and p["lines"].get("loaded") == "true", "exit %d" % p["exit"])
		check("%s: same node tree and properties" % scene, s["dump"] != "" and s["dump"] == p["dump"], "" if s["dump"] == p["dump"] else "\n" + s["dump"] + "--- parallel ---\n" + p["dump"])
		if scene == "res://ok.tscn":
			check("custom loader value loaded in both", "value=42" in s["dump"] and "value=42" in p["dump"])
			var sl: Dictionary = s["lines"]
			var pl: Dictionary = p["lines"]
			print("INFO  Resource._init calls, serial: %s (%s on the main thread); parallel: %s (%s on the main thread)" % [sl.get("init_calls"), sl.get("init_on_main"), pl.get("init_calls"), pl.get("init_on_main")])
			print("INFO  script ResourceFormatLoader._load calls, serial: %s (%s on the main thread); parallel: %s (%s on the main thread)" % [sl.get("fmt_calls"), sl.get("fmt_on_main"), pl.get("fmt_calls"), pl.get("fmt_on_main")])
			check("serial: all side effects on the main thread", sl.get("init_calls") == sl.get("init_on_main") and sl.get("fmt_calls") == sl.get("fmt_on_main"))

	# Errors: a missing dependency and a cyclic reference answer the same in both modes.
	for scene in ["res://broken.tscn", "res://cyc_a.tscn"]:
		var s := run_child(["child=serial", "path=" + scene])
		var p := run_child(["child=parallel", "path=" + scene])
		check("%s: same answer (loaded or not), no crash" % scene, s["exit"] == 0 and p["exit"] == 0 and s["lines"].get("loaded") == p["lines"].get("loaded"), "serial=%s parallel=%s exit %d/%d" % [s["lines"].get("loaded"), p["lines"].get("loaded"), s["exit"], p["exit"]])
		if s["dump"] != "" or p["dump"] != "":
			check("%s: same tree" % scene, s["dump"] == p["dump"])

	# A cyclic scene with the cache ignored must end normally (it has no result), with and without sub-threads.
	for m in ["ignore_deep", "ignore_deep_sub"]:
		var c := run_child(["child=" + m, "path=res://cyc_a.tscn"])
		check("res://cyc_a.tscn with CACHE_MODE_IGNORE_DEEP (%s): ends normally" % m, c["exit"] == 0 and c["lines"].has("loaded"), "exit %d" % c["exit"])

	# SceneTree.change_scene_to_file with the project setting off and on.
	var ref := run_child(["child=serial", "path=res://ok.tscn"])
	for on in ["false", "true"]:
		var c := run_child(["child=change_scene", "path=res://ok.tscn", "setting=" + on])
		check("change_scene_to_file (parallel_scene_loading=%s): OK and same tree" % on, c["exit"] == 0 and c["lines"].get("error") == "0" and c["dump"] == ref["dump"], "error=%s exit=%d" % [c["lines"].get("error"), c["exit"]])
	var bad := run_child(["child=change_scene", "path=res://broken.tscn", "setting=true"])
	check("change_scene_to_file on a broken scene does not crash (setting on)", bad["exit"] == 0)

	# Stress: 300 scenes at once, three rounds.
	for round in range(3):
		var st := run_child(["child=stress", "count=300"])
		check("stress round %d: 300 scenes requested at once" % (round + 1), st["exit"] == 0 and str(st["lines"].get("stress_ok", "")).begins_with("300 of 300"), "exit=%d %s" % [st["exit"], st["lines"].get("stress_ok", "")])

	print("RESULT: ", "PASS" if fails == 0 else "FAIL (%d)" % fails)
	quit(0 if fails == 0 else 1)
