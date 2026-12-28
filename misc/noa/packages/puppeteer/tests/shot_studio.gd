extends SceneTree
## Picture of the Studio window: xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility --resolution 1280x720 --path . -s tests/shot_studio.gd -- x.png

func _initialize() -> void:
	var out := "/tmp/studio.png"
	for a in OS.get_cmdline_user_args():
		out = a
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1280, 720)
	root.add_child(studio)
	studio._timer.stop()
	studio.open_figure("res://addons/puppeteer/demo/pomi.puppet")
	for i in 3:
		await process_frame
	studio._sliders["head_angle_x"].value = 18.0 if studio._sliders.has("head_angle_x") else 0.0
	studio.view.frame_figure()
	for n: Dictionary in studio.document.document["nodes"]:
		if n["id"] == "head":
			studio.view.set_selected("head")
			(studio._items["head"] as TreeItem).select(0)
	for i in 5:
		await process_frame
	root.get_texture().get_image().save_png(out)
	quit()
