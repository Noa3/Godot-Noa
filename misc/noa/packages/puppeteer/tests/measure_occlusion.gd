extends SceneTree
## Cost of occlusion: 200 Pomi figures (13 meshes), with and without two occluded layers per figure. Frame time includes
## software rendering when there is no GPU, so only compare the two runs; draw calls are exact.
##   xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility --resolution 1600x900 --path . -s tests/measure_occlusion.gd -- --occ=0|1
func _initialize() -> void:
	var occ := false
	var n := 200
	for a in OS.get_cmdline_user_args():
		if a == "--occ=1": occ = true
	await process_frame
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	if occ:
		doc.set_occlusion("body", ["head"])
		doc.set_occlusion("cheek_l", ["lash_l"], 0.5)
	var data: PuppeteerFigureData = doc.make_figure_data()
	for i in n:
		var f := PuppeteerFigure.new()
		f.data = data
		f.auto_blink = false
		f.auto_breath = false
		f.position = Vector2(50 + (i % 20) * 78, 70 + (i / 20) * 120)
		f.scale = Vector2(0.2, 0.2)
		root.add_child(f)
	for i in 30: await process_frame
	var t0 := Time.get_ticks_usec()
	for i in 60: await process_frame
	var ms := (Time.get_ticks_usec() - t0) / 60000.0
	var calls := RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME)
	print("COST occ=%s frame_ms=%.2f draw_calls=%d" % [occ, ms, calls])
	quit()
