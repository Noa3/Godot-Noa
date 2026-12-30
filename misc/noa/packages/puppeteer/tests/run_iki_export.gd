extends SceneTree
## Checks of saving a figure as ".iki": the file passes the format's rules, what Iki cannot carry is in the report, and the
## saved model, evaluated by an independent evaluation of the Iki rules (the one of run_iki.gd), puts every layer where the
## figure's own runtime puts it.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_iki_export.gd
## With a path after "--", that .iki file is read, saved again and the report printed (for looking at real files).

const Ref := preload("res://tests/run_iki.gd")

var failures := 0
var checks := 0


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	var args := OS.get_cmdline_user_args()
	if not args.is_empty():
		_look_at(args[0])
		quit(0)
		return
	test_presets_roundtrip()
	test_features_and_losses()
	test_refusals()
	test_occlusion()
	test_files()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


func _look_at(path: String) -> void:
	var imported := PuppeteerIkiImport.import_file(path)
	if not imported["ok"]:
		print(imported["error"])
		return
	var r := PuppeteerIkiExport.export_document(imported["document"], imported["images"])
	print(PuppeteerIkiExport.describe(r["report"]))


# ---------------------------------------------------------------------------------------------------------------

func rect_mesh(id: String, nm: String, r: Rect2) -> Dictionary:
	return {"id": id, "type": "mesh", "name": nm, "parent": "", "texture": 0,
		"vertices": [r.position.x, r.position.y, r.end.x, r.position.y, r.position.x, r.end.y, r.end.x, r.end.y],
		"uvs": [0, 0, 1, 0, 0, 1, 1, 1], "indices": [0, 1, 2, 2, 1, 3], "draw_order": 0}


func white() -> Array[Image]:
	var img := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	img.fill(Color.WHITE)
	return [img] as Array[Image]


func head_figure() -> PuppeteerDocument:
	var nodes := [
		rect_mesh("l_back", "Hair back", Rect2(-80, -110, 160, 260)),
		rect_mesh("l_body", "Body", Rect2(-90, 100, 180, 120)),
		rect_mesh("l_face", "Face", Rect2(-60, -100, 120, 200)),
		rect_mesh("l_eyel", "Eye L", Rect2(-40, -30, 24, 16)),
		rect_mesh("l_eyer", "Eye R", Rect2(16, -30, 24, 16)),
		rect_mesh("l_irisl", "iris_L", Rect2(-34, -30, 12, 16)),
		rect_mesh("l_irisr", "Iris R", Rect2(22, -30, 12, 16)),
		rect_mesh("l_nose", "Nose", Rect2(-6, -10, 12, 20)),
		rect_mesh("l_inner", "Mouth open", Rect2(-14, 40, 28, 12)),
		rect_mesh("l_lipl", "lip lower", Rect2(-16, 48, 32, 8)),
		rect_mesh("l_front", "HairFront", Rect2(-66, -120, 132, 50)),
		rect_mesh("l_sidel", "Hair Side L", Rect2(-84, -80, 18, 160)),
		rect_mesh("l_sider", "Hair Side R", Rect2(66, -80, 18, 160)),
	]
	var doc := {"format": "puppeteer-figure", "version": 1, "name": "Boxes", "textures": ["a.png"], "nodes": nodes, "parameters": [], "bindings": [], "expressions": [], "motions": [], "physics": []}
	return PuppeteerDocument.from_parts(doc, white(), "user://boxes.puppet")


func runtime_of(doc: PuppeteerDocument) -> PuppeteerRuntime:
	var host := Node2D.new()
	root.add_child(host)
	var rt := PuppeteerRuntime.new()
	check(rt.setup(host, doc.make_figure_data()) == OK, "the runtime loads the figure: %s" % rt.get_error_text())
	return rt


func full_params(doc: Dictionary, values: Dictionary) -> Dictionary:
	var out := {}
	for p: Dictionary in doc["parameters"]:
		out[p["id"]] = float(values.get(p["id"], p["default"]))
	return out


func compare(doc: PuppeteerDocument, iki: Dictionary, sets: Array, skip := [], loose := {}) -> void:
	var rt := runtime_of(doc)
	for values: Dictionary in sets:
		var params := full_params(doc.document, values)
		for p in rt._params:
			rt.set_parameter((p as PuppeteerParameter).id, params[(p as PuppeteerParameter).id])
		rt.advance(0.0)
		var ref := Ref.evaluate_model(iki, params)
		for id: String in ref:
			if skip.has(id):
				continue
			var got := rt.get_mesh_vertices(id)
			var want: PackedVector2Array = ref[id]
			check(got.size() == want.size(), "%s has %d points" % [id, want.size()])
			if got.size() != want.size():
				continue
			var worst := 0.0
			for i in got.size():
				worst = maxf(worst, got[i].distance_to(Vector2(want[i].x, -want[i].y)))
			check(worst < float(loose.get(id, 0.02)), "%s matches the saved model within %.2f px (worst %.4f) for %s" % [id, float(loose.get(id, 0.02)), worst, str(values)])


func test_presets_roundtrip() -> void:
	var doc := head_figure()
	var report := doc.apply_presets([])
	check((report["applied"] as Array).size() == 9, "presets applied: %s" % str(report["skipped"]))
	var result := PuppeteerIkiExport.export_document(doc.document, doc.images)
	check(result["ok"], "the rigged figure exports: %s" % result["error"])
	if not result["ok"]:
		return
	var iki: Dictionary = result["iki"]
	# through JSON, as a file would
	var parsed: Variant = JSON.parse_string(JSON.stringify(iki, "", false, true))
	check(parsed is Dictionary and PuppeteerIkiExport.check(parsed).is_empty(), "the saved model passes the format's rules after a trip through JSON: %s" % str(PuppeteerIkiExport.check(parsed) if parsed is Dictionary else "not a dictionary"))
	check((iki["parts"] as Array).size() == 15 and iki.has("deformers"), "every layer is a part (%d) and the groups and lattices are deformers (%d)" % [(iki["parts"] as Array).size(), (iki.get("deformers", []) as Array).size()])
	check(iki["generator"]["tool"].begins_with("puppeteer@"), "the file says what wrote it")
	var rep: Dictionary = result["report"]
	check((rep["approximated"] as Array).any(func(s: String) -> bool: return "Curve" in s and "lattice" in s), "curves are reported as saved as lattices")
	check((rep["approximated"] as Array).any(func(s: String) -> bool: return "Springs" in s), "springs are reported as approximated")
	check((rep["skipped"] as Array).is_empty(), "nothing is dropped: %s" % str(rep["skipped"]))
	var sets := [
		{}, {"ParamAngleX": 30.0}, {"ParamAngleX": -17.0, "ParamAngleY": 22.0, "ParamEyeLOpen": 0.2, "ParamMouthOpenY": 0.7},
		{"ParamAngleZ": 25.0, "ParamEyeBallX": 0.6, "ParamEyeBallY": -0.4, "ParamBreath": 1.0, "ParamHairSway": 0.8}, {"ParamHairSway": -1.0, "ParamEyeROpen": 0.0},
	]
	compare(doc, iki, sets, [], {"l_sidel": 1.0, "l_sider": 1.0, "l_irisl": 0.5, "l_irisr": 0.5, "l_eyel": 2.0, "l_eyer": 2.0, "l_eyel_closed": 2.5, "l_eyer_closed": 2.5}) # an iris or eye group (matrix deformer) inside a warp: Iki places it approximately
	# and Puppeteer reads the file it wrote
	var back := PuppeteerIkiImport.import_model(parsed)
	check(back["ok"] and (back["report"]["skipped"] as Array).is_empty(), "the importer reads the saved file back without losses: %s" % str(back["report"]["skipped"]))


func features_figure() -> PuppeteerDocument:
	var m1 := rect_mesh("m1", "Two sliders", Rect2(-50, -50, 40, 40))
	var m2 := rect_mesh("m2", "In group", Rect2(10, -50, 40, 40))
	m2["parent"] = "g"
	var m3 := rect_mesh("m3", "Hidden", Rect2(-50, 10, 20, 20))
	m3["hidden"] = true
	var m4 := rect_mesh("m4", "Mask", Rect2(10, 10, 40, 40))
	m4["mask_only"] = true
	var m5 := rect_mesh("m5", "Masked", Rect2(20, 20, 40, 40))
	m5["masks"] = ["m4"]
	m5["draw_order"] = 5
	var m6 := rect_mesh("m6", "Added", Rect2(-50, 60, 40, 20))
	m6["blend"] = "add"
	m6["color"] = [0.5, 0.25, 1.0, 1.0]
	m6["opacity"] = 0.5
	var group := {"id": "g", "type": "part", "name": "Group", "parent": "", "origin": [0, 0]}
	var doc := {"format": "puppeteer-figure", "version": 1, "name": "Features", "textures": ["a.png"], "nodes": [m1, group, m2, m3, m4, m5, m6],
		"parameters": [
			{"id": "A", "min": -1.0, "max": 1.0, "default": 0.0, "group": "G"}, {"id": "B", "min": -1.0, "max": 1.0, "default": 0.0},
			{"id": "C", "min": 0.0, "max": 1.0, "default": 0.0}, {"id": "ParamBreath", "min": 0.0, "max": 1.0, "default": 0.0, "repeat": true},
		],
		"bindings": [
			{"node": "m1", "property": "offsets", "params": ["A", "B"], "keys": [[-1.0, 0.0, 1.0], [-1.0, 1.0]],
				"values": [[3, 0, 0, 0, 0, 0, 0, 0], [0, 4, 0, 0, 0, 0, 0, 0], [0, 0, 5, 1, 0, 0, 0, 0], [0, 0, 0, 0, 0, 0, 0, 0], [0, 0, 0, 0, 2, 2, 0, 0], [0, 0, 0, 0, 0, 0, 6, 0]]},
			{"node": "g", "property": "rotate", "params": ["C"], "keys": [0.0, 0.5, 1.0], "values": [0.0, 40.0, 45.0]},
			{"node": "m1", "property": "draw_order", "params": ["C"], "keys": [0.0, 1.0], "values": [0.0, 3.0]},
		],
		"expressions": [{"id": "happy", "fade": 0.3, "entries": [{"param": "A", "blend": "add", "value": 0.5}, {"param": "C", "blend": "overwrite", "value": 1.0}]}],
		"motions": [
			{"id": "Idle", "loop": false, "duration": 2.0, "fade_in": 0.2, "fade_out": 0.2, "curves": [{"param": "A", "interp": "smooth", "keys": [[0.0, 0.0], [1.0, 1.0], [1.0, 0.5], [2.0, 0.0]]}]},
			{"id": "sway", "loop": true, "duration": 3.0, "curves": [{"param": "A", "interp": "linear", "keys": [[0.0, -1.0], [3.0, 1.0]]}, {"param": "ParamBreath", "keys": [[0.0, 0.0], [3.0, 1.0]]}]},
		],
		"physics": [{"id": "s1", "frequency": 2.0, "damping_ratio": 0.3, "kick": 1.0, "inputs": [{"param": "A", "weight": 1.0}], "output": {"param": "B", "scale": 0.5}}],
		"hit_areas": [{"id": "face", "node": "m1"}], "standard": {"angle_x": "A"},
	}
	return PuppeteerDocument.from_parts(doc, white(), "user://features.puppet")


func test_features_and_losses() -> void:
	var doc := features_figure()
	check(doc.validate().is_empty(), "the test figure is valid: %s" % str(doc.validate()))
	var result := PuppeteerIkiExport.export_document(doc.document, doc.images)
	check(result["ok"], "exports: %s" % result["error"])
	if not result["ok"]:
		return
	var iki: Dictionary = result["iki"]
	var rep: Dictionary = result["report"]
	var skipped := "\n".join(PackedStringArray(rep["skipped"]))
	var approx := "\n".join(PackedStringArray(rep["approximated"]))
	check("add blend mode" in skipped or "blend mode" in skipped, "the blend mode is reported")
	check("draw order" in skipped, "the draw order key shape is reported")
	check("Hit areas" in skipped, "hit areas are reported")
	check("straight line" in approx, "a key shape that is not a straight line is reported")
	check("Hidden layers" in approx and "only masks" in approx, "hidden and mask-only layers are reported")
	check("kick" in approx and "repeat" in approx and "standard slider names" in approx, "kick, repeat and standard names are reported")
	check("Idle_motion" in approx, "the renamed motion is reported")
	var parts := {}
	for p: Dictionary in iki["parts"]:
		parts[p["id"]] = p
	check(parts["m1"].has("warps2d") and parts["m1"]["warps2d"][0]["valuesX"] == [-1.0, 0.0, 1.0] and parts["m1"]["warps2d"][0]["valuesY"] == [-1.0, 1.0], "a two-slider key shape becomes a keyform grid")
	check(parts["m3"]["transform"]["opacity"] == 0.0, "the hidden layer has opacity 0")
	check(parts["m5"]["clip"]["masks"] == ["m4"], "the mask reference stays")
	check(absf(parts["m6"]["transform"]["opacity"] - 0.5) < 0.0001 and parts["m6"]["color"] == [0.5, 0.25, 1.0, 1.0], "colour and opacity stay")
	check(iki["motions"].has("Idle_motion") and iki["loops"].has("sway") and not iki["motions"].has("Idle"), "a one-shot named Idle is renamed, loops go to loops")
	check((iki["loops"]["sway"][0]["curves"] as Array).size() == 1, "a loop does not animate ParamBreath: %s" % str(iki["loops"]["sway"][0]["curves"]))
	check((iki["motions"]["Idle_motion"][0]["curves"][0]["keys"] as Array).size() == 3, "keys at the same time are merged")
	check(iki["expressions"][0]["fadeIn"] == 0.3 and iki["expressions"][0]["parameters"].size() == 2, "the expression carries over")
	check(absf(iki["physics"][0]["stiffness"] - pow(TAU * 2.0, 2.0)) < 0.001 and absf(iki["physics"][0]["damping"] - 2.0 * 0.3 * TAU * 2.0) < 0.001, "spring constants come from frequency and damping")
	# order: m5 has draw_order 5 and so is last; the order numbers are ranks
	check(parts["m5"]["order"] == 5 and parts["m1"]["order"] == 0, "draw order becomes ranks")
	# values: the two-slider shape at its keys and in between, the group's turn at the ends of its slider
	var sets := [{}, {"A": -1.0, "B": 1.0}, {"A": 1.0, "B": -1.0}, {"A": 0.5, "B": 0.25}, {"C": 1.0}, {"C": 0.0, "A": 0.3}]
	compare(doc, iki, sets, ["m3"])


func occlusion_figure(extra := {}) -> PuppeteerDocument:
	var body := rect_mesh("body", "Body", Rect2(-50, -50, 100, 100))
	body["occluded_by"] = ["hand"]
	body["occlusion"] = 0.8
	var hand := rect_mesh("hand", "Hand", Rect2(0, -50, 60, 100))
	hand["draw_order"] = 5
	var doc := {"format": "puppeteer-figure", "version": 1, "name": "Occ", "textures": ["a.png"], "nodes": [body, hand],
		"parameters": [{"id": "A", "min": -1.0, "max": 1.0, "default": 0.0}, {"id": "B", "min": 0.0, "max": 1.0, "default": 0.0}],
		"bindings": [{"node": "body", "property": "occlusion", "params": ["A"], "keys": [-1.0, 0.0, 1.0], "values": [0.0, 0.5, 1.0]}],
		"expressions": [], "motions": [], "physics": []}
	doc.merge(extra, true)
	return PuppeteerDocument.from_parts(doc, white(), "user://occ.puppet")


func test_occlusion() -> void:
	var doc := occlusion_figure()
	check(doc.validate().is_empty(), "the occlusion figure is valid: %s" % str(doc.validate()))
	var r := PuppeteerIkiExport.export_document(doc.document, doc.images)
	check(r["ok"], "a figure with occlusion exports: %s" % r["error"])
	if not r["ok"]:
		return
	var parts := {}
	for p: Dictionary in r["iki"]["parts"]:
		parts[p["id"]] = p
	var oc: Dictionary = parts["body"].get("occlusion", {})
	check(oc.get("by", []) == ["hand"] and oc.get("parameter", "") == "A", "the occluders and the slider are written: %s" % str(oc))
	var amounts := []
	for st: Dictionary in oc.get("stops", []):
		amounts.append(snappedf(float(st["amount"]), 0.0001))
	check(amounts == [0.0, 0.4, 0.8], "the stops are the rest amount times the key shape: %s" % str(amounts))
	check(not parts["hand"].has("occlusion"), "the occluder itself is a plain part")
	check((r["report"]["skipped"] as Array).is_empty(), "nothing is reported as lost: %s" % str(r["report"]["skipped"]))
	# back: the importer reads it
	var back := PuppeteerIkiImport.import_model(r["iki"])
	check(back["ok"] and (back["report"]["skipped"] as Array).is_empty(), "the importer reads occlusion without losses: %s" % str(back["report"]["skipped"]))
	var nodes := {}
	for n: Dictionary in back["document"]["nodes"]:
		nodes[n["id"]] = n
	check(nodes["body"].get("occluded_by", []) == ["hand"], "the mesh is occluded by the hand again")
	var bi := PuppeteerKeyShapes.find_binding(back["document"], "body", "occlusion", ["A"])
	check(not bi.is_empty() and bi["keys"] == [-1.0, 0.0, 1.0] and bi["values"] == [0.0, 0.4, 0.8], "and the key shape comes back: %s" % str(bi))
	check(PuppeteerFigureData.validate(back["document"]).is_empty(), "the imported figure is valid")
	# a constant amount is one stop (written on the first slider that is not a spring's output)
	var constant := occlusion_figure({"bindings": []})
	var rc := PuppeteerIkiExport.export_document(constant.document, constant.images)
	var oc2: Dictionary = {}
	for p: Dictionary in rc["iki"]["parts"]:
		if p["id"] == "body":
			oc2 = p["occlusion"]
	check((oc2["stops"] as Array).size() == 1 and absf(float(oc2["stops"][0]["amount"]) - 0.8) < 0.0001, "a constant amount is one stop: %s" % str(oc2))
	var back2 := PuppeteerIkiImport.import_model(rc["iki"])
	var n2 := {}
	for n: Dictionary in back2["document"]["nodes"]:
		n2[n["id"]] = n
	check(absf(float(n2["body"]["occlusion"]) - 0.8) < 0.0001 and (back2["document"]["bindings"] as Array).is_empty(), "and comes back as the mesh's own amount")
	# Iki's rules: no layer both masked and occluded; occluders are not masked or occluded
	var both := occlusion_figure()
	both.document["nodes"][0]["masks"] = ["hand"]
	check(not PuppeteerFigureData.validate(both.document).is_empty(), "the figure refuses masks together with occlusion itself")
	var chained := occlusion_figure()
	chained.document["nodes"][1]["occluded_by"] = ["body"]
	var rch := PuppeteerIkiExport.export_document(chained.document, chained.images)
	var parts3 := {}
	for p: Dictionary in rch["iki"]["parts"]:
		parts3[p["id"]] = p
	check(rch["ok"] and "itself masked or occluded" in "\n".join(PackedStringArray(rch["report"]["skipped"])), "an occluder that is occluded itself is reported and left out of the file")
	check(PuppeteerIkiExport.check(rch["iki"]).is_empty(), "and the file still passes the rules: %s" % str(PuppeteerIkiExport.check(rch["iki"])))
	var bad := (r["iki"] as Dictionary).duplicate(true)
	for p: Dictionary in bad["parts"]:
		if p["id"] == "body":
			p["occlusion"]["by"] = ["body"]
	check(not PuppeteerIkiExport.check(bad).is_empty(), "the rules refuse a part that occludes itself")
	# a figure with no slider cannot say how much
	var none := occlusion_figure({"parameters": [], "bindings": []})
	var rn := PuppeteerIkiExport.export_document(none.document, none.images)
	check(rn["ok"] and "needs a slider" in "\n".join(PackedStringArray(rn["report"]["skipped"])), "without a slider the occlusion is reported as not saved")


func test_refusals() -> void:
	var doc := features_figure()
	var other := doc.document.duplicate(true)
	other["backend"] = "cubism"
	check(not PuppeteerIkiExport.export_document(other, doc.images)["ok"], "a figure of another backend is refused")
	var no_pictures := PuppeteerIkiExport.export_document(doc.document, [] as Array[Image])
	check(no_pictures["ok"] == false or (no_pictures["report"]["skipped"] as Array).size() > 0, "meshes without a picture are reported")
	var empty := {"format": "puppeteer-figure", "version": 1, "textures": [], "nodes": [], "parameters": []}
	var r := PuppeteerIkiExport.export_document(empty, [] as Array[Image])
	check(r["ok"] == false or (r["iki"]["parts"] as Array).is_empty(), "an empty figure does not crash")
	# the checker itself: a few broken models
	var good := PuppeteerIkiExport.export_document(doc.document, doc.images)["iki"].duplicate(true) as Dictionary
	check(PuppeteerIkiExport.check(good).is_empty(), "the checker accepts a good model")
	var bad := good.duplicate(true)
	bad["parts"][0]["mesh"]["indices"] = [0, 1, 99]
	check(not PuppeteerIkiExport.check(bad).is_empty(), "the checker refuses a bad index")
	bad = good.duplicate(true)
	bad["parts"][0]["bindings"] = [{"parameter": "nope", "channel": "rotate", "from": 0, "to": 1}]
	check(not PuppeteerIkiExport.check(bad).is_empty(), "the checker refuses an unknown slider")
	bad = good.duplicate(true)
	bad["parts"][1]["id"] = bad["parts"][0]["id"]
	check(not PuppeteerIkiExport.check(bad).is_empty(), "the checker refuses a repeated part id")


func test_files() -> void:
	var dir := "user://iki_export_test"
	DirAccess.make_dir_recursive_absolute(dir)
	var doc := head_figure()
	doc.apply_presets([])
	var path := dir.path_join("boxes.iki")
	var r := PuppeteerIkiExport.export_file(doc, path)
	check(r["ok"] and FileAccess.file_exists(path), "the file is written")
	var back := PuppeteerIkiImport.import_file(path)
	check(back["ok"], "and reads back: %s" % back["error"])
	var bad := PuppeteerIkiExport.export_file(doc, "user://does/not/exist/x.iki")
	check(not bad["ok"] and "Cannot write" in String(bad["error"]), "a path that cannot be written is an error with a message")
	# the studio: Save as .iki
	var studio := PuppeteerStudio.new()
	root.add_child(studio)
	studio.set_document(doc)
	check(studio.save_iki(dir.path_join("studio.iki")) and FileAccess.file_exists(dir.path_join("studio.iki")), "the Studio saves an .iki")
	studio.queue_free()
