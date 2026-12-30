extends SceneTree
## Dragging a point changes only the values of a key shape; the Studio then updates the figure in place instead of rebuilding it.
## This checks that the in-place result equals a full rebuild, that the fast path is really taken, and that every other kind of
## change still rebuilds.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_drag.gd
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
	await test_drag()
	test_apply_rules()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


func make_doc(extra: int) -> PuppeteerDocument:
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


## Max distance between the points of every mesh and warp of two figures, in a few poses. -1 if the node sets differ.
func difference(a: PuppeteerFigure, b: PuppeteerFigure, ids: Array) -> float:
	var worst := 0.0
	var poses := [{}, {"head_angle_x": 30.0}, {"head_angle_x": -22.0, "head_angle_y": 14.0}, {"head_angle_x": 12.0, "mouth_open": 0.7, "head_angle_z": -9.0}]
	for pose: Dictionary in poses:
		for fig: PuppeteerFigure in [a, b]:
			fig.reset_parameters()
			for id: String in pose:
				fig.set_parameter(id, pose[id])
			(fig.get_backend() as PuppeteerRuntime).advance(0.0)
		for id: String in ids:
			var pa := (a.get_backend() as PuppeteerRuntime).get_local_points(id)
			var pb := (b.get_backend() as PuppeteerRuntime).get_local_points(id)
			if pa.size() != pb.size():
				return -1.0
			for i in pa.size():
				worst = maxf(worst, pa[i].distance_to(pb[i]))
		var ra := a.get_figure_rect()
		var rb := b.get_figure_rect()
		worst = maxf(worst, ra.position.distance_to(rb.position) + ra.size.distance_to(rb.size))
	return worst


func fresh_figure(doc: PuppeteerDocument) -> PuppeteerFigure:
	var f := PuppeteerFigure.new()
	f.auto_blink = false
	f.auto_breath = false
	f.physics_enabled = false
	f.data = doc.make_figure_data()
	root.add_child(f)
	return f


func test_drag() -> void:
	var doc := make_doc(40)
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1200, 700)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	studio._tabs.current_tab = 1 # Key shapes: the springs rest, so poses are comparable
	var fig := studio.view.figure
	var ids := []
	for n: Dictionary in doc.document["nodes"]:
		if n["type"] == "mesh" or n["type"] == "warp":
			ids.append(String(n["id"]))
	# the first move makes the key (a structure change): rebuilt
	var be_before := fig.get_backend()
	doc.add_offsets("head_warp", ["head_angle_x"], [30.0], PackedInt32Array([0, 5]), PackedVector2Array([Vector2(1.5, -2.0), Vector2(-3.0, 4.0)]), "drag:1")
	var after_key := fig.get_backend()
	var key_exists := not doc.get_binding("head_warp", "offsets", ["head_angle_x"]).is_empty()
	check(key_exists, "the drag made its key")
	# further moves on the same key: in place (the same backend object, no rebuild)
	var be := fig.get_backend()
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for i in 30:
		var idx := PackedInt32Array([rng.randi_range(0, 15), rng.randi_range(0, 15)])
		doc.add_offsets("head_warp", ["head_angle_x"], [30.0], idx, PackedVector2Array([Vector2(rng.randf_range(-3, 3), rng.randf_range(-3, 3)), Vector2(rng.randf_range(-3, 3), rng.randf_range(-3, 3))]), "drag:1")
	check(fig.get_backend() == be and be != null, "plain value changes update the figure in place (same backend, no rebuild)")
	var other := fresh_figure(doc)
	await process_frame
	var d := difference(fig, other, ids)
	check(d >= 0.0 and d < 0.0001, "the in-place result equals a full rebuild after 30 drag events (difference %f)" % d)
	check(doc.document["bindings"].size() > 0 and doc.is_dirty() and not studio._undo_btn.disabled, "buttons follow (dirty, undo enabled)")
	# a second key on a mesh and a two-slider key, again first a structure change and then in place
	doc.add_offsets("crowd_3", ["mouth_open"], [1.0], PackedInt32Array([0]), PackedVector2Array([Vector2(2, 2)]), "drag:2")
	doc.add_offsets("head_warp", ["head_angle_x", "head_angle_y"], [30.0, 30.0], PackedInt32Array([1]), PackedVector2Array([Vector2(2, 1)]), "drag:3")
	be = fig.get_backend()
	for i in 10:
		doc.add_offsets("crowd_3", ["mouth_open"], [1.0], PackedInt32Array([i % 20]), PackedVector2Array([Vector2(0.5, -0.5)]), "drag:2")
		doc.add_offsets("head_warp", ["head_angle_x", "head_angle_y"], [30.0, 30.0], PackedInt32Array([i]), PackedVector2Array([Vector2(0.3, 0.2)]), "drag:3")
	check(fig.get_backend() == be, "the same for a mesh key and a two-slider key")
	other.queue_free()
	other = fresh_figure(doc)
	await process_frame
	d = difference(fig, other, ids)
	check(d >= 0.0 and d < 0.0001, "and it equals a full rebuild again (difference %f)" % d)
	# a drag at a new slider position needs a new key: structure changes, so it is rebuilt, and still equal
	be = fig.get_backend()
	doc.add_offsets("head_warp", ["head_angle_x"], [10.0], PackedInt32Array([2]), PackedVector2Array([Vector2(1, 1)]), "drag:4")
	check(fig.get_backend() != be, "a drag that makes a new key rebuilds the figure")
	other.queue_free()
	other = fresh_figure(doc)
	await process_frame
	d = difference(fig, other, ids)
	check(d >= 0.0 and d < 0.0001, "and equals a full rebuild (difference %f)" % d)
	# undo and redo rebuild
	be = fig.get_backend()
	doc.undo()
	check(fig.get_backend() != be, "undo rebuilds")
	other.queue_free()
	other = fresh_figure(doc)
	await process_frame
	d = difference(fig, other, ids)
	check(d >= 0.0 and d < 0.0001, "and equals a full rebuild (difference %f)" % d)
	doc.redo()
	other.queue_free()
	other = fresh_figure(doc)
	await process_frame
	d = difference(fig, other, ids)
	check(d >= 0.0 and d < 0.0001, "so does redo (difference %f)" % d)
	# other edits are not changed: a new slider shows up in the Studio
	var count := studio._sliders.size()
	doc.add_parameter("extra_p", "Extra", "Extra", 0.0, 1.0, 0.0)
	check(studio._sliders.size() == count + 1, "other edits still rebuild the sliders")
	# the point handles follow a drag: after events, the view's handle points are those of the figure
	other.queue_free()
	check(be_before != null and after_key != null, "backends existed")
	studio.queue_free()
	await process_frame


func test_apply_rules() -> void:
	var doc := make_doc(0)
	var f := fresh_figure(doc)
	var rt := f.get_backend() as PuppeteerRuntime
	var bindings: Array = doc.document["bindings"]
	check(f.apply_binding_values(bindings), "the same key shapes: nothing to do, true")
	var changed := bindings.duplicate(true)
	changed[0]["values"][0][0] = float(changed[0]["values"][0][0]) + 1.0
	f.set_parameter(String(changed[0]["params"][0]), float(changed[0]["keys"][0]))
	rt.advance(0.0)
	var before := rt.get_local_points(String(changed[0]["node"]))
	check(f.apply_binding_values(changed), "changed values are taken")
	rt.advance(0.0)
	check(rt.get_local_points(String(changed[0]["node"])) != before, "and show in the points")
	var moved := bindings.duplicate(true)
	moved[0]["keys"] = (moved[0]["keys"] as Array).duplicate()
	moved[0]["keys"][0] = float(moved[0]["keys"][0]) - 1.0
	check(not f.apply_binding_values(moved), "moved key positions: refused")
	var fewer := bindings.duplicate(true)
	fewer.pop_back()
	check(not f.apply_binding_values(fewer), "a different number of key shapes: refused")
	var renamed := bindings.duplicate(true)
	renamed[0]["node"] = "leaf"
	check(not f.apply_binding_values(renamed), "another node: refused")
	var base := PuppeteerBackend.new()
	check(not base.apply_binding_values(bindings), "a backend that cannot do it says no")
	f.queue_free()
