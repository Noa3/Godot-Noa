extends SceneTree
## What one mouse-drag event of a key-shape point costs on a figure with many meshes (a synthetic figure: the demo figure plus
## copies of its head mesh). Runs headless; the numbers are CPU time in milliseconds per event.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/measure_large.gd -- 13 150 300
## Prints, for each size: the edit alone (copy of the document + undo step), the whole Studio reaction (rebuild of the figure,
## the layer tree check and the sliders check), and one frame of the figure with a slider moving.

func _initialize() -> void:
	await process_frame
	var sizes := []
	for a in OS.get_cmdline_user_args():
		if a.is_valid_int():
			sizes.append(int(a))
	if sizes.is_empty():
		sizes = [0, 150]
	for extra: int in sizes:
		await _measure(extra)
	quit()


func _make(extra: int) -> PuppeteerDocument:
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	var head: Dictionary = {}
	for n: Dictionary in doc.document["nodes"]:
		if n["id"] == "head":
			head = n
	for i in extra:
		var n: Dictionary = head.duplicate(true)
		n["id"] = "crowd_%d" % i
		n["name"] = "Crowd %d" % i
		n["draw_order"] = 100.0 + i
		var v: Array = n["vertices"]
		for k in range(0, v.size(), 2):
			v[k] = float(v[k]) * 0.2 + (i % 15) * 18.0 - 130.0
			v[k + 1] = float(v[k + 1]) * 0.2 + (i / 15) * 18.0 - 150.0
		(doc.document["nodes"] as Array).append(n)
	return doc


func _measure(extra: int) -> void:
	var doc := _make(extra)
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1200, 700)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	var meshes := 0
	for n: Dictionary in doc.document["nodes"]:
		if n["type"] == "mesh":
			meshes += 1
	var events := 40
	# one edit that makes the key first, so the timed ones are plain value changes
	doc.add_offsets("head_warp", ["head_angle_x"], [30.0], PackedInt32Array([0]), PackedVector2Array([Vector2(0.1, 0.0)]), "drag:0")
	# the whole reaction of the Studio to one drag event
	var t0 := Time.get_ticks_usec()
	for i in events:
		doc.add_offsets("head_warp", ["head_angle_x"], [30.0], PackedInt32Array([0]), PackedVector2Array([Vector2(0.1, 0.0)]), "drag:1")
	var whole := float(Time.get_ticks_usec() - t0) / 1000.0 / events
	# the same with the next frame, which evaluates what the drag changed (the figure moves on screen then)
	var be0 := studio.view.figure.get_backend() as PuppeteerRuntime
	t0 = Time.get_ticks_usec()
	for i in events:
		doc.add_offsets("head_warp", ["head_angle_x"], [30.0], PackedInt32Array([0]), PackedVector2Array([Vector2(0.1, 0.0)]), "drag:3")
		be0.advance(1.0 / 60.0)
	var with_frame := float(Time.get_ticks_usec() - t0) / 1000.0 / events
	# the edit alone
	doc.changed.disconnect(studio._on_document_changed)
	t0 = Time.get_ticks_usec()
	for i in events:
		doc.add_offsets("head_warp", ["head_angle_x"], [30.0], PackedInt32Array([0]), PackedVector2Array([Vector2(0.1, 0.0)]), "drag:2")
	var edit := float(Time.get_ticks_usec() - t0) / 1000.0 / events
	doc.changed.connect(studio._on_document_changed)
	# parts of the reaction
	t0 = Time.get_ticks_usec()
	for i in events:
		studio._rebuild_figure()
	var rebuild := float(Time.get_ticks_usec() - t0) / 1000.0 / events
	t0 = Time.get_ticks_usec()
	for i in events:
		var s := str(studio._tree_signature()).hash() + str(doc.document.get("parameters", [])).hash()
		s += 1
	var signatures := float(Time.get_ticks_usec() - t0) / 1000.0 / events
	t0 = Time.get_ticks_usec()
	for i in events:
		doc.make_figure_data()
	var data := float(Time.get_ticks_usec() - t0) / 1000.0 / events
	# one frame with a slider moving
	var be := studio.view.figure.get_backend() as PuppeteerRuntime
	t0 = Time.get_ticks_usec()
	for i in events:
		studio.view.figure.set_parameter("head_angle_x", sin(i) * 20.0)
		be.advance(1.0 / 60.0)
	var frame := float(Time.get_ticks_usec() - t0) / 1000.0 / events
	print("meshes %3d: drag event + next frame %.2f ms; drag event %.2f ms (edit %.2f, figure rebuild %.2f of which make_figure_data %.2f, signatures %.2f); a frame with a moving slider %.2f ms" % [meshes, with_frame, whole, edit, rebuild, data, signatures, frame])
	studio.queue_free()
	await process_frame
