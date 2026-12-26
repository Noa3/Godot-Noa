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
	check(tabs == ["Parameters", "Key shapes", "Physics", "Expressions", "Motions", "Notes", "Helper"], "the tabs: %s" % str(tabs))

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
