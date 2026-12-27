extends SceneTree
## Pictures of the Studio for a UX review: empty window and a loaded figure on each tab, at the usual window sizes.
##   xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility --path . -s tests/shot_studio_ux.gd -- /tmp/ux 1280x720
## Writes <prefix>-empty.png, <prefix>-tab0.png, <prefix>-tab1.png, ...

func _initialize() -> void:
	var prefix := "/tmp/ux"
	var size := Vector2(1280, 720)
	var args := OS.get_cmdline_user_args()
	if args.size() > 0:
		prefix = args[0]
	if args.size() > 1:
		var parts := args[1].split("x")
		size = Vector2(float(parts[0]), float(parts[1]))
	get_root().size = Vector2i(size)
	var studio := PuppeteerStudio.new()
	studio.size = size
	root.add_child(studio)
	studio._timer.stop()
	for i in 4:
		await process_frame
	root.get_texture().get_image().save_png(prefix + "-empty.png")
	studio.open_figure("res://addons/puppeteer/demo/hana/hana.puppet")
	for i in 6:
		await process_frame
	studio.view.frame_figure()
	for t in studio._tabs.get_tab_count():
		studio._tabs.current_tab = t
		for i in 4:
			await process_frame
		root.get_texture().get_image().save_png("%s-tab%d.png" % [prefix, t])
		print("tab %d: %s" % [t, studio._tabs.get_tab_title(t)])
	quit()
