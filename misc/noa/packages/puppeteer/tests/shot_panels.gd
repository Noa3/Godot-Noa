extends SceneTree
## Picture of the Studio on its Motions (or Physics / Expressions) tab with a small motion made by script:
##   xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility --resolution 1280x720 --path . -s tests/shot_panels.gd -- x.png [motions|physics|expressions|notes|helper]

func _initialize() -> void:
	var out := "/tmp/panels.png"
	var tab := "motions"
	var args := OS.get_cmdline_user_args()
	if args.size() > 0:
		out = args[0]
	if args.size() > 1:
		tab = args[1]
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1280, 720)
	root.add_child(studio)
	studio._timer.stop()
	studio.open_figure("res://addons/puppeteer/demo/pomi.puppet")
	for i in 3:
		await process_frame
	var doc := studio.document
	doc.add_motion("wave", 2.4, true)
	for k in [[0.0, 0.0, 0.0], [0.6, 18.0, 0.8], [1.2, -14.0, 0.2], [1.8, 10.0, 0.9], [2.4, 0.0, 0.0]]:
		doc.set_motion_key("wave", "head_angle_z", k[0], k[1])
		doc.set_motion_key("wave", "mouth_open", k[0], k[2])
	doc.set_curve_interp("wave", "head_angle_z", "smooth")
	for i in 3:
		await process_frame
	studio.view.frame_figure()
	var panel: Control = {"motions": studio.motion_panel, "physics": studio.physics_panel, "expressions": studio.expression_panel, "notes": studio.notes_panel, "helper": studio.helper_panel}[tab]
	studio._tabs.current_tab = panel.get_parent().get_index()
	if tab == "motions":
		studio.motion_panel._select_by_meta(studio.motion_panel._list_motions, "wave")
		studio.motion_panel._show_selected()
		studio.motion_panel._timeline.time = 0.6
		studio.motion_panel._on_time_changed(0.6)
		studio.motion_panel._curves.select(0)
		studio.motion_panel._show_curve()
	elif tab == "physics":
		studio.physics_panel._list_springs.select(0)
		studio.physics_panel._show_selected()
	elif tab == "notes":
		for i in 5:
			await process_frame
		studio.view.frame_figure()
		for i in 3:
			await process_frame
		studio._sliders["head_angle_z"].value = 12.0
		studio._sliders["mouth_open"].value = 0.8
		var id := doc.add_note("The mouth looks too big when the head is tilted. Make the inside darker and smaller.", studio.view.screen_to_figure(Vector2(575 - 232, 466 - 35)), "mouth_open", {"head_angle_z": 12.0, "mouth_open": 0.8})
		doc.add_note("Leaf outline is jagged here.", studio.view.screen_to_figure(Vector2(640 - 232, 135 - 35)), "leaf", {})
		doc.set_note_text(id, "The mouth looks too big when the head is tilted. Make the inside darker and smaller.")
		for i in 3:
			await process_frame
		studio.notes_panel._select_by_meta(studio.notes_panel._list_notes, id)
		studio.notes_panel.refresh()
		studio.notes_panel._show_selected_fields()
	elif tab == "helper":
		PuppeteerAiSettings.use_override = true
		PuppeteerAiSettings.set_enabled(true)
		PuppeteerAiSettings.confirm_first_send()
		var root_dir := "user://helper_shot"
		studio.helper_panel.root = root_dir
		studio.helper_panel._timer.stop()
		studio.helper_panel.enable()
		doc.add_note("The mouth looks too big when the head is tilted.", Vector2.ZERO, "mouth_open", {})
		studio.helper_panel._kind.select(1)
		studio.helper_panel._title.text = "Smaller mouth"
		studio.helper_panel._description.text = "Make the mouth smaller and add a shy expression."
		studio.helper_panel.write_commission()
		studio.helper_panel._description.text = "Same again, but keep the leaf."
		studio.helper_panel.add_revision()
		var cdir: String = studio.helper_panel._commission_dir()
		var made := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
		made.add_expression("shy", 0.4)
		made.set_expression_entry("shy", "cheek_blush", "add", 0.7)
		made.add_motion("nod", 1.0, true)
		DirAccess.make_dir_recursive_absolute(cdir + "/takes/take-1")
		made.save(cdir + "/takes/take-1/figure.puppet")
		var rep := FileAccess.open(cdir + "/takes/take-1/report.md", FileAccess.WRITE)
		rep.store_string("Made the mouth inside smaller, added the expression shy and a nod motion.")
		rep.close()
		FileAccess.open(cdir + "/takes/take-1/READY", FileAccess.WRITE).close()
		studio.helper_panel._show_takes()
		studio.helper_panel._takes.select(0)
		studio.helper_panel._show_detail()
	else:
		studio.expression_panel._list_expr.select(0)
		studio.expression_panel._show_selected()
	for i in 5:
		await process_frame
	root.get_texture().get_image().save_png(out)
	quit()
