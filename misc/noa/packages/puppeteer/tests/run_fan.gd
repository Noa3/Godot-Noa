extends SceneTree
## Checks of "add_fan": layers fan out about a pivot on a slider (a wing, the ribs of a fan), one undo step, the pivot may be given in
## pixels of the source picture, refusals change nothing, and the command line takes it.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_fan.gd

var failures := 0
var checks := 0
var dir := "user://fan_test"


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	DirAccess.make_dir_recursive_absolute(dir)
	test_fan()
	test_picture_pivot()
	test_cli()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


func rect_mesh(id: String, r: Rect2) -> Dictionary:
	return {"id": id, "type": "mesh", "name": id, "parent": "", "texture": 0,
		"vertices": [r.position.x, r.position.y, r.end.x, r.position.y, r.position.x, r.end.y, r.end.x, r.end.y],
		"uvs": [0, 0, 1, 0, 0, 1, 1, 1], "indices": [0, 1, 2, 2, 1, 3], "draw_order": 0}


func figure() -> PuppeteerDocument:
	var doc := {"format": PuppeteerFigureData.FORMAT_NAME, "version": PuppeteerFigureData.FORMAT_VERSION, "name": "fan", "textures": ["fan_atlas.png"],
		"parameters": [], "bindings": [], "expressions": [], "motions": [], "physics": [],
		"nodes": [rect_mesh("f1", Rect2(100, -5, 200, 10)), rect_mesh("f2", Rect2(100, -5, 200, 10)), rect_mesh("f3", Rect2(100, -5, 200, 10))],
		"source": {"canvas": [1000, 800], "origin": [500, 400]}}
	var img := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	img.fill(Color.WHITE)
	return PuppeteerDocument.from_parts(doc, [img] as Array[Image], "user://fan.puppet")


func runtime_of(doc: PuppeteerDocument) -> PuppeteerRuntime:
	var host := Node2D.new()
	root.add_child(host)
	var rt := PuppeteerRuntime.new()
	check(rt.setup(host, doc.make_figure_data()) == OK, "the runtime loads the figure: %s" % rt.get_error_text())
	return rt


func tip_angle(rt: PuppeteerRuntime, id: String, pivot: Vector2) -> float:
	var v := rt.get_mesh_vertices(id)
	var tip := (v[1] + v[3]) * 0.5 # the far end (x = 300)
	return rad_to_deg((tip - pivot).angle())


func test_fan() -> void:
	var doc := figure()
	var ids := doc.add_fan(["f1", "f2", "f3"], Vector2.ZERO, "Wing", 10.0, -20.0, 0.5, "Feather")
	check(ids.size() == 3, "three groups: %s" % str(ids))
	check(not doc.find_parameter("Wing").is_empty() and is_equal_approx(float(doc.find_parameter("Wing")["min"]), -1.0), "the missing slider is made")
	var rt := runtime_of(doc)
	for p in rt._params:
		rt.set_parameter((p as PuppeteerParameter).id, (p as PuppeteerParameter).default_value)
	rt.advance(0.0)
	for id in ["f1", "f2", "f3"]:
		check(absf(tip_angle(rt, id, Vector2.ZERO)) < 0.01, "%s stays where it was at the default" % id)
	rt.set_parameter("Wing", 1.0)
	rt.advance(0.0)
	var a := []
	for id in ["f1", "f2", "f3"]:
		a.append(tip_angle(rt, id, Vector2.ZERO))
	check(absf(a[0] - -20.0) < 0.1 and absf(a[1] - -30.0) < 0.1 and absf(a[2] - -40.0) < 0.1, "at the maximum every layer turns 50 %% more than the one before: %s" % str(a))
	rt.set_parameter("Wing", -1.0)
	rt.advance(0.0)
	check(absf(tip_angle(rt, "f1", Vector2.ZERO) - 10.0) < 0.1 and absf(tip_angle(rt, "f3", Vector2.ZERO) - 20.0) < 0.1, "at the minimum the other way")
	rt.set_parameter("Wing", 0.5)
	rt.advance(0.0)
	check(absf(tip_angle(rt, "f1", Vector2.ZERO) - -10.0) < 0.1, "half way is half the angle")
	# the pivot is respected
	var doc2 := figure()
	var pivot := Vector2(100, 0)
	doc2.add_fan(["f1"], pivot, "Wing", 0.0, 90.0)
	var rt2 := runtime_of(doc2)
	rt2.set_parameter("Wing", 1.0)
	rt2.advance(0.0)
	var v := rt2.get_mesh_vertices("f1")
	check(((v[0] + v[2]) * 0.5).distance_to(pivot) < 0.1 or v[0].distance_to(Vector2(100, -5)) > 1.0, "turning about the pivot, not the origin")
	var end := (v[1] + v[3]) * 0.5
	check(end.distance_to(Vector2(100, 200)) < 0.5, "a quarter turn about (100, 0) takes (300, 0) to (100, 200): %s" % str(end))
	# one undo step, refusals change nothing
	var doc3 := figure()
	var before: Dictionary = doc3.document.duplicate(true)
	check(doc3.add_fan(["f1", "nothing"], Vector2.ZERO, "Wing", 5.0, 5.0).is_empty() and doc3.document == before, "an unknown layer is refused and nothing changes")
	check(doc3.add_fan([], Vector2.ZERO, "Wing", 5.0, 5.0).is_empty(), "no layers is refused")
	doc3.add_fan(["f1", "f2"], Vector2.ZERO, "Wing", 5.0, -5.0)
	doc3.undo()
	check(doc3.document == before, "one undo step takes the whole fan back")


func test_picture_pivot() -> void:
	var doc := figure()
	var ids := doc.add_fan(["f1"], Vector2(600, 400), "Wing", 0.0, 90.0, 0.0, "Feather", true)
	check(ids.size() == 1, "a pivot in picture pixels")
	var g := {}
	for n: Dictionary in doc.document["nodes"]:
		if n["id"] == ids[0]:
			g = n
	check(g["origin"][0] == 100.0 and g["origin"][1] == 0.0, "(600, 400) of a canvas whose middle is (500, 400) is (100, 0): %s" % str(g.get("origin")))


func _cli(args: Array) -> Dictionary:
	var out := []
	var all := ["--headless", "--path", ProjectSettings.globalize_path("res://"), "-s", "res://addons/puppeteer/editor/puppet_cli.gd", "--"]
	all.append_array(args)
	var code := OS.execute(OS.get_executable_path(), all, out, true)
	return {"code": code, "text": String(out[0]) if not out.is_empty() else ""}


func test_cli() -> void:
	var doc := figure()
	var path := ProjectSettings.globalize_path(dir.path_join("fan.puppet"))
	check(doc.save(path) == OK, "the test figure is saved")
	var r := _cli(["call", path, "add_fan", '[["f1","f2"],[100,0],"Wing",5,-30,0.25,"Rib"]'])
	check(r["code"] == 0 and r["text"].contains("OK: add_fan"), "call add_fan (%s)" % r["text"].strip_edges().get_slice("\n", 1))
	r = _cli(["call", path, "add_fan", '[["f1","zzz"],[0,0],"Wing",5,-30]'])
	check(r["code"] == 1 and r["text"].contains("refused"), "a wrong layer is refused")
	r = _cli(["validate", path])
	check(r["code"] == 0, "the figure is valid (%s)" % r["text"].strip_edges().get_slice("\n", 1))
