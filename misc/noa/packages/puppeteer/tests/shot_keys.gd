extends SceneTree
## Picture of the Studio while editing a key shape: xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility --resolution 1280x720 --path . -s tests/shot_keys.gd -- x.png

func _initialize() -> void:
	var out := "/tmp/studio_keys.png"
	for a in OS.get_cmdline_user_args():
		out = a
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1280, 720)
	root.add_child(studio)
	studio._timer.stop()
	studio.open_figure("res://addons/puppeteer/demo/pomi.puppet")
	for i in 3:
		await process_frame
	studio._set_slider("mouth_smile", 1.0)
	studio._set_slider("head_angle_x", 12.0)
	studio._on_view_picked("smile")
	for i in studio.keys._param_a.item_count:
		if studio.keys._param_a.get_item_metadata(i) == "mouth_smile":
			studio.keys._param_a.select(i)
	studio.keys.refresh()
	studio.keys._mouse.button_pressed = true
	studio._tabs.current_tab = 1
	studio.view.frame_figure()
	studio.view.zoom *= 1.8
	studio.view.pan = studio.view.size * 0.5 - studio.view.figure_to_screen(Vector2(0, 40)) + studio.view.pan
	studio.view._apply_view()
	for i in 6:
		await process_frame
	root.get_texture().get_image().save_png(out)
	quit()
