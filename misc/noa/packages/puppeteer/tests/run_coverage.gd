extends SceneTree
## Checks of the coverage check (layers against the picture they were cut from), of the edge clean-up and of the notes the presets
## give about what the layer names leave out. Pictures are drawn in code (a round head, a body, a wing): nothing from a real figure.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_coverage.gd
## (run `godot --headless --editor --quit` once before)

var failures := 0
var checks := 0
var dir := ""

const W := 400
const H := 500
const BG := Color.WHITE
const SKIN := Color("e8b890")
const BLUE := Color("3050a0")
const GRAY := Color("a8a8c8")


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	dir = OS.get_temp_dir().path_join("puppeteer_coverage_test")
	OS.execute("rm", ["-rf", dir])
	DirAccess.make_dir_recursive_absolute(dir)
	_make_art()
	test_coverage()
	test_files_and_import()
	test_edge_clean()
	test_notes()
	test_cli()
	await test_studio()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(1 if failures > 0 else 0)


func _head_hit(x: int, y: int) -> bool:
	return Vector2(x + 0.5 - 200, y + 0.5 - 110).length() <= 70.0


func _body_hit(x: int, y: int) -> bool:
	return x >= 130 and x < 270 and y >= 200 and y < 420


func _wing_hit(x: int, y: int) -> bool:
	return x >= 280 and x < 390 and y >= 200 and y < 330


## The picture: a white page with the three shapes on it.
func _picture() -> Image:
	var img := Image.create(W, H, false, Image.FORMAT_RGBA8)
	img.fill(BG)
	for y in H:
		for x in W:
			if _head_hit(x, y):
				img.set_pixel(x, y, SKIN)
			elif _body_hit(x, y):
				img.set_pixel(x, y, BLUE)
			elif _wing_hit(x, y):
				img.set_pixel(x, y, GRAY)
	return img


## A layer: the shape [param hit] inside [param rect], transparent elsewhere; with [param halo] px of opaque white around it.
func _layer(rect: Rect2i, hit: Callable, color: Color, halo := 0) -> Image:
	var r := rect.grow(halo)
	var img := Image.create(r.size.x, r.size.y, false, Image.FORMAT_RGBA8)
	img.fill(Color(0, 0, 0, 0))
	for y in r.size.y:
		for x in r.size.x:
			var cx := r.position.x + x
			var cy := r.position.y + y
			if hit.call(cx, cy):
				img.set_pixel(x, y, color)
			elif halo > 0:
				img.set_pixel(x, y, Color.WHITE) # a rectangular rim: the shapes of this test are rectangles
	return img


func _make_art() -> void:
	_picture().save_png(dir.path_join("picture.png"))
	_layer(Rect2i(130, 40, 140, 140), _head_hit, SKIN).save_png(dir.path_join("head.png"))
	_layer(Rect2i(130, 200, 140, 220), _body_hit, BLUE).save_png(dir.path_join("body.png"))
	_layer(Rect2i(280, 200, 110, 130), _wing_hit, GRAY).save_png(dir.path_join("wing.png"))
	_layer(Rect2i(130, 200, 140, 220), _body_hit, BLUE, 10).save_png(dir.path_join("body_halo.png"))
	_write(dir.path_join("full.json"), ["head", "body", "wing"], true)
	_write(dir.path_join("nowing.json"), ["head", "body"], true)
	_write(dir.path_join("halo.json"), ["head", "body_halo", "wing"], true)
	_write(dir.path_join("nopicture.json"), ["head", "body", "wing"], false)


func _write(path: String, files: Array, with_picture: bool) -> void:
	var places := {"head": [130, 40, "Head"], "body": [130, 200, "Body"], "wing": [280, 200, "Wing"], "body_halo": [120, 190, "Body"]}
	var layers := []
	for f: String in files:
		layers.append({"name": String(places[f][2]), "file": f + ".png", "x": places[f][0] if f != "body_halo" else 120, "y": places[f][1] if f != "body_halo" else 190})
	var spec := {"width": W, "height": H, "layers": layers}
	if with_picture:
		spec["picture"] = "picture.png"
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(JSON.stringify(spec))
	f.close()


func test_coverage() -> void:
	var full := PuppeteerRigBuilder.read_layers(dir.path_join("full.json"))
	check(full["picture"] == dir.path_join("picture.png"), "read_layers returns the picture path")
	var pic := PuppeteerCoverage.load_picture(dir.path_join("picture.png"))
	var r := PuppeteerCoverage.analyze(full, pic)
	check(r["ok"] and float(r["covered"]) > 0.98 and (r["gaps"] as Array).is_empty() and float(r["outside"]) < 0.01, "all three shapes in layers: covered %s, outside %s" % [r.get("covered"), r.get("outside")])
	check(PuppeteerCoverage.notes(r).is_empty() and PuppeteerCoverage.describe(r).begins_with("100 %") or PuppeteerCoverage.describe(r).begins_with("99 %"), "nothing to warn about: " + PuppeteerCoverage.describe(r))
	var nowing := PuppeteerRigBuilder.read_layers(dir.path_join("nowing.json"))
	r = PuppeteerCoverage.analyze(nowing, pic)
	check(r["ok"] and absf(float(r["covered"]) - 0.764) < 0.03, "without the wing about 76 %% is covered: %s" % r.get("covered"))
	var gaps: Array = r["gaps"]
	check(gaps.size() == 1 and absf(float(gaps[0]["share"]) - 0.236) < 0.03, "one gap of about 24 %%: %s" % str(gaps))
	if gaps.size() == 1:
		var rect: Rect2i = gaps[0]["rect"]
		check(rect.intersects(Rect2i(280, 200, 110, 130)) and rect.size.x < 160 and rect.size.y < 160, "the gap is where the wing is: %s" % str(rect))
	var notes := PuppeteerCoverage.notes(r)
	check(notes.size() == 1 and notes[0].contains("Only 76 %") and notes[0].contains("Biggest gaps: x 2"), "a warning names the share and the gap: %s" % str(notes))
	var overlay: Image = r["overlay"]
	check(overlay.get_width() == W and overlay.get_pixel(330, 260).r > 0.8 and overlay.get_pixel(330, 260).b < 0.5, "the overlay shows the gap in red")
	check(overlay.get_pixel(200, 300).r < 0.5, "and covered figure dimmed")
	var halo := PuppeteerRigBuilder.read_layers(dir.path_join("halo.json"))
	r = PuppeteerCoverage.analyze(halo, pic)
	check(float(r["covered"]) > 0.98 and float(r["outside"]) > 0.08, "a halo covers nothing new but lies on background: outside %s" % r.get("outside"))
	notes = PuppeteerCoverage.notes(r)
	check(notes.size() == 1 and notes[0].contains("halo"), "a halo is reported: %s" % str(notes))
	# a picture with a transparent background
	var cut := pic.duplicate() as Image
	for y in H:
		for x in W:
			if cut.get_pixel(x, y) == BG:
				cut.set_pixel(x, y, Color(1, 1, 1, 0))
	r = PuppeteerCoverage.analyze(nowing, cut)
	check(absf(float(r["covered"]) - 0.764) < 0.03, "a transparent background gives the same answer: %s" % r.get("covered"))
	# refusals
	check(not PuppeteerCoverage.analyze(full, Image.create(100, 100, false, Image.FORMAT_RGBA8))["ok"], "a picture of another size is refused")
	var blank := Image.create(W, H, false, Image.FORMAT_RGBA8)
	blank.fill(BG)
	check(not PuppeteerCoverage.analyze(full, blank)["ok"], "a blank picture is refused")
	check(not PuppeteerCoverage.analyze(full, null)["ok"], "no picture is refused")


func test_files_and_import() -> void:
	check(PuppeteerCoverage.from_files(dir.path_join("nowing.json"))["ok"], "from_files reads the picture named in the layers.json")
	var r := PuppeteerCoverage.from_files(dir.path_join("nopicture.json"))
	check(not r["ok"] and String(r["error"]).contains("No picture"), "without a picture it says what is missing")
	check(PuppeteerCoverage.from_files(dir.path_join("nopicture.json"), dir.path_join("picture.png"))["ok"], "a picture can be given instead")
	check(not PuppeteerCoverage.from_files(dir.path_join("nopicture.json"), dir.path_join("nothing.png"))["ok"], "a missing picture file is refused")
	# an absolute picture path in the layers.json is ignored with a warning
	var bad := FileAccess.open(dir.path_join("bad.json"), FileAccess.WRITE)
	bad.store_string(JSON.stringify({"width": W, "height": H, "picture": "/etc/passwd", "layers": [{"name": "Head", "file": "head.png", "x": 130, "y": 40}]}))
	bad.close()
	var s := PuppeteerRigBuilder.read_layers(dir.path_join("bad.json"))
	check(s["picture"] == "" and (s["warnings"] as PackedStringArray).size() == 1, "a picture outside the folder is ignored with a warning")
	# the import tells
	var out := dir.path_join("nowing.puppet")
	var rep := PuppeteerRigBuilder.import_layers(dir.path_join("nowing.json"), out)
	check(rep["ok"] and rep.has("coverage") and rep["coverage"]["ok"], "the import carries the coverage")
	var warned := false
	for w in rep["warnings"]:
		warned = warned or String(w).contains("Only 76 %")
	check(warned, "and warns about the gap in its report")
	check(preload("res://addons/puppeteer/editor/psd_tools.gd").describe_report(rep).contains("Biggest gaps"), "the report text shows it")
	rep = PuppeteerRigBuilder.import_layers(dir.path_join("full.json"), dir.path_join("full.puppet"))
	check(rep["ok"] and (rep["warnings"] as PackedStringArray).is_empty(), "a complete figure gives no warning: %s" % str(rep["warnings"]))
	rep = PuppeteerRigBuilder.import_layers(dir.path_join("nopicture.json"), dir.path_join("np.puppet"))
	check(rep["ok"] and not rep.has("coverage"), "without a picture the import does not check")
	# the import with the edge clean-up: the halo goes before the pictures are packed
	rep = PuppeteerRigBuilder.import_layers(dir.path_join("halo.json"), dir.path_join("halo.puppet"))
	var halo_warned := false
	for w in rep["warnings"]:
		halo_warned = halo_warned or String(w).contains("halo")
	check(halo_warned, "the import reports the halo")
	rep = PuppeteerRigBuilder.import_layers(dir.path_join("halo.json"), dir.path_join("halo_clean.puppet"), {"clean_edges": {"background": Color.WHITE, "width": 12}})
	var cleaned := false
	var still_halo := false
	for w in rep["warnings"]:
		cleaned = cleaned or String(w).contains("Edge clean-up") and String(w).contains("1 layers changed")
		still_halo = still_halo or String(w).contains("halo")
	check(rep["ok"] and cleaned and not still_halo, "with the clean-up the halo is gone and the report says what changed: %s" % str(rep["warnings"]))


func test_edge_clean() -> void:
	# a red square with a 3 px opaque white rim, a dark outline in the middle of the rim colour test, and a half transparent mixed pixel
	var img := Image.create(20, 20, false, Image.FORMAT_RGBA8)
	img.fill(Color(0, 0, 0, 0))
	for y in range(2, 18):
		for x in range(2, 18):
			var rim := x < 5 or x > 14 or y < 5 or y > 14
			img.set_pixel(x, y, Color.WHITE if rim else Color.RED)
	var before_alpha := 0
	for y in 20:
		for x in 20:
			before_alpha += 1 if img.get_pixel(x, y).a > 0.5 else 0
	var r := PuppeteerEdgeClean.clean(img, Color.WHITE, 3)
	var out: Image = r["image"]
	check(int(r["removed"]) == 16 * 16 - 10 * 10, "a 3 px white rim is removed: %d" % int(r["removed"]))
	check(out.get_pixel(10, 10) == Color.RED and out.get_pixel(5, 5) == Color.RED and out.get_pixel(3, 3).a == 0.0, "the red inside stays, the rim is transparent")
	check(img.get_pixel(3, 3) == Color.WHITE, "the original image is not changed")
	r = PuppeteerEdgeClean.clean(img, Color.WHITE, 1)
	check(int(r["removed"]) == 16 * 16 - 14 * 14, "a width of 1 removes one pixel of rim: %d" % int(r["removed"]))
	# white that is not at the edge stays (a highlight inside the layer)
	var spot := img.duplicate() as Image
	for y in range(9, 11):
		for x in range(9, 11):
			spot.set_pixel(x, y, Color.WHITE)
	r = PuppeteerEdgeClean.clean(spot, Color.WHITE, 3)
	check((r["image"] as Image).get_pixel(9, 9) == Color.WHITE and int(r["removed"]) == 16 * 16 - 10 * 10, "white inside the layer is not touched")
	# a dark outline between rim and inside stops the peeling
	var outlined := Image.create(20, 20, false, Image.FORMAT_RGBA8)
	outlined.fill(Color(0, 0, 0, 0))
	for y in range(2, 18):
		for x in range(2, 18):
			var d := mini(mini(x - 2, 17 - x), mini(y - 2, 17 - y))
			outlined.set_pixel(x, y, Color.WHITE if d == 0 else (Color.BLACK if d == 1 else Color.WHITE))
	r = PuppeteerEdgeClean.clean(outlined, Color.WHITE, 3)
	check(int(r["removed"]) == 16 * 16 - 14 * 14 and (r["image"] as Image).get_pixel(3, 3) == Color.BLACK, "the peeling stops at a dark outline: %d" % int(r["removed"]))
	# a pixel that was mixed with white
	var mixed := Image.create(3, 3, false, Image.FORMAT_RGBA8)
	mixed.fill(Color(0, 0, 0, 0))
	mixed.set_pixel(1, 1, Color8(255, 128, 128, 128))
	r = PuppeteerEdgeClean.clean(mixed, Color.WHITE, 0)
	var p: Color = (r["image"] as Image).get_pixel(1, 1)
	check(int(r["recoloured"]) == 1 and p.r8 == 255 and absi(p.g8 - 0) <= 2 and p.a8 == 128, "a half transparent pixel loses the white mixed into it: %s" % str(p))
	# the preview and the whole-source version
	var pv := PuppeteerEdgeClean.preview(img, out)
	check(pv.get_width() == 20 * 2 + 12 and pv.get_height() == 28, "the preview is the two side by side")
	var source := {"layers": [{"is_group": true, "image": null}, {"is_group": false, "image": img}]}
	var t := PuppeteerEdgeClean.clean_source(source, Color.WHITE, 3)
	check(t["layers"] == 1 and t["removed"] == 156 and (source["layers"][1]["image"] as Image).get_pixel(3, 3).a == 0.0, "clean_source changes the layers in place and counts")


func _figure(names: Array) -> PuppeteerDocument:
	var layers := []
	for n: String in names:
		var key := n.to_lower().replace(" ", "_")
		_layer(Rect2i(0, 0, 60, 40), func(_x: int, _y: int) -> bool: return true, SKIN).save_png(dir.path_join("n_" + key + ".png"))
		layers.append({"name": n, "file": "n_" + key + ".png", "x": _x_of(n), "y": _y_of(n)})
	var f := FileAccess.open(dir.path_join("fig.json"), FileAccess.WRITE)
	f.store_string(JSON.stringify({"width": 400, "height": 500, "layers": layers}))
	f.close()
	var path := dir.path_join("fig.puppet")
	DirAccess.remove_absolute(path)
	var rep := PuppeteerRigBuilder.import_layers(dir.path_join("fig.json"), path)
	return PuppeteerDocument.load_file(path) if rep["ok"] else null


func _x_of(n: String) -> int:
	return {"Face": 150, "Eye L": 160, "Eye R": 220, "Mouth": 190, "Hair ribbon": 200, "Brow L": 160, "Brow R": 220, "Body": 140, "Hair back": 140, "Cape": 20}.get(n, 150)


func _y_of(n: String) -> int:
	return {"Face": 100, "Eye L": 120, "Eye R": 120, "Mouth": 160, "Hair ribbon": 90, "Brow L": 105, "Brow R": 105, "Body": 280, "Hair back": 90, "Cape": 400}.get(n, 100)


func test_notes() -> void:
	var doc := _figure(["Hair back", "Face", "Eye L", "Eye R", "Mouth", "Hair ribbon", "Cape"])
	check(doc != null, "a small figure is made")
	var rep := doc.apply_presets()
	var notes: Array = rep["notes"]
	var text := "\n".join(PackedStringArray(notes))
	check(text.contains("No layer named Brow") and text.contains("No layer named Body"), "missing brows and body are named: " + text)
	check(text.contains("Hair ribbon") and text.contains("stay where they are"), "a layer on the head without a role is named: " + text)
	check(not text.contains("Cape"), "a layer far from the head (the cape) is not blamed: " + text)
	check(PuppeteerPresets.describe(rep).contains("Note: "), "the text for a window shows the notes")
	var full := _figure(["Hair back", "Face", "Eye L", "Eye R", "Brow L", "Brow R", "Mouth", "Body"])
	var rep2 := full.apply_presets()
	check((rep2["notes"] as Array).is_empty(), "a figure with brows, body and both eyes gets no note: " + str(rep2["notes"]))
	var one := _figure(["Face", "Eye L", "Mouth", "Brow L", "Body"])
	var rep3 := one.apply_presets()
	check("\n".join(PackedStringArray(rep3["notes"])).contains("Eye L was found but not Eye R"), "one eye only is noticed: " + str(rep3["notes"]))
	var names := _figure(["Layer 1", "Layer 2"])
	var rep4 := names.apply_presets()
	check((rep4["notes"] as Array).is_empty(), "layers without any role name give no notes (the report already says so)")


func _cli(args: Array) -> Dictionary:
	var out := []
	var all := ["--headless", "--path", ProjectSettings.globalize_path("res://"), "-s", "res://addons/puppeteer/editor/puppet_cli.gd", "--"]
	all.append_array(args)
	var code := OS.execute(OS.get_executable_path(), all, out, true)
	return {"code": code, "text": String(out[0]) if not out.is_empty() else ""}


func test_cli() -> void:
	var r := _cli(["coverage", dir.path_join("nowing.json"), "--out", dir.path_join("overlay.png")])
	check(r["code"] == 0 and r["text"].contains("76 % of the character") and r["text"].contains("In no layer: 24 %") and FileAccess.file_exists(dir.path_join("overlay.png")), "coverage prints the share and writes the overlay (%d): %s" % [r["code"], r["text"].substr(0, 200)])
	r = _cli(["coverage", dir.path_join("nopicture.json")])
	check(r["code"] == 1 and r["text"].contains("No picture"), "coverage without a picture exits with 1")
	r = _cli(["coverage", dir.path_join("nopicture.json"), dir.path_join("picture.png")])
	check(r["code"] == 0 and r["text"].contains("100 %"), "coverage takes the picture as an argument")
	r = _cli(["clean-edges", dir.path_join("halo.json"), "-", "--width", "12", "--preview", dir.path_join("preview.png")])
	check(r["code"] == 0 and r["text"].contains("1 layers changed") and FileAccess.file_exists(dir.path_join("preview.png")), "clean-edges previews without writing layers (%d): %s" % [r["code"], r["text"].substr(0, 200)])
	check(PuppeteerCoverage.load_picture(dir.path_join("body_halo.png")).get_pixel(0, 0).a > 0.9, "and the original layer is unchanged")
	var outdir := dir.path_join("cleaned")
	r = _cli(["clean-edges", dir.path_join("halo.json"), outdir, "--width", "12"])
	check(r["code"] == 0 and FileAccess.file_exists(outdir.path_join("layers.json")) and FileAccess.file_exists(outdir.path_join("body_halo.png")), "clean-edges writes a folder of cleaned layers")
	var cleaned := Image.new()
	cleaned.load_png_from_buffer(FileAccess.get_file_as_bytes(outdir.path_join("body_halo.png")))
	check(cleaned.get_pixel(0, 0).a == 0.0 and cleaned.get_pixel(40, 40).b > 0.5, "the rim is gone and the blue is there")
	r = _cli(["import-layers", dir.path_join("halo.json"), dir.path_join("cli_halo.puppet"), "--clean-edges", "--edge-width", "12"])
	check(r["code"] == 0 and r["text"].contains("Edge clean-up (background ffffff, up to 12 px)"), "import-layers takes --clean-edges: %s" % r["text"].substr(0, 300))
	r = _cli(["import-layers", dir.path_join("halo.json"), dir.path_join("cli_halo2.puppet"), "--clean-edges", "ffffff", "--edge-width", "12"])
	check(r["code"] == 0 and r["text"].contains("up to 12 px"), "and a colour after it")


func test_studio() -> void:
	PuppeteerStudio.advanced_fallback = false
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1280, 720)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	check(studio._coverage_btn.disabled, "the coverage button is off without a figure")
	var r := studio.check_coverage(dir.path_join("picture.png"))
	check(not r["ok"], "no figure, no check")
	PuppeteerRigBuilder.import_layers(dir.path_join("nowing.json"), dir.path_join("st.puppet"))
	var doc := PuppeteerDocument.load_file(dir.path_join("st.puppet"))
	studio.set_document(doc)
	await process_frame
	check(not studio._coverage_btn.disabled, "with a figure made from layers it is on")
	r = studio.check_coverage(dir.path_join("picture.png"))
	check(r["ok"] and absf(float(r["covered"]) - 0.764) < 0.03, "the Studio runs the check: %s" % r.get("covered"))
	check(FileAccess.file_exists(dir.path_join("nowing.coverage.png")), "and writes the picture next to the source")
	check(studio._report_dialog != null and studio._report_dialog.dialog_text.contains("In no layer"), "and shows the result")
	studio.queue_free()
	await process_frame
