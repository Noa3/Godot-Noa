extends SceneTree
## Checks of the Puppeteer Studio without a person: the document with its undo history, the window built from it, mouse
## events fed to the view, and the PSD watcher.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_studio.gd
## (run `godot --headless --editor --quit` once before so the demo figure is imported)

const DIR := "user://studio_test"

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	DirAccess.make_dir_recursive_absolute(DIR)
	test_document()
	await test_window()
	await test_psd_watcher()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func test_document() -> void:
	var errors := []
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet", errors)
	check(doc != null, "the demo figure opens: %s" % str(errors))
	if doc == null:
		return
	check(doc.validate().is_empty(), "it validates: %s" % str(doc.validate()))
	check(doc.images.size() == 1 and doc.images[0].get_width() > 0, "its picture is loaded")
	check(not doc.is_dirty() and not doc.can_undo(), "a fresh document is clean")
	var mesh_id := ""
	for n: Dictionary in doc.document["nodes"]:
		if n["type"] == "mesh":
			mesh_id = n["id"]
			break
	var changes := []
	doc.changed.connect(func(what: String) -> void: changes.append(what))
	doc.set_node_hidden(mesh_id, true)
	check(doc.is_dirty() and doc.can_undo() and doc.find_node(mesh_id).get("hidden", false), "hide marks the document dirty")
	doc.undo()
	check(not doc.is_dirty() and not doc.find_node(mesh_id).has("hidden"), "undo goes back and the document is clean again")
	doc.redo()
	check(doc.is_dirty() and doc.find_node(mesh_id).get("hidden", false), "redo hides again")
	check(changes == ["edit", "undo", "edit"], "changed is emitted for each step: %s" % str(changes))
	doc.undo()
	# One slider drag = one step.
	var pid := String(doc.document["parameters"][0]["id"])
	var original: float = doc.find_parameter(pid)["default"]
	var lo: float = doc.find_parameter(pid)["min"]
	var hi: float = doc.find_parameter(pid)["max"]
	doc.set_parameter_default(pid, lo + (hi - lo) * 0.2)
	doc.set_parameter_default(pid, lo + (hi - lo) * 0.4)
	doc.set_parameter_default(pid, hi + 100.0)
	check(is_equal_approx(doc.find_parameter(pid)["default"], hi), "default is clamped to the range")
	doc.undo()
	check(is_equal_approx(doc.find_parameter(pid)["default"], original), "a drag of the same value is one undo step")
	check(not doc.can_undo(), "nothing else on the stack")
	# Parameters
	check(doc.add_parameter("test_param", "Test", "Test", -1.0, 1.0, 0.0), "add a parameter")
	check(not doc.add_parameter("test_param", "Again", "Test", -1.0, 1.0, 0.0), "no second one with the same id")
	check(not doc.add_parameter("bad", "Bad", "Test", 1.0, 1.0, 0.0), "a parameter needs a range")
	var param_count: int = doc.document["parameters"].size()
	doc.remove_parameter(pid)
	var left := 0
	for b: Dictionary in doc.document["bindings"]:
		if (b["params"] as Array).has(pid):
			left += 1
	check(doc.document["parameters"].size() == param_count - 1 and left == 0, "removing a parameter takes its key shapes along")
	check(doc.validate().is_empty(), "the figure still validates: %s" % str(doc.validate()))
	doc.undo()
	check(doc.document["parameters"].size() == param_count, "undo brings the parameter back")
	# Save round trip
	var target := DIR + "/pomi_copy.puppet"
	check(doc.save(target) == OK and not doc.is_dirty(), "save writes and cleans")
	var again := PuppeteerDocument.load_file(target)
	check(again != null and again.document["nodes"].size() == doc.document["nodes"].size() and again.images.size() == 1, "the saved copy opens with its picture")
	if again != null:
		check(again.document["parameters"].size() == doc.document["parameters"].size(), "all parameters are in the copy")
		check(again.images[0].get_size() == doc.images[0].get_size(), "picture size is kept")
	var data := doc.make_figure_data()
	check(data.textures.size() == 1 and data.textures[0] == doc.make_figure_data().textures[0], "textures are reused between rebuilds")


func test_window() -> void:
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1100, 640)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	await process_frame
	var missing := []
	var alone := 0 # groups around one layer are folded away
	for n: Dictionary in doc.document["nodes"]:
		if String(n["type"]) == "mesh" and not studio._items.has(n["id"]):
			missing.append(n["id"])
		if String(n["type"]) == "part" and doc.children_of(String(n["id"])).size() == 1:
			alone += 1
	check(missing.is_empty(), "the tree lists every layer (missing %s)" % str(missing))
	check(studio._items.size() == doc.document["nodes"].size() - alone, "the tree lists every node but the groups around one layer (%d of %d, %d folded)" % [studio._items.size(), doc.document["nodes"].size(), alone])
	check(studio._sliders.size() == doc.document["parameters"].size(), "one slider per parameter")
	check(studio._undo_btn.disabled and studio._save_btn.disabled, "undo and save are off for a clean figure")
	# Slider moves the figure.
	var pid := String(doc.document["parameters"][0]["id"])
	var slider: HSlider = studio._sliders[pid]
	var slider_max := slider.max_value
	slider.value = slider_max
	check(is_equal_approx(studio.view.figure.get_parameter(pid), slider_max), "a slider drives the figure")
	# The deformation check leaves the figure on screen as it is.
	var shown := studio.view.figure.get_parameter(pid)
	var report := studio.check_deformation({"quick": true})
	check(report["ok"] and report["poses"] > 5, "the Studio's deformation check runs and passes for Pomi")
	check(is_equal_approx(studio.view.figure.get_parameter(pid), shown), "and does not move the sliders of the figure on screen")
	# Hiding.
	var mesh_id := ""
	for n: Dictionary in doc.document["nodes"]:
		if n["type"] == "mesh":
			mesh_id = n["id"]
			break
	doc.set_node_hidden(mesh_id, true)
	await process_frame
	check(not (studio._items[mesh_id] as TreeItem).is_checked(1), "the tree shows it as hidden")
	check(not studio._undo_btn.disabled and not studio._save_btn.disabled, "undo and save turn on")
	check(is_equal_approx(studio.view.figure.get_parameter(pid), slider_max) and is_equal_approx((studio._sliders[pid] as HSlider).value, slider_max), "slider values survive the rebuild of the figure")
	studio._on_undo()
	await process_frame
	check((studio._items[mesh_id] as TreeItem).is_checked(1), "the undo button shows it again")
	# Mouse events on the view.
	var view := studio.view
	view.size = Vector2(700, 600)
	view.frame_figure()
	var zoom0 := view.zoom
	var point := Vector2(300, 250)
	var figure_point := view.screen_to_figure(point)
	var wheel := InputEventMouseButton.new()
	wheel.button_index = MOUSE_BUTTON_WHEEL_UP
	wheel.pressed = true
	wheel.position = point
	view._gui_input(wheel)
	check(view.zoom > zoom0 * 1.1, "the wheel zooms in")
	check(view.screen_to_figure(point).distance_to(figure_point) < 0.01, "the point under the pointer stays under it")
	wheel.button_index = MOUSE_BUTTON_WHEEL_DOWN
	view._gui_input(wheel)
	check(is_equal_approx(view.zoom, zoom0), "wheel down undoes it")
	var pan0 := view.pan
	var press := InputEventMouseButton.new()
	press.button_index = MOUSE_BUTTON_MIDDLE
	press.pressed = true
	view._gui_input(press)
	var move := InputEventMouseMotion.new()
	move.relative = Vector2(40, -25)
	view._gui_input(move)
	var release := InputEventMouseButton.new()
	release.button_index = MOUSE_BUTTON_MIDDLE
	release.pressed = false
	view._gui_input(release)
	view._gui_input(move)
	check(view.pan.is_equal_approx(pan0 + Vector2(40, -25)), "the middle button pans (and stops when released)")
	check(view.figure.position.is_equal_approx(view.pan), "the figure follows the pan")
	# Picking: the topmost drawn mesh is found at its own triangle.
	var top := ""
	var top_order := -99999
	for n: Dictionary in doc.document["nodes"]:
		if n["type"] == "mesh" and not n.get("mask_only", false) and int(n.get("draw_order", 0)) > top_order:
			top_order = int(n.get("draw_order", 0))
			top = n["id"]
	var backend := view.figure.get_backend() as PuppeteerRuntime
	var v := backend.get_mesh_vertices(top)
	var idx: Array = doc.find_node(top)["indices"]
	var center := (v[int(idx[0])] + v[int(idx[1])] + v[int(idx[2])]) / 3.0
	var click := InputEventMouseButton.new()
	click.button_index = MOUSE_BUTTON_LEFT
	click.pressed = true
	click.position = view.figure_to_screen(center)
	view._gui_input(click)
	check(view.selected == top, "a click picks the top mesh (%s, got %s)" % [top, view.selected])
	var sel := studio._tree.get_selected()
	check(sel != null and sel.get_metadata(0) == top, "and selects it in the tree")
	click.position = Vector2(2, 2)
	view._gui_input(click)
	check(view.selected == "", "a click on the empty grid selects nothing")
	# Choosing in the tree selects in the view.
	(studio._items[mesh_id] as TreeItem).select(0)
	check(view.selected == mesh_id, "the tree selects in the view")
	studio.queue_free()
	await process_frame


# ---------------------------------------------------------------------------------------------------------------

func write_file(path: String, bytes: PackedByteArray) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_buffer(bytes)
	f.close()


func test_psd_watcher() -> void:
	var psd_path := DIR + "/hero.psd"
	write_file(psd_path, PsdTestWriter.write_psd(256, 256, PsdTestWriter.hero_layers()))
	var rep := PuppeteerRigBuilder.import_psd(psd_path, DIR + "/hero.puppet")
	check(rep["ok"], "the test figure is made: %s" % rep["error"])
	var doc := PuppeteerDocument.load_file(DIR + "/hero.puppet")
	check(doc != null and doc.get_psd_path() == psd_path, "the figure knows its PSD: %s" % (doc.get_psd_path() if doc != null else ""))
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1100, 640)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	var face_x0: float = doc.find_node("head.face")["vertices"][0]
	var old_time := studio._psd_applied

	# Nothing changed: nothing happens.
	studio._poll_psd()
	studio._poll_psd()
	check(not doc.can_undo(), "an unchanged PSD does nothing")

	# The painting program writes in two steps: first a part of the file, then the whole.
	var whole := PsdTestWriter.write_psd(256, 256, PsdTestWriter.hero_layers(70))
	studio._psd_applied = old_time - 5 # as if the figure were from an older save of the PSD
	write_file(psd_path, whole.slice(0, whole.size() / 2))
	studio._poll_psd() # first sight: waits
	studio._poll_psd() # steady but unreadable: waits
	check(not doc.can_undo() and studio._psd_unreadable == 1, "a half-written PSD is not read")
	write_file(psd_path, whole)
	studio._poll_psd() # size changed since the last look: waits
	check(not doc.can_undo(), "a file that is still growing waits one more check")
	studio._poll_psd()
	check(doc.can_undo() and doc.get_undo_name() == "Update from PSD", "the finished PSD is merged as one undo step")
	check(is_equal_approx(doc.find_node("head.face")["vertices"][0], face_x0 + 10.0), "the face mesh moved with the layer")
	check(studio._status.text.begins_with("Updated from the PSD"), "the status line tells: %s" % studio._status.text)
	doc.undo()
	check(is_equal_approx(doc.find_node("head.face")["vertices"][0], face_x0), "undo goes back to the earlier figure")
	doc.redo()
	if studio._report_dialog != null:
		studio._report_dialog.hide()

	# Unsaved changes: the Studio asks, nothing is overwritten, and after "Update now" the edit is still there.
	doc.set_node_hidden("head.eye_l", true)
	var whole2 := PsdTestWriter.write_psd(256, 256, PsdTestWriter.hero_layers(60))
	studio._psd_applied -= 5
	write_file(psd_path, whole2)
	studio._poll_psd()
	studio._poll_psd()
	check(studio._banner.visible and studio._psd_pending, "with unsaved changes the Studio asks first")
	check(is_equal_approx(doc.find_node("head.face")["vertices"][0], face_x0 + 10.0), "the figure is untouched until then")
	studio._poll_psd()
	check(studio._banner.visible, "it keeps asking, it does not apply by itself")
	studio._on_update_psd()
	check(is_equal_approx(doc.find_node("head.face")["vertices"][0], face_x0), "Update now merges the PSD")
	check(doc.find_node("head.eye_l").get("hidden", false), "the unsaved change survived the update")
	check(not studio._banner.visible, "the banner closes")
	if studio._report_dialog != null:
		studio._report_dialog.hide()

	# The merged figure saves with its new picture and opens again.
	check(doc.save() == OK, "the merged figure saves")
	var again := PuppeteerDocument.load_file(DIR + "/hero.puppet")
	check(again != null and again.find_node("head.eye_l").get("hidden", false), "and reads back with the edit")

	# The PSD is gone: an update says so and changes nothing.
	DirAccess.remove_absolute(psd_path)
	var missing := doc.update_from_psd()
	check(not missing["ok"] and missing["error"].contains("not found"), "a missing PSD is reported: %s" % missing["error"])
	studio.queue_free()
	await process_frame
