extends SceneTree
# One measurement in one process. Arguments after `--`:
#   mode=serial|parallel|change_serial|change_parallel|read|group_serial|group_parallel   what to do
#   group=textures|meshes|scripts|materials|scenes          for the group_* and read modes
# Prints one line: SCENELOAD {json}. All times in milliseconds.

var _mode := "serial"
var _group := ""


func _args() -> Dictionary:
	var d := {}
	for a in OS.get_cmdline_user_args():
		var kv := a.split("=", true, 1)
		if kv.size() == 2:
			d[kv[0]] = kv[1]
	return d


func _ms(t0: int) -> float:
	return snappedf((Time.get_ticks_usec() - t0) / 1000.0, 0.01)


func _initialize() -> void:
	var args := _args()
	_mode = args.get("mode", "serial")
	# Set by run.py --scripts-in-sequence: load the scripts of a scene one after the other when it loads in parallel.
	ProjectSettings.set_setting("application/run/scripts_in_sequence_when_parallel", OS.get_environment("SCENELOAD_SCRIPTS_IN_SEQUENCE") == "1")
	_group = args.get("group", "")
	var man: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://manifest.json"))
	var r := {"mode": _mode, "group": _group}
	var t0 := Time.get_ticks_usec()

	if _mode == "read":
		# Raw bytes only: what the disk and the file cache cost, without any decoding.
		var bytes := 0
		for p in _paths_of(man, _group):
			bytes += FileAccess.get_file_as_bytes(_file_of(p)).size()
		r["bytes"] = bytes
		r["load_ms"] = _ms(t0)
	elif _mode == "group_serial":
		var n := 0
		for p in _paths_of(man, _group):
			if ResourceLoader.load(p) != null:
				n += 1
		r["count"] = n
		r["load_ms"] = _ms(t0)
	elif _mode == "group_parallel":
		var paths := _paths_of(man, _group)
		for p in paths:
			ResourceLoader.load_threaded_request(p, "", true)
		var n := 0
		for p in paths:
			if ResourceLoader.load_threaded_get(p) != null:
				n += 1
		r["count"] = n
		r["load_ms"] = _ms(t0)
	elif _mode == "change_serial" or _mode == "change_parallel":
		# The real engine path: SceneTree.change_scene_to_file() with the project setting off / on.
		ProjectSettings.set_setting("application/run/parallel_scene_loading", _mode == "change_parallel")
		var err := change_scene_to_file(man["main"])
		r["error"] = err
		r["call_ms"] = _ms(t0)
		await process_frame
		await process_frame
		r["total_ms"] = _ms(t0)
		r["load_ms"] = r["call_ms"]
		r["nodes"] = current_scene.get_child_count() if current_scene else -1
	else:
		var path: String = man["main"]
		var packed: PackedScene
		if _mode == "serial":
			packed = ResourceLoader.load(path)
		else:
			ResourceLoader.load_threaded_request(path, "PackedScene", true)
			packed = ResourceLoader.load_threaded_get(path)
		r["load_ms"] = _ms(t0)
		var t1 := Time.get_ticks_usec()
		var inst := packed.instantiate()
		r["instantiate_ms"] = _ms(t1)
		var t2 := Time.get_ticks_usec()
		root.add_child(inst)
		r["add_child_ms"] = _ms(t2)
		var t3 := Time.get_ticks_usec()
		await process_frame
		await process_frame
		r["two_frames_ms"] = _ms(t3)
		r["total_ms"] = _ms(t0)
		r["nodes"] = inst.get_child_count()
	print("SCENELOAD ", JSON.stringify(r))
	quit(0)


func _paths_of(man: Dictionary, group: String) -> Array:
	var out: Array = []
	for p in man[group]:
		out.append(p)
	return out


# For the raw read: the file the engine really opens (the imported .ctex / .mesh for imported assets).
func _file_of(p: String) -> String:
	if FileAccess.file_exists(p + ".import"):
		var cf := ConfigFile.new()
		if cf.load(p + ".import") == OK:
			return cf.get_value("remap", "path", p)
	return p
