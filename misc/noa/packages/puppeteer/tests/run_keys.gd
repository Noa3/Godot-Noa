extends SceneTree
## Checks of the key-shape editing: the pure functions, the undoable document calls, and the mouse editing in the Studio
## (events fed to the view in the script).
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_keys.gd

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func near(a: Variant, b: Variant, eps := 0.0005) -> bool:
	if a is Array:
		if (a as Array).size() != (b as Array).size():
			return false
		for i in (a as Array).size():
			if absf(float(a[i]) - float(b[i])) > eps:
				return false
		return true
	return absf(float(a) - float(b)) <= eps


func _initialize() -> void:
	await process_frame
	test_functions()
	test_document()
	await test_mouse()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func tiny_doc() -> Dictionary:
	return {
		"parameters": [
			{"id": "p", "min": -1.0, "max": 1.0, "default": 0.0},
			{"id": "q", "min": -1.0, "max": 1.0, "default": 0.0},
		],
		"nodes": [
			{"id": "root", "type": "part"},
			{"id": "m", "type": "mesh", "parent": "root", "vertices": [0.0, 0.0, 10.0, 0.0, 0.0, 10.0, 10.0, 10.0]},
			{"id": "w", "type": "warp", "parent": "root", "rect": [0, 0, 10, 10], "cols": 2, "rows": 1},
		],
		"bindings": [],
	}


func test_functions() -> void:
	var doc := tiny_doc()
	var b := PuppeteerKeyShapes.ensure_key(doc, "m", "offsets", ["p"], [1.0])
	check(not b.is_empty() and b["keys"] == [0.0, 1.0] and b["values"].size() == 2 and b["values"][0].size() == 8, "a new binding has keys at the default and at the slider value")
	check(PuppeteerKeyShapes.ensure_key(doc, "nobody", "offsets", ["p"], [1.0]).is_empty(), "unknown node refused")
	check(PuppeteerKeyShapes.ensure_key(doc, "m", "rotate", ["p"], [1.0]).is_empty(), "a mesh has no rotate")
	check(PuppeteerKeyShapes.ensure_key(doc, "m", "offsets", ["p", "p"], [1.0, 1.0]).is_empty(), "two different parameters needed")
	check(doc["bindings"].size() == 1, "refused calls change nothing")
	check(PuppeteerKeyShapes.add_offsets(doc, "m", ["p"], [1.0], PackedInt32Array([2]), PackedVector2Array([Vector2(3, 4)])), "offsets added")
	b = PuppeteerKeyShapes.find_binding(doc, "m", "offsets", ["p"])
	check(near(b["values"][1], [0, 0, 0, 0, 3, 4, 0, 0]) and near(b["values"][0], [0, 0, 0, 0, 0, 0, 0, 0]), "the vertex moved at the key only")
	check(near(PuppeteerKeyShapes.evaluate(b, [0.5]), [0, 0, 0, 0, 1.5, 2, 0, 0]), "half way is half the shape")
	check(near(PuppeteerKeyShapes.evaluate(b, [5.0]), [0, 0, 0, 0, 3, 4, 0, 0]), "beyond the last key it holds")
	# A key in between keeps the shape everywhere.
	var samples := [-1.0, 0.0, 0.2, 0.5, 0.75, 1.0]
	var before := []
	for x: float in samples:
		before.append(PuppeteerKeyShapes.evaluate(b, [x]))
	PuppeteerKeyShapes.ensure_key(doc, "m", "offsets", ["p"], [0.5])
	b = PuppeteerKeyShapes.find_binding(doc, "m", "offsets", ["p"])
	check(b["keys"] == [0.0, 0.5, 1.0] and b["values"].size() == 3, "a key was inserted")
	var same := true
	for i in samples.size():
		same = same and near(PuppeteerKeyShapes.evaluate(b, [samples[i]]), before[i])
	check(same, "the shape is the same everywhere after inserting a key")
	check(PuppeteerKeyShapes.add_offsets(doc, "m", ["p"], [0.5], PackedInt32Array([0, 1]), PackedVector2Array([Vector2(1, 1), Vector2(-1, 0)])), "edit the new key")
	check(near(PuppeteerKeyShapes.evaluate(b, [0.5]), [1, 1, -1, 0, 1.5, 2, 0, 0]), "the new key holds the edit")
	check(PuppeteerKeyShapes.remove_key(doc, "m", "offsets", ["p"], 0, 0.5) and b["keys"] == [0.0, 1.0] and b["values"].size() == 2, "a key can be removed")
	check(PuppeteerKeyShapes.remove_key(doc, "m", "offsets", ["p"], 0, 0.0), "remove the one at 0")
	check(not PuppeteerKeyShapes.remove_key(doc, "m", "offsets", ["p"], 0, 1.0), "the last key stays")

	# Two parameters
	doc = tiny_doc()
	b = PuppeteerKeyShapes.ensure_key(doc, "m", "offsets", ["p", "q"], [1.0, -1.0])
	check(b["keys"] == [[0.0, 1.0], [-1.0, 0.0]] and b["values"].size() == 4, "a two-parameter binding is a grid: %s" % str(b["keys"]))
	PuppeteerKeyShapes.add_offsets(doc, "m", ["p", "q"], [1.0, -1.0], PackedInt32Array([3]), PackedVector2Array([Vector2(2, -2)]))
	PuppeteerKeyShapes.add_offsets(doc, "m", ["p", "q"], [0.0, 0.0], PackedInt32Array([0]), PackedVector2Array([Vector2(1, 0)]))
	b = PuppeteerKeyShapes.find_binding(doc, "m", "offsets", ["p", "q"])
	var pts := [Vector2(-1, -1), Vector2(0, 0), Vector2(0.5, -0.5), Vector2(1, -1), Vector2(0.3, -0.9), Vector2(1, 1), Vector2(0.7, 0.2)]
	var grid_before := []
	for p: Vector2 in pts:
		grid_before.append(PuppeteerKeyShapes.evaluate(b, [p.x, p.y]))
	PuppeteerKeyShapes.ensure_key(doc, "m", "offsets", ["p", "q"], [0.5, -0.5])
	b = PuppeteerKeyShapes.find_binding(doc, "m", "offsets", ["p", "q"])
	check(b["keys"] == [[0.0, 0.5, 1.0], [-1.0, -0.5, 0.0]] and b["values"].size() == 9, "a key on both axes makes a 3 x 3 grid")
	same = true
	for i in pts.size():
		same = same and near(PuppeteerKeyShapes.evaluate(b, [pts[i].x, pts[i].y]), grid_before[i])
	check(same, "the two-parameter shape is the same everywhere after inserting keys")
	check(PuppeteerKeyShapes.remove_key(doc, "m", "offsets", ["p", "q"], 1, -0.5) and b["values"].size() == 6, "removing a key on one axis removes a row")

	# Parts and other properties
	doc = tiny_doc()
	check(PuppeteerKeyShapes.set_value(doc, "root", "rotate", ["p"], [1.0], 15.0), "set a rotation key")
	b = PuppeteerKeyShapes.find_binding(doc, "root", "rotate", ["p"])
	check(near(PuppeteerKeyShapes.evaluate(b, [0.5]), 7.5), "rotation blends")
	PuppeteerKeyShapes.ensure_key(doc, "root", "scale", ["p"], [1.0])
	check(PuppeteerKeyShapes.find_binding(doc, "root", "scale", ["p"])["values"][0] == [1.0, 1.0], "scale starts at 1")
	PuppeteerKeyShapes.ensure_key(doc, "root", "opacity", ["p"], [1.0])
	check(near(PuppeteerKeyShapes.find_binding(doc, "root", "opacity", ["p"])["values"][1], 1.0), "opacity starts at 1")
	PuppeteerKeyShapes.ensure_key(doc, "w", "offsets", ["p"], [1.0])
	check(PuppeteerKeyShapes.find_binding(doc, "w", "offsets", ["p"])["values"][0].size() == 12, "a warp of 2 x 1 cells has 6 points")
	check(PuppeteerKeyShapes.remove_binding(doc, "w", "offsets", ["p"]) and PuppeteerKeyShapes.find_binding(doc, "w", "offsets", ["p"]).is_empty(), "a binding can be removed")


func test_document() -> void:
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	check(doc != null, "the demo figure opens")
	var count_before: int = doc.document["bindings"].size()
	check(doc.add_offsets("cheek_l", ["mouth_open"], [1.0], PackedInt32Array([0]), PackedVector2Array([Vector2(2, 0)]), "drag:1"), "add offsets")
	check(doc.add_offsets("cheek_l", ["mouth_open"], [1.0], PackedInt32Array([0]), PackedVector2Array([Vector2(2, 0)]), "drag:1"), "and again in the same drag")
	var b := doc.get_binding("cheek_l", "offsets", ["mouth_open"])
	check(near(b["values"][1][0], 4.0), "both steps count")
	doc.add_offsets("cheek_l", ["mouth_open"], [1.0], PackedInt32Array([0]), PackedVector2Array([Vector2(1, 0)]), "drag:2")
	check(doc.document["bindings"].size() == count_before + 1, "one new binding")
	doc.undo()
	check(near(doc.get_binding("cheek_l", "offsets", ["mouth_open"])["values"][1][0], 4.0), "undo takes back the second drag only")
	doc.undo()
	check(doc.get_binding("cheek_l", "offsets", ["mouth_open"]).is_empty() and doc.document["bindings"].size() == count_before, "undo takes back the first drag (both steps) and the new binding")
	check(not doc.add_offsets("nobody", ["mouth_open"], [1.0], PackedInt32Array([0]), PackedVector2Array([Vector2(1, 0)])), "a failed edit is not a step")
	check(not doc.can_undo(), "nothing on the stack")
	check(doc.validate().is_empty(), "the figure validates")


func test_mouse() -> void:
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1200, 700)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	await process_frame
	var view := studio.view
	var keys := studio.keys
	view.size = Vector2(700, 600)
	view.frame_figure()
	# The head turned and tilted: the point has to follow the pointer through the warp and the rotation.
	studio._set_slider("head_angle_x", 20.0)
	studio._set_slider("head_angle_z", 10.0)
	studio._set_slider("mouth_open", 1.0)
	await process_frame
	studio._on_view_picked("cheek_l")
	check(keys.node_id == "cheek_l", "the key panel follows the selection")
	for i in keys._param_a.item_count:
		if keys._param_a.get_item_metadata(i) == "mouth_open":
			keys._param_a.select(i)
	keys.refresh()
	keys._mouse.button_pressed = true
	await process_frame
	await process_frame
	check(view.handle_node == "cheek_l", "handles are on for the mesh")
	var handles := view.get_handle_points()
	check(handles.size() > 3, "there are handles (%d)" % handles.size())
	var index := 1
	var start := view.figure_to_screen(handles[index])
	var press := InputEventMouseButton.new()
	press.button_index = MOUSE_BUTTON_LEFT
	press.pressed = true
	press.position = start
	view._gui_input(press)
	check(view.handle_selection.has(index) and view.handle_selection.size() == 1, "a click selects the handle")
	var move := InputEventMouseMotion.new()
	move.position = start + Vector2(12, 5)
	move.relative = Vector2(12, 5)
	view._gui_input(move)
	await process_frame
	await process_frame
	var release := InputEventMouseButton.new()
	release.button_index = MOUSE_BUTTON_LEFT
	release.pressed = false
	release.position = move.position
	view._gui_input(release)
	var after := view.get_handle_points()
	var want := handles[index] + Vector2(12, 5) / view.zoom
	check(after[index].distance_to(want) < 0.3, "the handle follows the pointer through warp and rotation: want %s, got %s" % [want, after[index]])
	var other_moved := 0.0
	for i in handles.size():
		if i != index:
			other_moved = maxf(other_moved, after[i].distance_to(handles[i]))
	check(other_moved < 0.3, "the other points stay where they were (%.3f)" % other_moved)
	var b := doc.get_binding("cheek_l", "offsets", ["mouth_open"])
	check(not b.is_empty() and b["keys"] == [0.0, 1.0], "a key shape with keys at 0 and 1 was made")
	check(not near(float(b["values"][1][index * 2]), 0.0) or not near(float(b["values"][1][index * 2 + 1]), 0.0), "the offset is stored at the key at 1")
	check(near(b["values"][0], keys_zero(b["values"][0].size())), "the key at the default is untouched")
	# When the slider goes back to 0 the point is where it was.
	studio._set_slider("mouth_open", 0.0)
	await process_frame
	await process_frame
	check(view.get_handle_points()[index].distance_to(handles[index]) < 0.3, "slider back to the default: the point is where it was")
	# One drag = one undo step.
	studio._set_slider("mouth_open", 1.0)
	var steps := 0
	while doc.can_undo():
		doc.undo()
		steps += 1
	check(steps == 1, "the drag was one undo step (got %d)" % steps)
	# Box select and two-parameter drag.
	await process_frame
	studio._set_slider("mouth_open", 1.0)
	studio._set_slider("mouth_smile", -1.0)
	for i in keys._param_b.item_count:
		if keys._param_b.get_item_metadata(i) == "mouth_smile":
			keys._param_b.select(i)
	keys.refresh()
	await process_frame
	await process_frame
	handles = view.get_handle_points()
	var box_press := InputEventMouseButton.new()
	box_press.button_index = MOUSE_BUTTON_LEFT
	box_press.pressed = true
	var lo := handles[0]
	var hi := handles[0]
	for p in handles:
		lo = Vector2(minf(lo.x, p.x), minf(lo.y, p.y))
		hi = Vector2(maxf(hi.x, p.x), maxf(hi.y, p.y))
	box_press.position = view.figure_to_screen(lo) - Vector2(10, 10)
	view._gui_input(box_press)
	var box_move := InputEventMouseMotion.new()
	box_move.position = view.figure_to_screen(hi) + Vector2(10, 10)
	box_move.relative = box_move.position - box_press.position
	view._gui_input(box_move)
	var box_release := InputEventMouseButton.new()
	box_release.button_index = MOUSE_BUTTON_LEFT
	box_release.pressed = false
	box_release.position = box_move.position
	view._gui_input(box_release)
	check(view.handle_selection.size() == handles.size(), "a box selects all handles (%d of %d)" % [view.handle_selection.size(), handles.size()])
	var drag := InputEventMouseButton.new()
	drag.button_index = MOUSE_BUTTON_LEFT
	drag.pressed = true
	drag.position = view.figure_to_screen(handles[2])
	view._gui_input(drag)
	var dmove := InputEventMouseMotion.new()
	dmove.position = drag.position + Vector2(-8, 6)
	dmove.relative = Vector2(-8, 6)
	view._gui_input(dmove)
	await process_frame
	await process_frame
	view._gui_input(release)
	var moved := view.get_handle_points()
	var worst := 0.0
	for i in handles.size():
		worst = maxf(worst, moved[i].distance_to(handles[i] + Vector2(-8, 6) / view.zoom))
	check(worst < 0.4, "all selected points moved together with two parameters (worst %.3f)" % worst)
	var b2 := doc.get_binding("cheek_l", "offsets", ["mouth_open", "mouth_smile"])
	check(not b2.is_empty() and b2["params"].size() == 2, "a two-parameter key shape was made")
	# Numbers for a part
	studio._on_view_picked("head_part")
	for i in keys._param_a.item_count:
		if keys._param_a.get_item_metadata(i) == "mouth_open":
			keys._param_a.select(i)
	for i in keys._param_b.item_count:
		if keys._param_b.get_item_metadata(i) == "":
			keys._param_b.select(i)
	for i in keys._property.item_count:
		if keys._property.get_item_text(i) == "rotate":
			keys._property.select(i)
	keys.refresh()
	check(keys._spins.size() == 1, "a rotation has one number field")
	keys._spins[0].value = 12.0
	var rb := doc.get_binding("head_part", "rotate", ["mouth_open"])
	check(not rb.is_empty() and near(PuppeteerKeyShapes.evaluate(rb, [1.0]), 12.0), "typing a number sets the key")
	check(view.handle_node == "", "no handles for a part")
	check(doc.validate().is_empty(), "the figure still validates: %s" % str(doc.validate()))
	studio.queue_free()
	await process_frame


func keys_zero(n: int) -> Array:
	var z := []
	z.resize(n)
	z.fill(0.0)
	return z
