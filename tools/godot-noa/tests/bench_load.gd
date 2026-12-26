extends SceneTree

# Usage: godot --headless --path <empty project> --script bench_load.gd -- <pack.pck> [runs]
# Measures what a game pays when it loads from a pack: opening the pack and loading every resource, several
# times, in milliseconds. Used to compare a plain pack with a compressed one.

func _walk(dir_path: String, out: Array) -> void:
	var d := DirAccess.open(dir_path)
	if d == null:
		return
	d.list_dir_begin()
	var name := d.get_next()
	while name != "":
		if d.current_is_dir():
			if not name.begins_with("."):
				_walk(dir_path.path_join(name), out)
		else:
			out.append(dir_path.path_join(name))
		name = d.get_next()

func _init() -> void:
	var args := OS.get_cmdline_user_args()
	var runs := int(args[1]) if args.size() > 1 else 5
	var t0 := Time.get_ticks_usec()
	if not ProjectSettings.load_resource_pack(args[0]):
		print("BENCH:ERROR")
		quit(1)
		return
	var open_ms := (Time.get_ticks_usec() - t0) / 1000.0
	var files := []
	_walk("res://", files)
	var loadable := []
	for f in files:
		# Imported files are in the pack as "<name>.import" (the data itself is hidden below .godot/imported).
		if f.ends_with(".import"):
			loadable.append(f.trim_suffix(".import"))
		elif f.get_extension() in ["tres", "scn", "tscn", "res"]:
			loadable.append(f)
	var times := []
	var bytes := 0
	for r in runs:
		var t := Time.get_ticks_usec()
		for f in loadable:
			var res = ResourceLoader.load(f, "", ResourceLoader.CACHE_MODE_IGNORE)
			if res == null:
				print("BENCH:NOT LOADED ", f)
		times.append((Time.get_ticks_usec() - t) / 1000.0)
	times.sort()
	for f in files:
		var fa := FileAccess.open(f, FileAccess.READ)
		if fa:
			bytes += fa.get_length()
	print("BENCH: open pack %.1f ms; loading %d resources: median %.0f ms (best %.0f, worst %.0f); %d MiB read" % [open_ms, loadable.size(), times[times.size() / 2], times[0], times[-1], bytes / 1048576])
	quit(0)
