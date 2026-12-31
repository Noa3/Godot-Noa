extends SceneTree
## Checks of the Studio tabs for spring physics, expressions and motions: the lists follow the document, the buttons make
## undoable edits, the timeline takes mouse events, a motion plays through the AnimationPlayer and the sliders follow.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_panels.gd
## (run `godot --headless --editor --quit` once before so the demo figure is imported)

const DIR := "user://panels_test"

var failures := 0
var checks := 0


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	DirAccess.make_dir_recursive_absolute(DIR)
	await test_panels()
	await test_tree_changes()
	await test_physics_pause()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


func test_panels() -> void:
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1200, 700)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	var tabs: Array[String] = []
	for c in studio._tabs.get_children():
		tabs.append(c.name)
	check(tabs == ["Parameters", "Key shapes", "Physics", "Chains", "Expressions", "Motions", "Notes", "Helper", "Layers", "Rig"], "the pages: %s" % str(tabs))

	# Physics
	var pp := studio.physics_panel
	check(pp._list_springs.item_count == 1 and pp._list_springs.get_item_metadata(0) == "sprout", "the spring of the demo figure is listed")
	pp._list_springs.select(0)
	pp._show_selected()
	check(is_equal_approx(pp._freq.value, 2.4) and is_equal_approx(pp._damping.value, 0.16) and pp._inputs.item_count == 3, "its values are shown")
	pp._freq.value = 5.0
	check(is_equal_approx(doc.document["physics"][0]["frequency"], 5.0), "changing the number changes the document")
	pp._freq.value = 6.0
	doc.undo()
	check(is_equal_approx(doc.document["physics"][0]["frequency"], 2.4), "one drag, one undo step")
	for i in pp._output.item_count:
		if pp._output.get_item_metadata(i) == "cheek_blush":
			pp._output.select(i)
	for i in pp._input.item_count:
		if pp._input.get_item_metadata(i) == "head_angle_y":
			pp._input.select(i)
	pp._on_add()
	await process_frame
	check(pp._list_springs.item_count == 2, "Add spring makes one: %s" % pp._status.text)
	pp._on_add()
	check(pp._status.text.begins_with("Not added") and pp._list_springs.item_count == 2, "a second spring for the same output is refused with a reason")
	pp._select_by_meta(pp._list_springs, "spring_cheek_blush")
	pp._show_selected()
	for i in pp._input.item_count:
		if pp._input.get_item_metadata(i) == "body_angle":
			pp._input.select(i)
	pp._on_add_input()
	check((doc.document["physics"][1]["inputs"] as Array).size() == 2, "Add input")
	pp._inputs.select(1)
	pp._on_remove_input()
	check((doc.document["physics"][1]["inputs"] as Array).size() == 1, "Remove input")
	pp._inputs.select(0)
	pp._on_remove_input()
	check((doc.document["physics"][1]["inputs"] as Array).size() == 1 and pp._status.text.contains("at least one"), "the last input stays")
	pp._on_try()
	check(pp._tween != null and pp._tween.is_valid(), "Try runs a short swing")
	pp._tween.kill()
	pp._on_remove()
	check(pp._list_springs.item_count == 1, "Remove")

	# Preview pace: speed, a marked section and repeating it
	var pace := studio.motion_panel
	pace._select_by_meta(pace._list_motions, "nod")
	pace._show_selected()
	var dur := float(doc.document["motions"][0]["duration"])
	pace._speed.select(1)
	pace._speed.item_selected.emit(1)
	pace._timeline.time = 0.1
	pace._mark_section(true)
	pace._timeline.time = 0.1
	pace._mark_section(false)
	check(pace._section.y - pace._section.x >= PuppeteerMotionPanel.MIN_SECTION - 0.0001 and pace._section.x >= 0.0, "an end on the start still leaves a section: %s" % str(pace._section))
	pace._timeline.time = minf(0.6, dur)
	pace._mark_section(false)
	check(is_equal_approx(pace._section.x, 0.1) and is_equal_approx(pace._section.y, minf(0.6, dur)) and pace._timeline.section == pace._section, "the section marks the playhead places and the timeline shows it")
	pace._repeat.button_pressed = true
	pace._timeline.time = 0.0
	pace._on_play()
	await process_frame
	check(pace._playing and is_equal_approx(pace._player.speed_scale, 0.5), "Play runs at half speed")
	check(absf(pace._player.current_animation_position - pace._section.x) < 0.1, "with Repeat on, Play starts at the section (%f)" % pace._player.current_animation_position)
	pace._player.seek(pace._section.y, true)
	pace._process(0.016)
	check(pace._player.current_animation_position < pace._section.y - 0.01, "at the end of the section it jumps back (%f)" % pace._player.current_animation_position)
	pace._on_play()
	pace._set_section(Vector2(-1.0, -1.0))
	check(pace._timeline.section.x < 0.0, "Clear takes the mark away")
	pace._section = Vector2(0.1, 0.4)
	pace._select_by_meta(pace._list_motions, "wave" if doc.document["motions"].size() > 3 else "nod")
	pace._show_selected()
	pace._speed.select(0)

	# Expressions
	var ep := studio.expression_panel
	check(ep._list_expr.item_count == 3, "three expressions of the demo figure")
	ep._name_edit.text = "shy one"
	ep._on_add()
	check(ep._list_expr.item_count == 4 and ep._selected_meta(ep._list_expr) == "shy_one", "Add makes the name usable and selects it")
	studio._sliders["cheek_blush"].value = 0.9
	studio._sliders["mouth_smile"].value = 0.5
	ep._on_capture()
	check(ep._entries.item_count >= 2, "Set from sliders fills the entries (%d)" % ep._entries.item_count)
	ep._on_show()
	check(studio.view.figure.expression == "shy_one", "Show applies it on the figure")
	ep._on_hide()
	check(studio.view.figure.expression == "", "Hide")
	ep._entries.select(0)
	var first_param := ep._selected_meta(ep._entries)
	var n := ep._entries.item_count
	ep._on_remove_entry()
	check(ep._entries.item_count == n - 1 and first_param != "", "Remove entry")
	ep._on_remove()
	check(ep._list_expr.item_count == 3, "Remove")

	# Motions (sliders back to their defaults first)
	for p: Dictionary in doc.document["parameters"]:
		(studio._sliders[String(p["id"])] as HSlider).value = float(p["default"])
	var mp := studio.motion_panel
	check(mp._list_motions.item_count == 3, "three motions of the demo figure")
	mp._name_edit.text = "wave"
	mp._on_add()
	check(mp._selected_meta(mp._list_motions) == "wave", "Add selects the new motion")
	studio._sliders["head_angle_z"].value = 0.0
	mp._timeline.time = 0.0
	mp._on_key_here()
	check(doc.document["motions"][3]["curves"].is_empty(), "nothing away from its default: no keys")
	studio._sliders["head_angle_z"].value = 15.0
	mp._timeline.time = 1.0
	mp._on_key_here()
	check((doc.document["motions"][3]["curves"] as Array).size() == 1, "a moved slider makes a curve: %s" % mp._status.text)
	studio._sliders["head_angle_z"].value = -15.0
	mp._timeline.time = 2.0
	mp._on_key_here()
	check((doc.document["motions"][3]["curves"][0]["keys"] as Array).size() == 2 and mp._curves.item_count == 1, "second key; the list shows the curve")
	var curve_param := String(doc.document["motions"][3]["curves"][0]["param"])
	var shown_name := String(doc.find_parameter(curve_param).get("name", curve_param))
	check(mp._curves.get_item_text(0).begins_with(shown_name) and mp._curves.get_item_icon(0) != null, "the curve list shows the slider name and a colour dot: %s" % mp._curves.get_item_text(0))
	check(PuppeteerTimelineView.color_of(curve_param) != PuppeteerTimelineView.color_of(curve_param + "x"), "other sliders get other colors")
	mp.show_ids = true
	mp.refresh()
	check(shown_name == curve_param or mp._curves.get_item_text(0).contains("(%s)" % curve_param), "Advanced adds the raw id")
	mp.show_ids = false
	mp.refresh()
	mp._timeline.size = Vector2(300, 110)
	mp._timeline.set_motion(doc.document["motions"][3], mp._ranges())
	# mouse on the timeline moves the playhead and the figure
	var click := InputEventMouseButton.new()
	click.button_index = MOUSE_BUTTON_LEFT
	click.pressed = true
	click.position = Vector2(PuppeteerTimelineView.MARGIN + (300 - 2 * PuppeteerTimelineView.MARGIN) * 0.5, 50)
	mp._timeline._gui_input(click)
	check(absf(mp._timeline.time - 1.0) < 0.02, "a click on the timeline sets the playhead: %f" % mp._timeline.time)
	check(absf((studio._sliders["head_angle_z"] as HSlider).value - 15.0) < 0.5, "and the sliders show the motion at that time: %f" % (studio._sliders["head_angle_z"] as HSlider).value)
	mp._length.value = 3.0
	check(is_equal_approx(doc.document["motions"][3]["duration"], 3.0), "length")
	mp._loop.button_pressed = true
	check(doc.document["motions"][3]["loop"] == true, "loop")
	mp._curves.select(0)
	mp._interp.select(1)
	mp._interp.item_selected.emit(1)
	check(doc.document["motions"][3]["curves"][0]["interp"] == "smooth", "interpolation")
	# play through the AnimationPlayer
	mp._timeline.time = 0.0
	mp._on_play()
	check(mp._playing and mp._player.get_parent() == studio.view and mp._player.is_playing(), "Play starts an AnimationPlayer in the view")
	mp._player.seek(1.0, true)
	mp._player.pause()
	await process_frame
	check(absf(float(studio.view.figure.get("parameters/head_angle_z")) - 15.0) < 0.5, "the figure follows the AnimationPlayer: %f" % float(studio.view.figure.get("parameters/head_angle_z")))
	check(absf((studio._sliders["head_angle_z"] as HSlider).value - 15.0) < 0.5, "and so does the slider")
	mp._on_play()
	check(not mp._playing and mp._play.text == "Play", "Play again stops")
	# save as an animation resource
	var path := DIR + "/wave.tres"
	check(mp.save_animation(path), "Save as Animation")
	var anim := load(path) as Animation
	check(anim != null and anim.get_track_count() == 1 and String(anim.track_get_path(0)) == ".:parameters/head_angle_z" and anim.loop_mode == Animation.LOOP_LINEAR, "the saved animation: %s" % str(anim))
	mp._on_remove_curve()
	check(mp._curves.item_count == 0, "Remove curve")
	mp._on_remove()
	check(mp._list_motions.item_count == 3, "Remove motion")

	# removing a slider cleans up what refers to it
	var d2 := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	d2.remove_parameter("head_angle_x")
	check(d2.validate().is_empty(), "removing a slider leaves no dangling reference: %s" % str(d2.validate()))
	var rest := 0
	for p: Dictionary in d2.document["physics"]:
		for i: Dictionary in p["inputs"]:
			rest += 1 if String(i["param"]) == "head_angle_x" else 0
	check(rest == 0 and not d2.document["standard"].values().has("head_angle_x"), "springs and the standard map no longer name it")
	studio.queue_free()
	await process_frame


## The editor takes the Studio (and so its panels) out of the tree and puts it back, for example at start-up. Nothing may break.
func test_tree_changes() -> void:
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1200, 700)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	var mp := studio.motion_panel
	mp.refresh()
	mp._select_by_meta(mp._list_motions, "nod")
	mp._show_selected()
	# the whole Studio out of the tree and back, twice
	for round in 2:
		root.remove_child(studio)
		await process_frame
		root.add_child(studio)
		await process_frame
	mp._on_play()
	check(mp._playing and mp._player != null and mp._player.get_parent() == studio.view and mp._player.is_playing(), "Play works after the Studio was taken out of the tree and put back")
	# taken out while playing: the preview stops and Play works again
	root.remove_child(studio)
	check(not mp._playing and mp._play.text == "Play", "taking the panel out of the tree stops the preview")
	root.add_child(studio)
	await process_frame
	mp._on_play()
	check(mp._playing and mp._player.is_playing(), "and Play starts it again")
	mp._on_play()
	# changing the tab stops the preview (it must not go on in a hidden tab)
	mp._on_play()
	check(mp._playing, "playing before the tab change")
	studio._tabs.current_tab = 2
	check(not mp._playing and not mp._player.is_playing() and mp._play.text == "Play", "opening another tab stops the preview")
	studio._tabs.current_tab = studio._tabs.get_tab_idx_from_control(mp.get_parent())
	mp._on_play()
	check(mp._playing, "and Play works again when the tab is back")
	studio.set_document(PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet"))
	check(not mp._playing, "loading another figure stops the preview")
	# only the motion panel's tab page out and back
	var page := mp.get_parent()
	var tabs := page.get_parent()
	tabs.remove_child(page)
	await process_frame
	tabs.add_child(page)
	await process_frame
	mp._on_play()
	check(mp._playing, "Play works after only its tab page was taken out and put back")
	mp._on_play()
	# a player that is gone is made again
	mp._player.queue_free()
	await process_frame
	mp._on_play()
	check(mp._playing and is_instance_valid(mp._player), "a freed preview player is made again")
	mp._on_play()
	# the timers go on after the round trip
	var counts := [0, 0]
	studio._timer.wait_time = 0.15
	studio._timer.timeout.connect(func() -> void: counts[0] += 1)
	studio.helper_panel._timer.wait_time = 0.15
	studio.helper_panel._timer.timeout.connect(func() -> void: counts[1] += 1)
	studio._timer.start()
	studio.helper_panel._timer.start()
	root.remove_child(studio)
	await process_frame
	root.add_child(studio)
	await create_timer(0.6).timeout
	check(counts[0] > 0 and counts[1] > 0, "the Studio's and the helper's timers still run after a round trip: %s" % str(counts))
	studio.queue_free()
	await process_frame


## The springs rest while the Key shapes tab is open (a point on a leaf would swing away from the mouse), and swing again elsewhere.
func test_physics_pause() -> void:
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1200, 700)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	var fig := studio.view.figure
	var swing := func(target: float) -> float:
		fig.set_parameter("head_angle_x", 0.0)
		for i in 10:
			await process_frame
		fig.set_parameter("head_angle_x", target)
		var most := 0.0
		var until := Time.get_ticks_msec() + 700
		while Time.get_ticks_msec() < until:
			await process_frame
			most = maxf(most, absf((fig.get_backend() as PuppeteerRuntime).get_effective_parameter("sprout_sway")))
		return most
	studio._tabs.current_tab = 0
	check(fig.physics_enabled, "physics runs on the Parameters tab")
	var moving: float = await swing.call(25.0)
	check(moving > 0.02, "and the leaf swings: %f" % moving)
	studio._tabs.current_tab = 1
	check(not fig.physics_enabled, "physics is paused on the Key shapes tab")
	var still: float = await swing.call(-25.0)
	check(still < 0.0001, "the leaf does not swing there: %f" % still)
	doc.add_note("x", Vector2.ZERO, "", {})
	await process_frame
	check(not fig.physics_enabled, "and stays paused when the figure is rebuilt")
	studio._tabs.current_tab = 2
	check(fig.physics_enabled, "physics runs again on the Physics tab")
	var again: float = await swing.call(25.0)
	check(again > 0.02, "and the leaf swings again: %f" % again)
	studio.queue_free()
	await process_frame
