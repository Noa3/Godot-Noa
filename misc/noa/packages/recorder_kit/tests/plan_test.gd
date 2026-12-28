extends SceneTree
## Unit test of RecorderPlan and RecorderStills. Run: godot --headless --path <package> -s tests/plan_test.gd

var _failed := 0


func _check(ok: bool, what: String) -> void:
	print(("PASS " if ok else "FAIL ") + what)
	if not ok:
		_failed += 1


func _init() -> void:
	var now := {"year": 2026, "month": 12, "day": 26, "hour": 9, "minute": 5, "second": 7}
	var p := RecorderPlan.new()
	_check(p.file_stem("My Game", 1, now) == "My_Game_2026-12-26_09-05-07", "default file name")
	p.format_id = "png"
	p.output_dir = "user://rec"
	var out := p.output_path("g", 1, now)
	_check(out == "user://rec/g_2026-12-26_09-05-07/g_2026-12-26_09-05-07.png", "sequence goes into its own folder: " + out)
	p.format_id = "webp"
	_check(p.output_path("g", 1, now).ends_with("/g_2026-12-26_09-05-07.webp"), "single file for animations")

	p.fps = 60
	p.duration = 15.0
	p.size = Vector2i(1920, 1080)
	_check(p.frame_count() == 900, "15 s at 60 fps are 900 frames")
	p.format_id = "png"
	_check(p.estimate_bytes() > 2 * 1024 * 1024 * 1024, "PNG 1080p60 15 s estimate is several GB")
	_check(p.needs_size_confirmation(), "PNG of that size asks first")
	p.format_id = "ogv"
	p.duration = 5.0
	_check(not p.needs_size_confirmation(), "a small OGV does not ask")
	_check(p.needs_size_confirmation(1024 * 1024), "asks when the disk is nearly full")
	p.format_id = "gif"
	p.fps = 60
	var gif_60 := p.estimate_bytes()
	p.fps = 50
	_check(p.estimate_bytes() == gif_60, "GIF estimate caps at 50 fps")

	p.source = RecorderPlan.Source.CAMERA
	p.source_path = "Rig/Cam"
	p.fps = 30
	p.samples_per_frame = 8
	p.size = Vector2i(7680, 4320)
	var args := p.game_arguments("/proj", "/out/a.avi", "res://main.tscn")
	_check(args.slice(0, 3) == PackedStringArray(["--path", "/proj", "res://main.tscn"]), "scene follows --path")
	_check("--write-movie" in args and "/out/a.avi" in args and "--fixed-fps" in args, "movie arguments")
	_check("--record-source=camera:Rig/Cam" in args, "camera source")
	_check("--record-size=7680x4320" in args, "8K size")
	_check("--record-samples=8" in args, "samples")
	_check(args.find("--") < args.find("--record-source=camera:Rig/Cam"), "recording options come after --")

	var d := p.to_dict()
	var q := RecorderPlan.new()
	q.from_dict(d)
	_check(q.source == p.source and q.size == p.size and q.format_id == p.format_id and q.samples_per_frame == 8, "dictionary round trip")
	q.from_dict({"format_id": "nonsense", "fps": -5})
	_check(q.format()["id"] == RecorderPlan.FORMATS[0]["id"], "unknown format falls back")
	_check(q.fps >= 1, "fps is clamped")

	var img := Image.create(400, 200, false, Image.FORMAT_RGBA8)
	img.fill(Color.RED)
	var vp := SubViewport.new()
	root.add_child(vp)
	for ext in ["png", "jpg", "webp"]:
		var path: String = "user://stills_test/a." + ext
		_check(RecorderStills.save(img, path) == OK and FileAccess.file_exists(path), "saves " + ext)
	_check(RecorderStills.save(img, "user://stills_test/a.xyz") != OK, "refuses unknown extension")
	quit(1 if _failed > 0 else 0)
