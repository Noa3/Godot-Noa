extends Node
## Live recording test for run.sh: records the test scene for a while in real time and quits.
## Arguments (after --): --live-out=<path> --live-seconds=2 --live-fps=30 --live-size=320x180 --live-audio

func _ready() -> void:
	var out := ""
	var seconds := 2.0
	var fps := 30
	var size := Vector2i(0, 0)
	var audio := false
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--live-out="):
			out = a.get_slice("=", 1)
		elif a.begins_with("--live-seconds="):
			seconds = float(a.get_slice("=", 1))
		elif a.begins_with("--live-fps="):
			fps = int(a.get_slice("=", 1))
		elif a.begins_with("--live-size="):
			var p := a.get_slice("=", 1).split("x")
			size = Vector2i(int(p[0]), int(p[1]))
		elif a == "--live-audio":
			audio = true
	add_child(load("res://tests/scene.gd").new())
	await get_tree().create_timer(0.5).timeout # Let the scene render a few frames.
	var rec := LiveRecorder.new()
	var err := rec.start(out, {"fps": fps, "size": size, "audio": audio})
	print("LIVE start ", error_string(err))
	if err != OK:
		get_tree().quit(1)
		return
	await get_tree().create_timer(seconds).timeout
	var stats := rec.get_stats()
	rec.stop()
	print("LIVE stats ", stats)
	get_tree().quit()
