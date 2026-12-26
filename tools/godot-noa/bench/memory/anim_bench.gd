extends SceneTree
# Measures what Animation.compress() saves in RAM and file size, and how big the error is.
# Run: godot --headless --path . -s anim_bench.gd -- [bones=60] [seconds=2] [fps=30] [page=8]

func make_anim(bones: int, seconds: float, fps: int, noise: float) -> Animation:
	var a := Animation.new()
	a.length = seconds
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var steps := int(seconds * fps) + 1
	for b in bones:
		var tp := a.add_track(Animation.TYPE_POSITION_3D)
		a.track_set_path(tp, NodePath("Skeleton3D:bone%d" % b))
		var tr := a.add_track(Animation.TYPE_ROTATION_3D)
		a.track_set_path(tr, NodePath("Skeleton3D:bone%d" % b))
		var ts := a.add_track(Animation.TYPE_SCALE_3D)
		a.track_set_path(ts, NodePath("Skeleton3D:bone%d" % b))
		var ph := rng.randf() * TAU
		for s in steps:
			var t := s / float(fps)
			var w := t * 3.0 + ph
			var p := Vector3(sin(w) * 0.2 + rng.randf() * noise, cos(w * 0.7) * 0.5 + b * 0.03, sin(w * 1.3) * 0.1 + rng.randf() * noise)
			a.position_track_insert_key(tp, t, p)
			var q := Quaternion(Vector3(1, 0, 0), sin(w) * 0.6 + rng.randf() * noise).normalized() * Quaternion(Vector3(0, 1, 0), cos(w * 0.5) * 0.4)
			a.rotation_track_insert_key(tr, t, q.normalized())
			a.scale_track_insert_key(ts, t, Vector3.ONE * (1.0 + sin(w) * 0.02))
	return a

func measure(res_path: String, copies: int) -> Array:
	var before := OS.get_static_memory_usage()
	var keep: Array = []
	for i in copies:
		keep.append(ResourceLoader.load(res_path, "", ResourceLoader.CACHE_MODE_IGNORE))
	var used := OS.get_static_memory_usage() - before
	var size := FileAccess.get_file_as_bytes(res_path).size()
	return [used / float(copies), size]

func _init() -> void:
	var args := {}
	for x in OS.get_cmdline_user_args():
		if "=" in x:
			args[x.get_slice("=", 0)] = x.get_slice("=", 1)
	var bones := int(args.get("bones", 60))
	var seconds := float(args.get("seconds", 2))
	var fps := int(args.get("fps", 30))
	var page := int(args.get("page", 8))
	var noise := float(args.get("noise", 0.002))

	var a := make_anim(bones, seconds, fps, noise)
	var b: Animation = a.duplicate()
	b.compress(page * 1024, int(args.get("cfps", fps)))
	var tmp := OS.get_cache_dir().path_join("anim_bench")
	DirAccess.make_dir_recursive_absolute(tmp)
	ResourceSaver.save(a, tmp.path_join("raw.res"))
	ResourceSaver.save(b, tmp.path_join("compressed.res"))
	var raw := measure(tmp.path_join("raw.res"), 20)
	var cmp := measure(tmp.path_join("compressed.res"), 20)

	# Error: sample both animations at 200 times and compare.
	var max_pos := 0.0
	var max_rot := 0.0
	var max_scl := 0.0
	var n := 200
	for t in n:
		var tt := seconds * t / float(n)
		for track in range(0, a.get_track_count(), 3):
			var pa := a.position_track_interpolate(track, tt)
			var pb := b.position_track_interpolate(track, tt)
			max_pos = max(max_pos, pa.distance_to(pb))
			var qa := a.rotation_track_interpolate(track + 1, tt)
			var qb := b.rotation_track_interpolate(track + 1, tt)
			max_rot = max(max_rot, qa.angle_to(qb))
			var sa := a.scale_track_interpolate(track + 2, tt)
			var sb := b.scale_track_interpolate(track + 2, tt)
			max_scl = max(max_scl, sa.distance_to(sb))
	var out := {
		"bones": bones, "seconds": seconds, "fps": fps, "page_kb": page,
		"ram_raw_kb": raw[0] / 1024.0, "ram_compressed_kb": cmp[0] / 1024.0,
		"file_raw_kb": raw[1] / 1024.0, "file_compressed_kb": cmp[1] / 1024.0,
		"ram_ratio": cmp[0] / raw[0], "file_ratio": cmp[1] / float(raw[1]),
		"max_pos_err": max_pos, "max_rot_err_rad": max_rot, "max_scale_err": max_scl,
	}
	print(JSON.stringify(out))
	quit()
