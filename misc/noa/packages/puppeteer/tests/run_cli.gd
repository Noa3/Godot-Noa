extends SceneTree
## Checks of the agent toolbox: the layers.json import (errors, update that keeps the rig), the command line steps (info, validate,
## presets, points, call, check, errors and exit codes) and that the skill file is there and is left out of exports.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_cli.gd
## (run `godot --headless --editor --quit` once before)

var failures := 0
var checks := 0
var dir := ""


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	dir = OS.get_temp_dir().path_join("puppeteer_cli_test")
	OS.execute("rm", ["-rf", dir])
	DirAccess.make_dir_recursive_absolute(dir)
	_make_art()
	test_import()
	test_cli()
	test_skill()
	test_hana()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(1 if failures > 0 else 0)


func _blob(w: int, h: int, color: Color) -> Image:
	var img := Image.create(w, h, false, Image.FORMAT_RGBA8)
	img.fill(Color(0, 0, 0, 0))
	for y in h:
		for x in w:
			var q := Vector2((x + 0.5) / w * 2.0 - 1.0, (y + 0.5) / h * 2.0 - 1.0)
			if q.length() <= 1.0:
				img.set_pixel(x, y, color)
	return img


func _make_art() -> void:
	_blob(240, 260, Color("f0d9b8")).save_png(dir.path_join("face.png"))
	_blob(80, 50, Color.WHITE).save_png(dir.path_join("eye_l.png"))
	_blob(80, 50, Color.WHITE).save_png(dir.path_join("eye_r.png"))
	_blob(40, 40, Color("3a2a4a")).save_png(dir.path_join("iris_l.png"))
	_blob(40, 40, Color("3a2a4a")).save_png(dir.path_join("iris_r.png"))
	_blob(60, 30, Color("a04058")).save_png(dir.path_join("mouth.png"))
	_blob(300, 320, Color("7a5030")).save_png(dir.path_join("hair_back.png"))
	_blob(60, 260, Color("7a5030")).save_png(dir.path_join("hair_side_l.png"))
	_blob(220, 240, Color("e0b0c0")).save_png(dir.path_join("body.png"))
	_write_layers(dir.path_join("layers.json"), true)


func _write_layers(path: String, complete: bool) -> void:
	var layers := [
		{"name": "Hair back", "file": "hair_back.png", "x": 210, "y": 100, "group": "Head"},
		{"name": "Body", "file": "body.png", "x": 290, "y": 470},
		{"name": "Face", "file": "face.png", "x": 240, "y": 160, "group": "Head"},
		{"name": "Eye L", "file": "eye_l.png", "x": 290, "y": 260, "group": "Head"},
		{"name": "Eye R", "file": "eye_r.png", "x": 390, "y": 260, "group": "Head"},
		{"name": "Iris L", "file": "iris_l.png", "x": 310, "y": 265, "group": "Head"},
		{"name": "Iris R", "file": "iris_r.png", "x": 410, "y": 265, "group": "Head"},
		{"name": "Mouth", "file": "mouth.png", "x": 330, "y": 350, "group": "Head"},
		{"name": "Hair side L", "file": "hair_side_l.png", "x": 220, "y": 200, "group": "Head"},
	]
	if not complete:
		layers.append({"name": "Ghost", "file": "missing.png"})
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(JSON.stringify({"width": 640, "height": 800, "layers": layers}))


func test_import() -> void:
	var out := dir.path_join("hana.puppet")
	var report := PuppeteerRigBuilder.import_layers(dir.path_join("layers.json"), out)
	check(report.get("ok", false), "layers.json imports: %s" % str(report.get("error", "")))
	var doc := PuppeteerDocument.load_file(out)
	check(doc != null and PuppeteerFigureData.validate(doc.document).is_empty(), "the figure is valid")
	var roles := PuppeteerPresets.find_roles(doc.document)
	for r in ["face", "eye_l", "eye_r", "iris", "mouth", "hair_back", "hair_side_l", "body"]:
		check(roles.has(r), "role %s found from the layer name" % r)
	var head := doc.find_node("head")
	check(not head.is_empty() and head["type"] == "part", "the group Head became a part")
	var rep := doc.apply_presets()
	check((rep["applied"] as Array).size() >= 4, "presets apply to the imported layers (%d)" % (rep["applied"] as Array).size())
	check(doc.save() == OK, "saved")
	# Import again with a changed picture: the rig stays.
	_blob(250, 270, Color("f0c0a0")).save_png(dir.path_join("face.png"))
	var bindings_before := (PuppeteerDocument.load_file(out).document["bindings"] as Array).size()
	var again := PuppeteerRigBuilder.import_layers(dir.path_join("layers.json"), out)
	check(again.get("ok", false) and not again["created"], "the second import updates the figure")
	var after := PuppeteerDocument.load_file(out)
	check((after.document["bindings"] as Array).size() >= bindings_before - 2 and (after.document["parameters"] as Array).size() > 3, "and keeps the sliders and key shapes")
	# Errors are said in words.
	_write_layers(dir.path_join("bad.json"), false)
	var bad := PuppeteerRigBuilder.import_layers(dir.path_join("bad.json"), dir.path_join("bad.puppet"))
	check(not bad.get("ok", false) and String(bad["error"]).contains("missing.png"), "a missing picture is named: %s" % bad["error"])
	var nothing := PuppeteerRigBuilder.import_layers(dir.path_join("nope.json"), dir.path_join("nope.puppet"))
	check(not nothing.get("ok", false), "a missing layer list is an error")
	var f := FileAccess.open(dir.path_join("dup.json"), FileAccess.WRITE)
	f.store_string('{"width":64,"height":64,"layers":[{"name":"a","file":"face.png"},{"name":"a","file":"face.png"}]}')
	f.close()
	var dup := PuppeteerRigBuilder.import_layers(dir.path_join("dup.json"), dir.path_join("dup.puppet"))
	check(String(dup["error"]).contains("used twice"), "a name used twice is refused")
	f = FileAccess.open(dir.path_join("esc.json"), FileAccess.WRITE)
	f.store_string('{"width":64,"height":64,"layers":[{"name":"a","file":"../face.png"}]}')
	f.close()
	check(not PuppeteerRigBuilder.import_layers(dir.path_join("esc.json"), dir.path_join("esc.puppet")).get("ok", false), "a picture outside the folder is refused")


func _cli(args: Array) -> Dictionary:
	var out := []
	var all := ["--headless", "--path", ProjectSettings.globalize_path("res://"), "-s", "res://addons/puppeteer/editor/puppet_cli.gd", "--"]
	all.append_array(args)
	var code := OS.execute(OS.get_executable_path(), all, out, true)
	return {"code": code, "text": String(out[0]) if not out.is_empty() else ""}


func test_cli() -> void:
	var fig := dir.path_join("cli.puppet")
	var r := _cli(["import-layers", dir.path_join("layers.json"), fig])
	check(r["code"] == 0 and r["text"].contains("Created the figure"), "import-layers works (%d)" % r["code"])
	r = _cli(["info", fig])
	check(r["code"] == 0 and r["text"].contains("role: face") and r["text"].contains("head [part]"), "info lists the layers with roles")
	r = _cli(["presets", fig])
	check(r["code"] == 0 and r["text"].contains("Added"), "presets add sliders")
	r = _cli(["validate", fig])
	check(r["code"] == 0 and r["text"].contains("OK"), "validate passes")
	r = _cli(["call", fig, "add_parameter", '["smile","Smile","Mouth",-1,1,0]'])
	check(r["code"] == 0 and r["text"].contains("OK: add_parameter"), "call adds a slider")
	r = _cli(["call", fig, "add_parameter", '["smile","Smile","Mouth",-1,1,0]'])
	check(r["code"] == 1 and r["text"].contains("refused"), "the same call again is refused with exit 1")
	r = _cli(["call", fig, "set_key_value", '["head.mouth","translate",["smile"],[1],[0,-6]]'])
	check(r["code"] == 1 and r["text"].contains("put it in a group"), "a property the node cannot take is explained (%s)" % r["text"].strip_edges().get_slice("\n", 1))
	r = _cli(["call", fig, "add_group", '[["head.mouth"],"Mouth group"]'])
	check(r["code"] == 0 and r["text"].contains("-> group"), "add_group makes a part around a layer (%s)" % r["text"].strip_edges().get_slice("\n", 1))
	r = _cli(["call", fig, "set_key_value", '["group","translate",["smile"],[1],[0,-6]]'])
	check(r["code"] == 0, "call sets a key shape on the group (%s)" % r["text"].strip_edges().get_slice("\n", 1))
	r = _cli(["call", fig, "add_curve", '[["head.hair_side_l"],5,true]'])
	check(r["code"] == 0 and r["text"].contains("-> curve"), "call returns the id of a new curve (%s)" % r["text"].strip_edges().get_slice("\n", 1))
	r = _cli(["call", fig, "add_curve", '[["nothing"],5,true]'])
	check(r["code"] == 1 and r["text"].contains("refused"), "a curve around a layer that does not exist is refused")
	r = _cli(["call", fig, "add_chain", '["hair_side_l",[{"param":"ParamAngleX","weight":1.0,"kind":"x"}],[],{"segments":4,"length":260,"stiffness":"low","bend":"curve"}]'])
	check(r["code"] == 0, "call adds a chain that bends the curve (%s)" % r["text"].strip_edges().get_slice("\n", 1))
	r = _cli(["call", fig, "add_parameter", '["x"]'])
	check(r["code"] == 1 and r["text"].contains("takes 6 arguments"), "a wrong argument count is explained")
	r = _cli(["call", fig, "save", "[]"])
	check(r["code"] == 1 and r["text"].contains("not an editing step"), "only editing steps can be called")
	r = _cli(["points", fig, "curve"])
	check(r["code"] == 0 and r["text"].contains("curve with 5 control points"), "points lists a curve")
	r = _cli(["points", fig, "nothing"])
	check(r["code"] == 1 and r["text"].contains("no node named"), "points names an unknown node")
	r = _cli(["check", fig, "--quick"])
	check(r["code"] == 0 and r["text"].contains("Deformation check: OK"), "check passes on the imported figure (%s)" % r["text"].strip_edges().get_slice("\n", 1))
	r = _cli(["render", fig, dir.path_join("x.png")])
	check(r["code"] == 1 and r["text"].contains("needs a display"), "render says what it needs when headless")
	r = _cli(["bogus"])
	check(r["code"] == 2, "an unknown command exits with 2")
	r = _cli(["methods"])
	check(r["code"] == 0 and r["text"].contains("add_chain(") and not r["text"].contains("set_state("), "methods lists the editing steps")


func test_skill() -> void:
	var text := FileAccess.get_file_as_string("res://addons/puppeteer/skills/create-figure/SKILL.md")
	check(text.begins_with("---\nname: puppeteer-create-figure") and text.contains("import-layers"), "the skill file is there")
	var filter := FileAccess.get_file_as_string("res://addons/puppeteer/editor/export_filter.gd")
	check(filter.contains("addons/puppeteer/skills/"), "the export filter leaves the skill out")
	# every command the skill names is a command of the tool
	var cli := FileAccess.get_file_as_string("res://addons/puppeteer/editor/puppet_cli.gd")
	for cmd in ["import-layers", "import-psd", "presets", "points", "methods", "call", "check", "render", "info", "validate"]:
		check(cli.contains('"%s"' % cmd), "command %s exists" % cmd)
	# every method the skill calls exists and is allowed
	var methods := _cli(["methods"])["text"] as String
	for m in ["add_parameter", "set_key_value", "add_offsets", "add_lattice", "add_curve", "add_chain", "add_expression", "set_expression_entry", "add_motion", "set_motion_key", "set_curve_interp"]:
		check(text.contains(m) and methods.contains(m + "("), "the skill's step %s is a real editing step" % m)


func test_hana() -> void:
	# The demo character that was built only with the steps of the skill.
	var path := "res://addons/puppeteer/demo/hana/hana.puppet"
	var doc := PuppeteerDocument.load_file(path)
	check(doc != null and PuppeteerFigureData.validate(doc.document).is_empty(), "hana.puppet is valid")
	if doc == null:
		return
	check((doc.document["chains"] as Array).size() == 3 and (doc.document["expressions"] as Array).size() == 3 and (doc.document["motions"] as Array).size() == 3, "hana has 3 chains, 3 expressions, 3 motions")
	var roles := PuppeteerPresets.find_roles(doc.document)
	check(roles.has("hair_side_l") and roles.has("eye_l") and roles.has("mouth_inner"), "its layers were found by name")
	var report := PuppeteerRigCheck.check_data(doc.make_figure_data(), root, {"quick": true})
	check(report["ok"] and report["warnings"] == 0, "the deformation check of hana is clean (%s)" % PuppeteerRigCheck.describe(report).get_slice("\n", 0))
	var f := PuppeteerFigure.new()
	f.data = doc.make_figure_data()
	f.set_process(false)
	root.add_child(f)
	var rt := f.get_backend() as PuppeteerRuntime
	rt.play_motion("shake")
	var start := rt.get_mesh_vertices("head.hair_side_l").duplicate()
	var moved := 0.0
	for i in 60:
		rt.advance(1.0 / 60.0)
		var v := rt.get_mesh_vertices("head.hair_side_l")
		moved = maxf(moved, v[v.size() - 1].distance_to(start[v.size() - 1]))
	check(moved > 10.0, "the hair of hana swings when the head shakes (%f px)" % moved)
	f.queue_free()
	# the same seed gives the same blinks
	var series: Array = []
	for run in 2:
		var g := PuppeteerFigure.new()
		g.data = doc.make_figure_data()
		g.random_seed = 4242
		g.blink_interval = 0.4
		g.auto_breath = false
		g.look_at_mouse = false
		g.set_process(false)
		root.add_child(g)
		var values := []
		for i in 600:
			g._process(1.0 / 60.0)
			values.append(g.get_parameter("ParamEyeLOpen"))
		series.append(values)
		g.queue_free()
	check(series[0] == series[1] and (series[0] as Array).min() < 0.5, "two figures with the same random_seed blink at the same times")
