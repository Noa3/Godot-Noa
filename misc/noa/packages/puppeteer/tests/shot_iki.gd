extends SceneTree
## Picture of the Studio with an ".iki" model opened (any file you have; nothing is bundled):
##   xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility --resolution 1280x720 --path . -s tests/shot_iki.gd -- model.iki out.png [ParamAngleX=20 ...]

func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() < 2:
		print("usage: -- model.iki out.png [parameter=value ...]")
		quit(1)
		return
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1280, 720)
	root.add_child(studio)
	studio._timer.stop()
	studio.open_iki(args[0])
	for i in 3:
		await process_frame
	for a in args.slice(2):
		var kv := String(a).split("=")
		if kv.size() == 2:
			studio._set_slider(kv[0], float(kv[1]))
	studio.view.frame_figure()
	for i in 8:
		await process_frame
	root.get_texture().get_image().save_png(args[1])
	quit()
