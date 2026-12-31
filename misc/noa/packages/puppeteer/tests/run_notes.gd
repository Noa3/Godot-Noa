extends SceneTree
## Checks of the pinned notes: the data functions, the brief, undo, saving and loading, that an import leaves the notes out of
## the game's figure, and the Studio tab with a mouse click on the view.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_notes.gd
## (run `godot --headless --editor --quit` once before so the demo figure is imported)

const DIR := "user://notes_test"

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
	test_data()
	test_span_and_arrow()
	test_document()
	test_import()
	await test_studio()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


func pomi() -> PuppeteerDocument:
	return PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")


func test_data() -> void:
	var doc := pomi().document.duplicate(true)
	var id := PuppeteerNotes.add_note(doc, "The eyelid sticks out", Vector2(12.345, -40.0), "lash_l", {"eye_open_left": 0.2, "head_angle_x": 0.0, "mouth_open": 0.0, "nope": 5.0})
	check(id == "note_1", "first id")
	var n := PuppeteerNotes.find(doc, id)
	check(n["pose"].size() == 1 and is_equal_approx(n["pose"]["eye_open_left"], 0.2), "only sliders away from their defaults are kept: %s" % str(n["pose"]))
	check(is_equal_approx(n["point"][0], 12.35) and n["node"] == "lash_l" and not n["done"] and not n.has("motion"), "place, layer, flags")
	check(PuppeteerNotes.add_note(doc, "x", Vector2(INF, 0), "", {}) == "", "a point that is not finite is refused")
	var id2 := PuppeteerNotes.add_note(doc, "Smile too wide", Vector2(0, 30), "", {"mouth_smile": 1.0}, {"id": "nod", "time": 0.4})
	check(id2 == "note_2" and PuppeteerNotes.find(doc, id2)["motion"]["id"] == "nod", "second note with a paused motion")
	check(PuppeteerNotes.set_text(doc, id, "The eyelid sticks out when she looks down") and not PuppeteerNotes.set_text(doc, id, "The eyelid sticks out when she looks down") and not PuppeteerNotes.set_text(doc, "zzz", "a"), "text")
	check(PuppeteerNotes.move_note(doc, id, Vector2(1, 2), "head") and PuppeteerNotes.find(doc, id)["node"] == "head", "move")
	check(PuppeteerNotes.number_of(doc, id2) == 2 and PuppeteerNotes.number_of(doc, "zzz") == 0, "numbers follow the order")
	var full := PuppeteerNotes.full_pose(doc, PuppeteerNotes.find(doc, id))
	check(full.size() == doc["parameters"].size() and is_equal_approx(full["eye_open_left"], 0.2) and is_equal_approx(full["mouth_open"], 0.0), "full pose has every slider, unnamed ones at default")
	var text := PuppeteerNotes.brief(doc, "pomi")
	check(text.contains("## 1. open") and text.contains("## 2. open") and text.contains("The eyelid sticks out when she looks down") and text.contains("layer `head`"), "the brief lists the notes")
	check(text.contains("eye_open_left = 0.2") and text.contains("`nod` paused at 0.4 s") and text.contains("all sliders at their defaults") == false, "pose and motion in the brief")
	check(PuppeteerNotes.set_done(doc, id, true) and not PuppeteerNotes.set_done(doc, id, true), "done")
	text = PuppeteerNotes.brief(doc, "pomi")
	check(not text.contains("The eyelid") and text.contains("## 2. open"), "done notes are left out of the brief, numbers stay")
	check(PuppeteerNotes.brief(doc, "pomi", false).contains("(done)"), "all notes on request")
	check(PuppeteerNotes.remove_note(doc, id) and PuppeteerNotes.remove_note(doc, id2) and not PuppeteerNotes.remove_note(doc, id2), "remove")
	check(PuppeteerNotes.brief(doc, "pomi").contains("There are no open notes."), "empty brief says so")


func test_span_and_arrow() -> void:
	var doc := pomi().document.duplicate(true)
	var a := PuppeteerNotes.add_note(doc, "Blink sticks", Vector2(0, -30), "lash_l", {}, {"id": "nod", "time": 0.4})
	var b := PuppeteerNotes.add_note(doc, "Smile too low", Vector2(0, 30), "", {})
	check(PuppeteerNotes.set_until(doc, a, 0.9) and is_equal_approx(PuppeteerNotes.find(doc, a)["motion"]["until"], 0.9), "a note on a motion covers a stretch")
	check(not PuppeteerNotes.set_until(doc, a, 0.9), "the same end again changes nothing")
	check(not PuppeteerNotes.set_until(doc, b, 2.0), "a note without a motion has no stretch")
	check(PuppeteerNotes.set_until(doc, a, 0.3) and not PuppeteerNotes.find(doc, a)["motion"].has("until"), "an end before the start takes it away")
	PuppeteerNotes.set_until(doc, a, 1.25)
	check(PuppeteerNotes.set_arrow(doc, b, Vector2(0, 10)) and PuppeteerNotes.find(doc, b)["arrow"] == [0.0, 10.0], "an arrow")
	check(not PuppeteerNotes.set_arrow(doc, b, Vector2(0, 10)) and not PuppeteerNotes.set_arrow(doc, b, Vector2(0.2, 30.2)) and not PuppeteerNotes.set_arrow(doc, b, Vector2(INF, 0)), "the same, a tiny and a non-finite arrow are refused")
	var text := PuppeteerNotes.brief(doc, "pomi")
	check(text.contains("`nod` from 0.4 s to 1.25 s") and text.contains("Direction: the arrow ends at (0.0, 10.0), that is 0.0 units right and 20.0 units up"), "the brief says the stretch and the direction: %s" % text)
	check(PuppeteerNotes.set_arrow(doc, b, Vector2.INF) and not PuppeteerNotes.find(doc, b).has("arrow") and not PuppeteerNotes.set_arrow(doc, b, Vector2.INF), "the arrow can be taken away")
	check(PuppeteerNotes.fixed_lines(doc).is_empty(), "no fixed notes, no fixed section")
	PuppeteerNotes.set_done(doc, a, true)
	var fixed := "\n".join(PuppeteerNotes.fixed_lines(doc))
	check(fixed.contains("## Notes that are fixed") and fixed.contains("Note 1: Blink sticks") and fixed.contains("Keep that result"), "a done note becomes a keep-it line for the next request: %s" % fixed)
	# through the document: one undo step each
	var d := pomi()
	var id := d.add_note("x", Vector2(5, 5), "", {}, {"id": "nod", "time": 0.2})
	check(d.set_note_until(id, 0.8) and d.set_note_arrow(id, Vector2(30, 5)), "document edits")
	d.undo()
	check(not d.document["notes"][0].has("arrow") and d.document["notes"][0]["motion"].has("until"), "one undo takes the arrow back")
	d.undo()
	check(not d.document["notes"][0]["motion"].has("until"), "and one the stretch")


func test_document() -> void:
	var doc := pomi()
	var id := doc.add_note("one", Vector2(5, 5), "head", {"mouth_smile": 0.5})
	check(id != "" and doc.can_undo() and doc.is_dirty(), "a note is one undoable step")
	doc.set_note_text(id, "tw", "t")
	doc.set_note_text(id, "two", "t")
	doc.set_note_text(id, "two!", "t")
	doc.undo()
	check(PuppeteerNotes.find(doc.document, id)["text"] == "one", "typing merges into one step")
	doc.redo()
	check(PuppeteerNotes.find(doc.document, id)["text"] == "two!", "redo")
	check(doc.validate().is_empty(), "notes do not disturb validation")
	doc.path = DIR + "/n.puppet"
	check(doc.save(DIR + "/n.puppet") == OK, "save")
	var back := PuppeteerDocument.load_file(DIR + "/n.puppet")
	check(back != null and back.document["notes"].size() == 1 and back.document["notes"][0]["text"] == "two!" and back.document["notes"][0]["pose"]["mouth_smile"] == 0.5, "notes survive saving and loading")


func test_import() -> void:
	var doc := pomi()
	doc.add_note("hello", Vector2.ZERO, "", {})
	doc.path = DIR + "/imp.puppet"
	doc.save(DIR + "/imp.puppet")
	var data := PuppeteerFigureData.from_file(DIR + "/imp.puppet", [], false)
	check(data != null and not data.document.has("notes") and data.document.has("nodes"), "the figure data for the game has no notes")
	var kept := PuppeteerFigureData.from_file(DIR + "/imp.puppet")
	check(kept != null and kept.document["notes"].size() == 1, "the Studio's way of reading keeps them")
	var importer_text := FileAccess.get_file_as_string("res://addons/puppeteer/editor/figure_import_plugin.gd")
	check(importer_text.contains("from_file(source_file, errors, false)"), "the importer reads without notes")
	return


func test_studio() -> void:
	var doc := pomi()
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1200, 700)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	await process_frame
	var np := studio.notes_panel
	check(np.name == "Notes" and np.get_parent() is ScrollContainer, "the Notes tab exists")
	studio.view.zoom = 1.0
	studio.view.pan = Vector2(300, 300)
	studio.view._apply_view()
	studio._sliders["eye_open_left"].value = 0.3
	np._pin_button.button_pressed = true
	check(studio.view.pin_mode, "the button turns pin mode on")
	var click := InputEventMouseButton.new()
	click.button_index = MOUSE_BUTTON_LEFT
	click.pressed = true
	click.position = studio.view.figure_to_screen(Vector2(0, -20))
	studio.view._gui_input(click)
	await process_frame
	var notes: Array = doc.document.get("notes", [])
	check(notes.size() == 1 and not np._pin_button.button_pressed and not studio.view.pin_mode, "a click in pin mode pins a note and ends the mode")
	check(notes.size() == 1 and absf(notes[0]["point"][0]) < 1.0 and absf(notes[0]["point"][1] + 20.0) < 1.0, "at the clicked place: %s" % str(notes[0]["point"]))
	check(notes.size() == 1 and notes[0]["node"] != "" and is_equal_approx(notes[0]["pose"]["eye_open_left"], 0.3), "with the layer under it and the pose")
	check(studio.view.pins.size() == 1 and studio.view.pins[0]["number"] == 1, "the view shows the pin")
	np._text.text = "Eye should close more"
	np._text.text_changed.emit()
	check(doc.document["notes"][0]["text"] == "Eye should close more" and np._list_notes.get_item_text(0).contains("Eye should close more"), "typing changes the note and the list")
	# another pose, then select the note: sliders go back
	studio._sliders["eye_open_left"].value = 1.0
	studio._sliders["mouth_smile"].value = 0.7
	np._list_notes.select(0)
	np._list_notes.item_selected.emit(0)
	check(is_equal_approx((studio._sliders["eye_open_left"] as HSlider).value, 0.3) and is_equal_approx((studio._sliders["mouth_smile"] as HSlider).value, float(doc.find_parameter("mouth_smile")["default"])), "selecting a note brings the pose back")
	# click on the pin selects it (and does not make a second note)
	click.position = studio.view.figure_to_screen(Vector2(float(notes[0]["point"][0]), float(notes[0]["point"][1]))) + Vector2(3, 2)
	studio.view.pin_mode = true
	studio.view._gui_input(click)
	check(doc.document["notes"].size() == 1, "a click on a pin makes no new note")
	studio.view.pin_mode = false
	np._done.button_pressed = true
	check(doc.document["notes"][0]["done"] == true and studio.view.pins[0]["done"] == true, "done is shown on the pin")
	# arrow mode: the next click sets the arrow of the selected note
	np._arrow_button.button_pressed = true
	check(studio.view.arrow_mode, "the Draw arrow button turns arrow mode on")
	click.position = studio.view.figure_to_screen(Vector2(40, -20))
	studio.view._gui_input(click)
	check(doc.document["notes"][0].has("arrow") and not studio.view.arrow_mode and not np._arrow_button.button_pressed, "a click in arrow mode sets the arrow and ends the mode")
	check(studio.view.pins[0]["arrow"] is Vector2 and studio.view.pins[0]["arrow"] != Vector2.INF, "the view draws it")
	check(not np._until.editable, "no stretch for a note without a motion")
	var path := DIR + "/brief.md"
	check(np.write_brief(path), "write the brief")
	check(FileAccess.get_file_as_string(path).contains("There are no open notes."), "a done note is not in the brief")
	np._done.button_pressed = false
	np.write_brief(path)
	check(FileAccess.get_file_as_string(path).contains("Eye should close more") and FileAccess.get_file_as_string(path).contains("eye_open_left = 0.3"), "the brief has the text and the pose")
	np._on_remove()
	check(doc.document["notes"].is_empty() and studio.view.pins.is_empty() and np._list_notes.item_count == 0, "remove")
	doc.undo()
	check(studio.view.pins.size() == 1, "undo brings the pin back")
	studio.queue_free()
	await process_frame
