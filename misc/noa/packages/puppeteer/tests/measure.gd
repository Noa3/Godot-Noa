extends Node2D
## Measures what several figures cost per frame. Needs a window (draw calls are counted by the renderer):
##   xvfb-run -a godot --rendering-driver opengl3 --rendering-method gl_compatibility --path misc/noa/packages/puppeteer \
##       res://tests/measure.tscn -- --counts=1,10,50 --mode=all|few|none
## mode "all": every parameter changes every frame (worst case), "few": head angle and mouth only (typical talking),
## "none": nothing changes (a figure that stands still).

const POMI := "res://addons/puppeteer/demo/pomi.puppet"

var data: PuppeteerFigureData
var counts: Array = [1, 10, 50]
var mode := "all"


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv := a.trim_prefix("--").split("=", true, 1)
		if kv[0] == "counts":
			counts = Array(kv[1].split(",")).map(func(x: String) -> int: return int(x))
		elif kv[0] == "mode":
			mode = kv[1]
	data = PuppeteerFigureData.from_file(POMI)
	for n: int in counts:
		await _run(n)
	get_tree().quit()


func _run(n: int) -> void:
	var figs: Array[PuppeteerFigure] = []
	for i in n:
		var f := PuppeteerFigure.new()
		f.data = data
		f.auto_blink = false
		f.auto_breath = false
		f.playing = false # we call advance ourselves to time it
		f.position = Vector2(60 + (i % 20) * 50, 80 + (i / 20) * 120)
		f.scale = Vector2(0.15, 0.15)
		add_child(f)
		figs.append(f)
	for i in 10:
		await get_tree().process_frame
	var ids: Array = []
	for p: PuppeteerParameter in figs[0].get_parameters():
		ids.append(p)
	var total := 0.0
	var worst := 0.0
	var frames := 120
	var calls := 0
	for fr in frames:
		var t := fr / 60.0
		var t0 := Time.get_ticks_usec()
		for f in figs:
			match mode:
				"all":
					for p: PuppeteerParameter in ids:
						f.set_parameter(p.id, lerpf(p.min_value, p.max_value, 0.5 + 0.5 * sin(t * 2.0 + p.id.hash() % 7)))
				"few":
					f.set_parameter("head_angle_x", 20.0 * sin(t * 2.0))
					f.set_parameter("mouth_open", 0.5 + 0.5 * sin(t * 9.0))
			f.get_backend().advance(1.0 / 60.0)
		var dt := (Time.get_ticks_usec() - t0) / 1000.0
		total += dt
		worst = maxf(worst, dt)
		await get_tree().process_frame
		calls = RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME)
	var info := figs[0].get_backend().get_info()
	print("MEASURE mode=%s figures=%d: advance total %.2f ms per frame (%.3f ms per figure, worst frame %.2f ms), draw calls %d (%.1f per figure), meshes %d, vertices %d, mask groups %d" % [
		mode, n, total / frames, total / frames / n, worst, calls, float(calls) / n, info["meshes"], info["vertices"], info["mask_groups"]])
	for f in figs:
		f.queue_free()
	await get_tree().process_frame
