extends SceneTree
## Checks of the ".iki" importer. A small model is written by hand (nothing from the Iki project's examples), converted, and
## every vertex of every part is compared with a second, independent evaluation of the Iki rules (written from the format
## description: +y up, canvas center as origin, key shape values added to the part's transform, matrix and warp deformers).
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_iki.gd
## With a path after "--", that file is converted and its report printed (for looking at real files; nothing is compared).

var failures := 0


func check(ok: bool, what: String) -> void:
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
	test_refusals()
	test_conversion()
	test_document_and_studio()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func _look_at(path: String) -> void:
	var r := PuppeteerIkiImport.import_file(path)
	print(PuppeteerIkiImport.describe(r["report"]))
	if r["ok"]:
		var doc: Dictionary = r["document"]
		print("nodes %d, bindings %d, expressions %d, motions %d, physics %d, pictures %d" % [doc["nodes"].size(), doc["bindings"].size(), doc["expressions"].size(), doc["motions"].size(), doc["physics"].size(), r["images"].size()])
		var data := PuppeteerFigureData.new()
		data.document = doc
		for i in r["images"].size():
			data.textures.append(ImageTexture.create_from_image(r["images"][i]))
		var host := Node2D.new()
		root.add_child(host)
		var rt := PuppeteerRuntime.new()
		print("runtime setup: ", error_string(rt.setup(host, data)), " ", rt.get_error_text())


# ---------------------------------------------------------------------------------------------------------------
# The model

static func png_uri() -> String:
	var img := Image.create(8, 8, false, Image.FORMAT_RGBA8)
	img.fill(Color(0.8, 0.5, 0.3, 1.0))
	return "data:image/png;base64," + Marshalls.raw_to_base64(img.save_png_to_buffer())


static func model() -> Dictionary:
	return {
		"version": 1, "name": "Test", "canvas": {"width": 200, "height": 200},
		"parameters": [
			{"id": "ParamAngleX", "name": "Angle X", "min": -30, "max": 30, "default": 0},
			{"id": "Nod", "min": 0, "max": 1, "default": 0.25},
			{"id": "Size", "min": -1, "max": 1, "default": 0},
			{"id": "ParamHairSway", "min": -1, "max": 1, "default": 0},
		],
		"textures": [{"source": png_uri()}],
		"deformers": [
			{"id": "head", "pivot": {"x": 0, "y": 30}, "transform": {"x": 2, "y": -1, "rotation": 5},
				"bindings": [{"parameter": "ParamAngleX", "channel": "rotate", "from": -10, "to": 10},
					{"parameter": "Nod", "channel": "translateX", "from": -4, "to": 4}]},
			{"id": "hairwarp", "kind": "warp", "parent": "head",
				"grid": {"cols": 2, "rows": 2, "points": [-50, 80, 0, 80, 50, 80, -50, 40, 0, 40, 50, 40, -50, 0, 0, 0, 50, 0]},
				"warps": [{"parameter": "ParamHairSway", "keyforms": [
					{"value": -1, "offsets": [0, 0, 0, 0, 0, 0, -6, 0, -3, 1, 0, 0, -12, 0, -6, 2, 0, 0]},
					{"value": 0, "offsets": [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]},
					{"value": 1, "offsets": [0, 0, 0, 0, 0, 0, 6, 0, 3, -1, 0, 0, 12, 0, 6, -2, 0, 0]}]}]},
		],
		"parts": [
			{"id": "face", "color": [1, 1, 1, 1], "width": 60, "height": 80, "order": 5,
				"transform": {"x": 10, "y": 20, "rotation": 15, "scaleX": 1.2, "scaleY": 0.9},
				"texture": {"index": 0, "uv": {"x": 0, "y": 0, "width": 1, "height": 1}},
				"bindings": [{"parameter": "ParamAngleX", "channel": "rotate", "from": -20, "to": 20},
					{"parameter": "Nod", "channel": "translateY", "from": -5, "to": 5},
					{"parameter": "Size", "channel": "scaleX", "from": -0.3, "to": 0.5}]},
			{"id": "eye", "color": [0.2, 0.3, 1, 1], "width": 20, "height": 10, "order": 6, "deformer": "head",
				"transform": {"x": -15, "y": 40, "rotation": 10},
				"bindings": [{"parameter": "ParamAngleX", "channel": "translateX", "from": -3, "to": 3},
					{"parameter": "Size", "channel": "opacity", "from": 1, "to": 0.5}]},
			{"id": "hair", "color": [1, 1, 1, 1], "width": 100, "height": 80, "order": 1, "deformer": "hairwarp",
				"transform": {"x": 0, "y": 40},
				"texture": {"index": 0, "uv": {"x": 0, "y": 0, "width": 1, "height": 1}},
				"mesh": {"vertices": [-0.5, 0.5, 0, 0.5, 0.5, 0.5, -0.5, 0, 0, 0, 0.5, 0, -0.5, -0.5, 0, -0.5, 0.5, -0.5],
					"uvs": [0, 0, 0.5, 0, 1, 0, 0, 0.5, 0.5, 0.5, 1, 0.5, 0, 1, 0.5, 1, 1, 1],
					"indices": [0, 3, 1, 1, 3, 4, 1, 4, 2, 2, 4, 5, 3, 6, 4, 4, 6, 7, 4, 7, 5, 5, 7, 8]},
				"warps": [{"parameter": "Nod", "keyforms": [
					{"value": 0, "offsets": [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]},
					{"value": 1, "offsets": [0.02, 0, 0, 0, -0.02, 0, 0, 0.05, 0, 0.05, 0, 0, 0, 0, 0, 0, 0, 0]}]}]},
			{"id": "glow", "color": [1, 1, 0, 0.5], "width": 30, "height": 30, "order": 9,
				"transform": {"x": 0, "y": -60}, "occlusion": {"by": ["face"], "parameter": "Size", "stops": [{"value": 0, "amount": 0}, {"value": 1, "amount": 1}]}},
		],
		"physics": [{"id": "hairspring", "input": {"parameter": "ParamAngleX", "weight": 1}, "output": {"parameter": "ParamHairSway", "scale": 1},
				"mass": 1, "stiffness": 100, "damping": 8}],
		"physicsChains": [{"id": "tail"}],
		"expressions": [{"id": "happy", "fadeIn": 0.3, "parameters": [{"parameter": "Size", "value": 0.5, "blend": "add"}]}],
		"motions": {"idle": [{"duration": 2, "curves": [{"parameter": "ParamAngleX", "keys": [[0, 0], [1, 20], [2, 0]], "interpolation": "smooth"}]}]},
		"loops": {"breath": [{"duration": 3, "curves": [{"parameter": "Nod", "keys": [[0, 0], [1.5, 1], [3, 0]], "interpolation": "linear"}]}]},
	}


# ---------------------------------------------------------------------------------------------------------------
# An independent evaluation of the Iki rules (y up). Returns part id -> PackedVector2Array of drawn points.

static func _norm(m: Dictionary, id: String, params: Dictionary) -> float:
	for p: Dictionary in m["parameters"]:
		if p["id"] == id:
			var v := clampf(float(params.get(id, p["default"])), float(p["min"]), float(p["max"]))
			return (v - float(p["min"])) / (float(p["max"]) - float(p["min"]))
	return 0.0


static func _bound(m: Dictionary, bindings: Array, channel: String, params: Dictionary) -> float:
	var sum := 0.0
	for b: Dictionary in bindings:
		if b["channel"] == channel:
			sum += float(b["from"]) + (float(b["to"]) - float(b["from"])) * _norm(m, b["parameter"], params)
	return sum


static func _local_matrix(m: Dictionary, t: Dictionary, bindings: Array, params: Dictionary, size := Vector2.ONE) -> Transform2D:
	var x := float(t.get("x", 0)) + _bound(m, bindings, "translateX", params)
	var y := float(t.get("y", 0)) + _bound(m, bindings, "translateY", params)
	var r := float(t.get("rotation", 0)) + _bound(m, bindings, "rotate", params)
	var sx := float(t.get("scaleX", 1)) + _bound(m, bindings, "scaleX", params)
	var sy := float(t.get("scaleY", 1)) + _bound(m, bindings, "scaleY", params)
	return Transform2D(deg_to_rad(r), Vector2(sx * size.x, sy * size.y), 0.0, Vector2(x, y))


static func _deformer(m: Dictionary, id: String) -> Dictionary:
	for d: Dictionary in m.get("deformers", []):
		if d["id"] == id:
			return d
	return {}


static func _through(m: Dictionary, deformer_id: String, p: Vector2, params: Dictionary) -> Vector2:
	var d := _deformer(m, deformer_id)
	if d.is_empty():
		return p
	if String(d.get("kind", "matrix")) == "warp":
		var g: Dictionary = d["grid"]
		var cols := int(g["cols"])
		var rows := int(g["rows"])
		var pts: Array = g["points"]
		var moved: Array = pts.duplicate()
		for w: Dictionary in d.get("warps", []):
			var ks: Array = w["keyforms"]
			var v := float(params.get(w["parameter"], 0.0))
			var off := _interp_offsets(ks, v, pts.size())
			for i in pts.size():
				moved[i] += off[i]
		if d.has("warp2d"):
			var off2 := _interp_2d(d["warp2d"], params, pts.size())
			for i in pts.size():
				moved[i] += off2[i]
		var u := (p.x - float(pts[0])) / (float(pts[2 * cols]) - float(pts[0]))
		var vv := (float(pts[1]) - p.y) / (float(pts[1]) - float(pts[2 * rows * (cols + 1) + 1]))
		var fx := clampf(u, 0.0, 1.0) * cols
		var fy := clampf(vv, 0.0, 1.0) * rows
		var i0 := mini(int(fx), cols - 1)
		var j0 := mini(int(fy), rows - 1)
		var tx := fx - i0
		var ty := fy - j0
		var q := func(i: int, j: int) -> Vector2:
			var k := 2 * (j * (cols + 1) + i)
			return Vector2(moved[k], moved[k + 1])
		var top: Vector2 = q.call(i0, j0).lerp(q.call(i0 + 1, j0), tx)
		var bottom: Vector2 = q.call(i0, j0 + 1).lerp(q.call(i0 + 1, j0 + 1), tx)
		return _through(m, String(d.get("parent", "")), top.lerp(bottom, ty), params)
	var pv := Vector2(float(d["pivot"]["x"]), float(d["pivot"]["y"]))
	var mat := Transform2D(0, pv) * _local_matrix(m, d.get("transform", {}), d.get("bindings", []), params) * Transform2D(0, -pv)
	return _through(m, String(d.get("parent", "")), mat * p, params)


static func _interp_offsets(keyforms: Array, v: float, n: int) -> Array:
	var out := []
	out.resize(n)
	out.fill(0.0)
	var lo: Dictionary = keyforms[0]
	var hi: Dictionary = keyforms[keyforms.size() - 1]
	for i in keyforms.size() - 1:
		if v >= float(keyforms[i]["value"]) and v <= float(keyforms[i + 1]["value"]):
			lo = keyforms[i]
			hi = keyforms[i + 1]
	var span := float(hi["value"]) - float(lo["value"])
	var t := 0.0 if span <= 0.0 else clampf((v - float(lo["value"])) / span, 0.0, 1.0)
	if v < float(keyforms[0]["value"]):
		hi = keyforms[0]
		lo = keyforms[0]
	for i in n:
		out[i] = lerpf(float(lo["offsets"][i]), float(hi["offsets"][i]), t)
	return out


## A two-slider shape at the slider values [param params]: bilinear between the four nearest keyforms, held outside the keys.
static func _interp_2d(w: Dictionary, params: Dictionary, n: int) -> Array:
	var vx: Array = w["valuesX"]
	var vy: Array = w["valuesY"]
	var x := float(params.get(w["parameter"], 0.0))
	var y := float(params.get(w["parameterY"], 0.0))
	var fx := _cell(vx, x)
	var fy := _cell(vy, y)
	var out := []
	out.resize(n)
	for k in n:
		var a := lerpf(float(w["keyforms2d"][fy[0] * vx.size() + fx[0]]["offsets"][k]), float(w["keyforms2d"][fy[0] * vx.size() + fx[1]]["offsets"][k]), fx[2])
		var b := lerpf(float(w["keyforms2d"][fy[1] * vx.size() + fx[0]]["offsets"][k]), float(w["keyforms2d"][fy[1] * vx.size() + fx[1]]["offsets"][k]), fx[2])
		out[k] = lerpf(a, b, fy[2])
	return out


## [lower index, upper index, fraction] of [param v] among the ascending [param values] (held at the ends).
static func _cell(values: Array, v: float) -> Array:
	if v <= float(values[0]):
		return [0, 0, 0.0]
	if v >= float(values[values.size() - 1]):
		return [values.size() - 1, values.size() - 1, 0.0]
	for i in values.size() - 1:
		if v >= float(values[i]) and v <= float(values[i + 1]):
			return [i, i + 1, (v - float(values[i])) / (float(values[i + 1]) - float(values[i]))]
	return [0, 0, 0.0]


static func evaluate_model(m: Dictionary, params: Dictionary) -> Dictionary:
	var out := {}
	for p: Dictionary in m["parts"]:
		var mat := _local_matrix(m, p.get("transform", {}), p.get("bindings", []), params, Vector2(float(p["width"]), float(p["height"])))
		var local: Array = [-0.5, -0.5, 0.5, -0.5, -0.5, 0.5, 0.5, 0.5]
		var offs: Array = []
		if p.has("mesh"):
			local = p["mesh"]["vertices"]
			offs = []
			offs.resize(local.size())
			offs.fill(0.0)
			for w: Dictionary in p.get("warps", []):
				var o := _interp_offsets(w["keyforms"], float(params.get(w["parameter"], 0.0)), local.size())
				for i in o.size():
					offs[i] += o[i]
			var two: Array = (p.get("warps2d", []) as Array).duplicate()
			if p.has("warp2d"):
				two.append(p["warp2d"])
			for w: Dictionary in two:
				var o2 := _interp_2d(w, params, local.size())
				for i in o2.size():
					offs[i] += o2[i]
		var pts := PackedVector2Array()
		for i in range(0, local.size(), 2):
			var lv := Vector2(float(local[i]), float(local[i + 1]))
			if not offs.is_empty():
				lv += Vector2(offs[i], offs[i + 1])
			pts.append(_through(m, String(p.get("deformer", "")), mat * lv, params))
		out[p["id"]] = pts
	return out


# ---------------------------------------------------------------------------------------------------------------

func test_refusals() -> void:
	var r := PuppeteerIkiImport.import_model({"version": 2, "parts": [], "parameters": [], "canvas": {"width": 1, "height": 1}})
	check(not r["ok"] and "version" in String(r["error"]), "another format version is refused with a message")
	r = PuppeteerIkiImport.import_model({"version": 1})
	check(not r["ok"], "a model without canvas, parts and parameters is refused")
	var bad := model()
	bad["textures"] = [{"source": "https://example.com/a.png"}]
	r = PuppeteerIkiImport.import_model(bad)
	check(r["ok"] and not (r["report"]["warnings"] as Array).is_empty(), "a picture that is not a data: URI is not fetched; the parts using it are left out with a warning")
	var names := []
	for n: Dictionary in r["document"]["nodes"]:
		names.append(n["id"])
	check(not names.has("face") and names.has("eye"), "parts without a picture are dropped, the others stay")
	var broken := model()
	broken["parts"][0]["mesh"] = {"vertices": [0, 0, 1, 0, 0, 1], "uvs": [0, 0, 1, 0, 0, 1], "indices": [0, 1, 7]}
	r = PuppeteerIkiImport.import_model(broken)
	check(r["ok"] and (r["report"]["skipped"] as Array).any(func(s: String) -> bool: return "vertex that does not exist" in s), "a triangle with a missing vertex is reported")
	var twin := model()
	twin["parameters"].append({"id": "Nod", "min": 0, "max": 1, "default": 0})
	check(not PuppeteerIkiImport.import_model(twin)["ok"], "a parameter id used twice is refused")


func test_conversion() -> void:
	var m := model()
	var r := PuppeteerIkiImport.import_model(m)
	check(r["ok"], "the model converts: %s" % r["error"])
	if not r["ok"]:
		return
	var rep: Dictionary = r["report"]
	check(not (rep["skipped"] as Array).any(func(s: String) -> bool: return "occlusion" in s), "occlusion is carried over: %s" % str(rep["skipped"]))
	var glow := {}
	for n: Dictionary in r["document"]["nodes"]:
		if n["id"] == "glow":
			glow = n
	check(glow.get("occluded_by", []) == ["face"], "the glow is occluded by the face")
	var bi := PuppeteerKeyShapes.find_binding(r["document"], "glow", "occlusion", ["Size"])
	check(not bi.is_empty() and bi["values"] == [0.0, 1.0], "with a key shape on the Size slider")
	# malformed occlusion data is reported, not crashed on
	var broken := model()
	for p: Dictionary in broken["parts"]:
		if p["id"] == "glow":
			p["occlusion"] = {"by": "face", "parameter": "Size", "stops": []}
	var rb := PuppeteerIkiImport.import_model(broken)
	check(rb["ok"] and (rb["report"]["skipped"] as Array).any(func(s: String) -> bool: return "occlusion" in s or "occluder" in s), "a malformed occlusion is reported")
	check((rep["skipped"] as Array).any(func(s: String) -> bool: return "Chain physics" in s), "chain physics is reported as not carried over")
	check((rep["approximated"] as Array).any(func(s: String) -> bool: return "Spring" in s), "spring physics is reported as approximated")
	check(PuppeteerIkiImport.describe(rep).contains("Not carried over"), "the report text names what is missing")
	var doc: Dictionary = r["document"]
	check(doc["expressions"].size() == 1 and doc["motions"].size() == 2, "expression, motion and loop carried over")
	check(doc["motions"][1]["loop"] == true and doc["motions"][0]["loop"] == false, "loops loop")
	check(doc["standard"].get("angle_x", "") == "ParamAngleX", "the standard parameter map is filled")
	check(doc["physics"].size() == 1 and absf(doc["physics"][0]["frequency"] - 10.0 / TAU) < 0.001, "spring frequency = sqrt(k/m)/2pi")

	var data := PuppeteerFigureData.new()
	data.document = doc
	for img: Image in r["images"]:
		data.textures.append(ImageTexture.create_from_image(img))
	var host := Node2D.new()
	root.add_child(host)
	var rt := PuppeteerRuntime.new()
	check(rt.setup(host, data) == OK, "the runtime loads the converted figure: %s" % rt.get_error_text())
	var sets := [
		{},
		{"ParamAngleX": 30.0, "Nod": 1.0, "Size": 1.0, "ParamHairSway": 1.0},
		{"ParamAngleX": -17.0, "Nod": 0.6, "Size": -0.7, "ParamHairSway": -0.5},
		{"ParamAngleX": 8.0, "Nod": 0.0, "Size": 0.3, "ParamHairSway": 0.25},
	]
	for params: Dictionary in sets:
		for id in ["ParamAngleX", "Nod", "Size", "ParamHairSway"]:
			var def := 0.25 if id == "Nod" else 0.0
			rt.set_parameter(id, float(params.get(id, def)))
		rt.advance(0.0)
		var ref := evaluate_model(m, params if not params.is_empty() else {"Nod": 0.25})
		for part_id: String in ref:
			if part_id == "glow":
				continue
			var got := rt.get_mesh_vertices(part_id)
			var want: PackedVector2Array = ref[part_id]
			check(got.size() == want.size(), "%s has %d points" % [part_id, want.size()])
			if got.size() != want.size():
				continue
			var worst := 0.0
			for i in got.size():
				worst = maxf(worst, got[i].distance_to(Vector2(want[i].x, -want[i].y)))
			check(worst < 0.02, "%s matches the Iki evaluation within 0.02 px (worst %.4f) for %s" % [part_id, worst, str(params)])
	host.queue_free()


func test_document_and_studio() -> void:
	var dir := "user://iki_test"
	DirAccess.make_dir_recursive_absolute(dir)
	var path := dir.path_join("test.iki")
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(JSON.stringify(model()))
	f.close()
	var result := PuppeteerDocument.from_iki(path)
	var doc: PuppeteerDocument = result["document"]
	check(doc != null and doc.is_dirty() and doc.path.ends_with("test.puppet"), "an imported figure is a new, unsaved document next to the .iki")
	if doc == null:
		return
	check(doc.save() == OK and not doc.is_dirty(), "saving writes the .puppet and clears the unsaved mark")
	var errors := []
	var back := PuppeteerFigureData.from_file(doc.path, errors)
	check(back != null and errors.is_empty(), "the saved .puppet loads again: %s" % str(errors))
	var studio := PuppeteerStudio.new()
	root.add_child(studio)
	await process_frame
	check(studio.open_figure(path), "the Studio opens an .iki")
	check(studio.document != null and studio.document.never_saved, "the Studio shows it as unsaved")
	check(not studio.open_figure(dir.path_join("missing.iki")), "a missing file is refused")
	studio.queue_free()
	var bad := FileAccess.open(dir.path_join("bad.iki"), FileAccess.WRITE)
	bad.store_string("{ not json")
	bad.close()
	check(not PuppeteerIkiImport.import_file(dir.path_join("bad.iki"))["ok"], "invalid JSON is refused with a message")
