extends SceneTree
## Checks of the editing of spring physics, expressions and motions (document level, undo, the Godot animation made from
## a motion, and that an AnimationPlayer playing it moves the figure like the motion's curves).
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_anim.gd
## (run `godot --headless --editor --quit` once before so the demo figure is imported)

var failures := 0
var checks := 0


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	test_physics()
	test_expressions()
	test_motions()
	await test_animation()
	test_validation()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


func pomi() -> PuppeteerDocument:
	var errors := []
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet", errors)
	check(doc != null, "the demo figure opens: %s" % str(errors))
	return doc


func test_physics() -> void:
	var doc := pomi()
	var before := (doc.document["physics"] as Array).size()
	check(not doc.add_spring("sprout", [{"param": "head_angle_x", "weight": 1.0}], "cheek_blush", 1.0), "an id that exists is refused")
	check(not doc.add_spring("s2", [{"param": "head_angle_x", "weight": 1.0}], "sprout_sway", 1.0), "a slider that is already an output is refused")
	check(not doc.add_spring("s2", [{"param": "sprout_sway", "weight": 1.0}], "cheek_blush", 1.0), "an output slider as input is refused (no feedback)")
	check(not doc.add_spring("s2", [{"param": "head_angle_x", "weight": 1.0}], "head_angle_x", 1.0), "input equal to output is refused")
	check(not doc.add_spring("s2", [{"param": "nope", "weight": 1.0}], "cheek_blush", 1.0), "an unknown slider is refused")
	check(not doc.add_spring("s2", [], "cheek_blush", 1.0), "a spring needs an input")
	check((doc.document["physics"] as Array).size() == before and not doc.can_undo(), "refused edits change nothing and make no undo step")
	check(doc.add_spring("blush", [{"param": "head_angle_y", "weight": 0.5}], "cheek_blush", 0.4, 2.0, 0.5), "a spring is added")
	check((doc.document["physics"] as Array).size() == before + 1 and doc.can_undo() and doc.is_dirty(), "one undoable step")
	check(not doc.add_spring("blush2", [{"param": "head_angle_z", "weight": 1.0}], "cheek_blush", 0.4), "one spring per output slider")
	check(doc.set_spring_value("blush", "frequency", 99.0) and is_equal_approx(doc.document["physics"][before]["frequency"], 30.0), "frequency is limited")
	check(doc.set_spring_value("blush", "damping_ratio", 0.9) and doc.set_spring_value("blush", "kick", 2.0) and doc.set_spring_value("blush", "scale", -0.7), "other fields")
	check(is_equal_approx(doc.document["physics"][before]["output"]["scale"], -0.7), "scale lives in the output")
	check(not doc.set_spring_value("blush", "damping_ratio", 0.9) and not doc.set_spring_value("blush", "mass", 3.0) and not doc.set_spring_value("none", "kick", 1.0), "no change or unknown field: refused")
	check(doc.set_spring_input_weight("blush", "head_angle_y", 1.5) and is_equal_approx(doc.document["physics"][before]["inputs"][0]["weight"], 1.5), "input weight")
	check(not doc.set_spring_input_weight("blush", "head_angle_x", 1.0), "weight of a slider that is no input")
	# merged drag: many changes, one undo step
	var steps := 0
	for v in [0.5, 0.6, 0.7]:
		doc.set_spring_value("blush", "frequency", v * 4.0, "spring_freq")
	doc.undo()
	check(is_equal_approx(doc.document["physics"][before]["frequency"], 30.0), "dragging a value merges into one undo step")
	check(doc.remove_spring("blush") and (doc.document["physics"] as Array).size() == before, "remove")
	doc.undo()
	check((doc.document["physics"] as Array).size() == before + 1, "undo brings it back")
	check(not doc.remove_spring("zzz"), "remove an unknown spring")
	check(doc.validate().is_empty(), "the figure still validates: %s" % str(doc.validate()))
	# the runtime runs a new spring
	var fig := PuppeteerFigure.new()
	fig.data = doc.make_figure_data()
	root.add_child(fig)
	var rt := fig.get_backend() as PuppeteerRuntime
	rt.advance(1.0 / 60.0)
	var rest := rt.get_effective_parameter("cheek_blush")
	fig.set("parameters/head_angle_y", 30.0)
	var peak := 0.0
	for i in 60:
		rt.advance(1.0 / 60.0)
		peak = maxf(peak, absf(rt.get_effective_parameter("cheek_blush") - rest))
	check(peak > 0.05, "the new spring moves its output slider when the head moves (%f)" % peak)
	fig.queue_free()


func test_expressions() -> void:
	var doc := pomi()
	var before := (doc.document["expressions"] as Array).size()
	check(not doc.add_expression("happy") and not doc.add_expression(""), "duplicate and empty ids are refused")
	check(doc.add_expression("shy", 0.5), "add an expression")
	check(doc.set_expression_entry("shy", "cheek_blush", "add", 0.8), "an entry")
	check(doc.set_expression_entry("shy", "mouth_smile", "overwrite", 0.3), "a second entry")
	check(doc.set_expression_entry("shy", "cheek_blush", "overwrite", 1.0), "an entry is replaced, not repeated")
	var e: Dictionary = doc.document["expressions"][before]
	check((e["entries"] as Array).size() == 2 and e["entries"][0]["blend"] == "overwrite", "two entries after the change")
	check(not doc.set_expression_entry("shy", "cheek_blush", "overwrite", 1.0), "same value: no step")
	check(not doc.set_expression_entry("shy", "nope", "add", 1.0) and not doc.set_expression_entry("shy", "cheek_blush", "mix", 1.0) and not doc.set_expression_entry("none", "cheek_blush", "add", 1.0), "unknown slider, blend or expression")
	check(doc.set_expression_fade("shy", 99.0) and is_equal_approx(doc.document["expressions"][before]["fade"], 10.0), "fade is limited")
	check(doc.remove_expression_entry("shy", "mouth_smile") and (doc.document["expressions"][before]["entries"] as Array).size() == 1, "remove an entry")
	# capture from sliders: entries are the differences to the defaults
	var values := {"head_angle_x": 0.0, "mouth_smile": 0.6, "cheek_blush": 0.5, "eye_open_left": 1.0}
	var def_smile := float(doc.find_parameter("mouth_smile")["default"])
	check(doc.capture_expression("shy", values), "capture from slider values")
	e = doc.document["expressions"][before]
	var smile := {}
	for en: Dictionary in e["entries"]:
		smile[en["param"]] = en
	check(smile.has("mouth_smile") and is_equal_approx(smile["mouth_smile"]["value"], 0.6 - def_smile) and smile["mouth_smile"]["blend"] == "add", "the entry is the difference to the default")
	check(not smile.has("head_angle_x"), "a slider at its default makes no entry")
	check(not doc.capture_expression("shy", values), "capturing the same again changes nothing")
	# the runtime blends it in
	var fig := PuppeteerFigure.new()
	fig.data = doc.make_figure_data()
	root.add_child(fig)
	check("shy" in fig.get_backend().get_expressions(), "the figure knows the new expression")
	fig.queue_free()
	check(doc.remove_expression("shy") and (doc.document["expressions"] as Array).size() == before, "remove the expression")
	check(not doc.remove_expression("shy"), "again")
	check(doc.validate().is_empty(), "validates: %s" % str(doc.validate()))


func test_motions() -> void:
	var doc := pomi()
	var before := (doc.document["motions"] as Array).size()
	check(not doc.add_motion("idle") and not doc.add_motion("x", 0.0), "duplicate id and zero length are refused")
	check(doc.add_motion("wave", 2.0, false), "add a motion")
	check(doc.set_motion_key("wave", "head_angle_z", 0.0, 0.0) and doc.set_motion_key("wave", "head_angle_z", 1.0, 20.0) and doc.set_motion_key("wave", "head_angle_z", 2.0, 0.0), "keys")
	check(doc.set_motion_key("wave", "head_angle_z", 0.5, 5.0), "a key in the middle")
	var m: Dictionary = doc.document["motions"][before]
	var times := []
	for k: Array in m["curves"][0]["keys"]:
		times.append(k[0])
	check(times == [0.0, 0.5, 1.0, 2.0], "keys stay in time order: %s" % str(times))
	check(doc.set_motion_key("wave", "head_angle_z", 0.5004, 6.0) and (doc.document["motions"][before]["curves"][0]["keys"] as Array).size() == 4, "a key within 1 ms is replaced")
	check(not doc.set_motion_key("wave", "head_angle_z", 0.5, 6.0), "same value: no step")
	check(doc.set_motion_key("wave", "head_angle_z", 1.5, 999.0) and is_equal_approx(doc.document["motions"][before]["curves"][0]["keys"][3][1], float(doc.find_parameter("head_angle_z")["max"])), "values stay in the slider's range")
	check(doc.set_motion_key("wave", "head_angle_z", 3.0, 0.0) and is_equal_approx(doc.document["motions"][before]["duration"], 3.0), "a key past the end makes the motion longer")
	check(not doc.set_motion_value("wave", "duration", 0.5) and is_equal_approx(doc.document["motions"][before]["duration"], 3.0), "the duration cannot be shorter than the last key")
	check(doc.set_motion_value("wave", "duration", 4.0) and doc.set_motion_value("wave", "loop", 1.0) and doc.document["motions"][before]["loop"], "duration and loop")
	check(doc.set_motion_value("wave", "fade_in", 99.0) and is_equal_approx(doc.document["motions"][before]["fade_in"], 4.0), "fade is limited to the length")
	check(not doc.set_motion_key("wave", "nope", 1.0, 1.0) and not doc.set_motion_key("none", "head_angle_z", 1.0, 1.0) and not doc.set_motion_key("wave", "head_angle_z", -1.0, 1.0), "unknown slider, motion, negative time")
	check(doc.set_curve_interp("wave", "head_angle_z", "smooth") and not doc.set_curve_interp("wave", "head_angle_z", "smooth") and not doc.set_curve_interp("wave", "head_angle_z", "cubic"), "interpolation")
	# sampling like the runtime
	var mm: Dictionary = doc.document["motions"][before]
	var lin := PuppeteerAnimEdits.sample(mm, "head_angle_z", 0.25)
	check(lin > 0.0 and lin < 6.0, "sample between keys (smooth): %f" % lin)
	check(PuppeteerAnimEdits.sample(mm, "head_angle_z", -5.0) == 0.0 and is_equal_approx(PuppeteerAnimEdits.sample(mm, "head_angle_z", 99.0), 0.0), "sample outside the keys holds the ends")
	check(PuppeteerAnimEdits.sample(mm, "eye_open_left", 0.5) == -INF, "no curve gives -INF")
	# capture keys from sliders
	var vals := {}
	for p: Dictionary in doc.document["parameters"]:
		vals[p["id"]] = p["default"]
	vals["eye_open_left"] = 0.0
	vals["head_angle_z"] = 12.0
	check(doc.capture_motion_keys("wave", 1.5, vals), "key all sliders that matter at one time")
	mm = doc.document["motions"][before]
	var curves := {}
	for c: Dictionary in mm["curves"]:
		curves[c["param"]] = c
	check(curves.has("eye_open_left") and curves.has("head_angle_z") and curves.size() == 2, "only moved sliders and sliders that already have a curve get a key: %s" % str(curves.keys()))
	check(doc.remove_motion_key("wave", "eye_open_left", 0) and not curves.has("x") and not doc.remove_motion_key("wave", "eye_open_left", 0), "removing the last key removes the curve")
	check(doc.remove_motion_curve("wave", "head_angle_z") and (doc.document["motions"][before]["curves"] as Array).is_empty(), "remove a curve")
	check(doc.remove_motion("wave") and (doc.document["motions"] as Array).size() == before and doc.validate().is_empty(), "remove the motion")
	doc.undo()
	doc.undo()
	check(doc.validate().is_empty(), "undo keeps it valid")


func test_animation() -> void:
	var doc := pomi()
	doc.add_motion("sway", 2.0, true)
	doc.set_motion_key("sway", "head_angle_x", 0.0, -10.0)
	doc.set_motion_key("sway", "head_angle_x", 1.0, 10.0)
	doc.set_motion_key("sway", "head_angle_x", 2.0, -10.0)
	doc.set_motion_key("sway", "mouth_open", 0.0, 0.0)
	doc.set_motion_key("sway", "mouth_open", 2.0, 1.0)
	doc.set_curve_interp("sway", "mouth_open", "smooth")
	var anim := doc.motion_animation("sway")
	check(anim != null and is_equal_approx(anim.length, 2.0) and anim.loop_mode == Animation.LOOP_LINEAR and anim.get_track_count() == 2, "an animation with a track per curve, looping")
	check(String(anim.track_get_path(0)) == ".:parameters/head_angle_x", "track path: %s" % String(anim.track_get_path(0)))
	check(doc.motion_animation("none") == null, "no such motion")
	check(anim.track_get_key_count(1) > 3, "smooth curves are written as steps")
	# an AnimationPlayer drives the figure
	var fig := PuppeteerFigure.new()
	fig.data = doc.make_figure_data()
	fig.name = "Figure"
	var holder := Node.new()
	root.add_child(holder)
	holder.add_child(fig)
	var player := AnimationPlayer.new()
	holder.add_child(player)
	var lib := AnimationLibrary.new()
	lib.add_animation("sway", doc.motion_animation("sway", NodePath("Figure")))
	player.add_animation_library("", lib)
	fig.auto_blink = false
	fig.auto_breath = false
	player.play("sway")
	player.pause()
	player.seek(1.0, true)
	await process_frame
	check(is_equal_approx(float(fig.get("parameters/head_angle_x")), 10.0), "the AnimationPlayer sets the slider: %s" % str(fig.get("parameters/head_angle_x")))
	player.seek(0.25, true)
	var want := PuppeteerAnimEdits.sample(doc.document["motions"][(doc.document["motions"] as Array).size() - 1], "mouth_open", 0.25)
	check(absf(float(fig.get("parameters/mouth_open")) - want) < 0.005, "smooth curve within 0.5%%: %f vs %f" % [float(fig.get("parameters/mouth_open")), want])
	holder.queue_free()
	await process_frame


func test_validation() -> void:
	var doc := pomi()
	var bad: Dictionary = doc.document.duplicate(true)
	bad["motions"].append({"id": "idle", "curves": []})
	check(not PuppeteerFigureData.validate(bad).is_empty(), "a repeated motion id is reported")
	bad = doc.document.duplicate(true)
	bad["expressions"][0]["entries"].append({"param": "nope", "blend": "add", "value": 1.0})
	check(not PuppeteerFigureData.validate(bad).is_empty(), "an expression for an unknown slider is reported")
	bad = doc.document.duplicate(true)
	bad["motions"][0]["curves"][0]["keys"] = [[1.0, 0.0], [0.5, 1.0]]
	check(not PuppeteerFigureData.validate(bad).is_empty(), "keys out of order are reported")
	bad = doc.document.duplicate(true)
	bad["physics"][0]["output"]["param"] = "nope"
	check(not PuppeteerFigureData.validate(bad).is_empty(), "a spring with an unknown output is reported")
	check(PuppeteerFigureData.validate(doc.document).is_empty(), "the demo figure is fine")
