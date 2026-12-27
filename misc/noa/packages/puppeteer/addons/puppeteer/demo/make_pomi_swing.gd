extends SceneTree
## Makes "Pomi (swing)" from the demo figure Pomi: the same figure with two side locks and a frill that hang on chains (see FORMAT.md,
## "chains", "bend"): each is ONE drawn piece under a curve node, and the chain bends the curve, so it flows instead of turning in segments. Code only, no art from anyone else:
##   godot --headless --path misc/noa/packages/puppeteer -s addons/puppeteer/demo/make_pomi_swing.gd
## Needs pomi.puppet and pomi_atlas.png (make_pomi.gd); writes pomi_swing.puppet and pomi_swing_atlas.png next to this script.

const DIR := "res://addons/puppeteer/demo/"
const OUTLINE := Color("5b4636")
const LOCK := Color("eab96c")
const LOCK_SHADE := Color("c98f45")
const FRILL := Color("f3a9b8")
const FRILL_SHADE := Color("d9788e")
const LOCK_REGION := Rect2i(300, 224, 48, 200)
const FRILL_REGION := Rect2i(352, 224, 160, 80)

var atlas: Image


func _initialize() -> void:
	var errors := []
	var doc: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(DIR + "pomi.puppet"))
	atlas = Image.load_from_file(ProjectSettings.globalize_path(DIR + "pomi_atlas.png"))
	atlas.convert(Image.FORMAT_RGBA8)
	_paint_lock()
	_paint_frill()
	atlas.save_png(DIR + "pomi_swing_atlas.png")
	_extend(doc)
	var f := FileAccess.open(DIR + "pomi_swing.puppet", FileAccess.WRITE)
	f.store_string(JSON.stringify(doc, "\t", false))
	f.close()
	var bad := PuppeteerFigureData.validate(doc)
	print("Wrote pomi_swing.puppet (%d nodes, %d chains) %s" % [doc["nodes"].size(), doc["chains"].size(), str(bad)])
	quit(0 if bad.is_empty() else 1)


func _aa(d: float) -> float:
	return clampf(0.5 - d, 0.0, 1.0)


func _over(base: Color, top: Color) -> Color:
	var a := top.a + base.a * (1.0 - top.a)
	if a <= 0.0:
		return Color(0, 0, 0, 0)
	var rgb := (Vector3(top.r, top.g, top.b) * top.a + Vector3(base.r, base.g, base.b) * base.a * (1.0 - top.a)) / a
	return Color(rgb.x, rgb.y, rgb.z, a)


## A lock of hair: wide at the root, tapering to a rounded tip, with a few darker strands along it.
func _paint_lock() -> void:
	var r := LOCK_REGION
	for y in r.size.y:
		for x in r.size.x:
			var t := float(y) / float(r.size.y)
			var half := lerpf(21.0, 7.0, pow(t, 0.8))
			var cx := float(r.size.x) * 0.5 + sin(t * 3.1) * 2.5
			var dx := absf(float(x) + 0.5 - cx)
			var d := dx - half
			# rounded tip
			var tip_y := float(r.size.y) - 8.0
			if float(y) > tip_y:
				d = maxf(d, Vector2(dx, float(y) - tip_y).length() - half)
			var inside := _aa(d)
			if inside <= 0.0:
				continue
			var strands := 0.5 + 0.5 * sin((float(x) + 0.5 - cx) * 0.9 + t * 5.0)
			var fill := LOCK.lerp(LOCK_SHADE, clampf(t * 0.5 + strands * 0.35, 0.0, 1.0))
			var col := fill.lerp(OUTLINE, clampf(1.0 - (-d) / 3.0, 0.0, 1.0))
			col.a = inside
			atlas.set_pixel(r.position.x + x, r.position.y + y, col)


## A skirt frill: a flared band with pleats and a scalloped hem.
func _paint_frill() -> void:
	var r := FRILL_REGION
	for y in r.size.y:
		for x in r.size.x:
			var u := (float(x) + 0.5) / float(r.size.x)
			var v := float(y) / float(r.size.y)
			var hem := float(r.size.y) - 4.0 + 5.0 * sin(u * TAU * 5.0)
			var d := maxf(float(y) + 0.5 - hem, maxf(absf(u - 0.5) * float(r.size.x) - float(r.size.x) * 0.5 + 3.0, 2.0 - float(y)))
			var inside := _aa(d)
			if inside <= 0.0:
				continue
			var pleat := 0.5 + 0.5 * sin(u * TAU * 10.0)
			var fill := FRILL.lerp(FRILL_SHADE, clampf(v * 0.45 + pleat * 0.3, 0.0, 1.0))
			var col := fill.lerp(OUTLINE, clampf(1.0 - (-d) / 3.0, 0.0, 1.0))
			col.a = inside
			atlas.set_pixel(r.position.x + x, r.position.y + y, col)


func _grid(rect: Rect2, region: Rect2i, cols: int, rows: int) -> Dictionary:
	var verts := []
	var uvs := []
	for j in rows + 1:
		for i in cols + 1:
			var p := rect.position + Vector2(rect.size.x * float(i) / float(cols), rect.size.y * float(j) / float(rows))
			verts.append_array([snappedf(p.x, 0.01), snappedf(p.y, 0.01)])
			uvs.append_array([float(region.position.x) + float(region.size.x) * float(i) / float(cols), float(region.position.y) + float(region.size.y) * float(j) / float(rows)])
	var idx := []
	for j in rows:
		for i in cols:
			var a := j * (cols + 1) + i
			idx.append_array([a, a + 1, a + cols + 1, a + 1, a + cols + 2, a + cols + 1])
	# uvs in the file are normalized to the atlas, like make_pomi.gd writes them
	for k in uvs.size():
		uvs[k] = snappedf(float(uvs[k]) / 512.0, 0.0001)
	return {"vertices": verts, "uvs": uvs, "indices": idx}


func _extend(doc: Dictionary) -> void:
	doc["name"] = "Pomi (swing)"
	doc["textures"] = ["pomi_swing_atlas.png"]
	var nodes: Array = doc["nodes"]
	var chains := []
	# side locks: one strand each, under a curve that the chain bends
	for side in [-1, 1]:
		var s := "l" if side < 0 else "r"
		var x := float(side) * 136.0
		var curve := "lock_%s_bend" % s
		nodes.append({"id": curve, "type": "curve", "parent": "head_part", "from": [x, -46], "to": [x, 154], "count": 6})
		var g := _grid(Rect2(x - 24.0, -46.0, 48.0, 200.0), LOCK_REGION, 1, 10)
		g.merge({"id": "lock_" + s, "type": "mesh", "parent": curve, "texture": 0, "draw_order": 5.0}, true)
		nodes.append(g)
		chains.append({"id": "lock_" + s, "segments": 4, "length": 200.0, "stiffness": "low", "drag": 0.3, "reach": 40.0, "tilt": 18.0, "bend": curve,
				"inputs": [{"param": "head_angle_x", "weight": 1.0, "kind": "x"}, {"param": "head_angle_z", "weight": 1.2, "kind": "angle"}, {"param": "body_angle", "weight": 0.8, "kind": "angle"}]})
	# skirt frill: one piece
	nodes.append({"id": "frill_bend", "type": "curve", "parent": "body_root", "from": [0, 166], "to": [0, 246], "count": 5})
	var f := _grid(Rect2(-130.0, 160.0, 260.0, 90.0), FRILL_REGION, 4, 6)
	f.merge({"id": "frill", "type": "mesh", "parent": "frill_bend", "texture": 0, "draw_order": 9.0}, true)
	nodes.append(f)
	chains.append({"id": "frill", "segments": 3, "length": 80.0, "stiffness": "mid", "drag": 0.4, "reach": 30.0, "tilt": 12.0, "bend": "frill_bend",
			"inputs": [{"param": "body_angle", "weight": 1.6, "kind": "angle"}, {"param": "head_angle_x", "weight": 0.5, "kind": "x"}]})
	doc["chains"] = chains
	doc["motions"].append({"id": "sway", "loop": true, "duration": 3.0, "fade_in": 0.3, "fade_out": 0.3, "curves": [
		{"param": "head_angle_x", "interp": "smooth", "keys": [[0, 0], [0.75, 24], [1.5, 0], [2.25, -24], [3, 0]]},
		{"param": "head_angle_z", "interp": "smooth", "keys": [[0, 0], [0.75, 10], [1.5, 0], [2.25, -10], [3, 0]]},
		{"param": "body_angle", "interp": "smooth", "keys": [[0, 0], [0.75, 6], [1.5, 0], [2.25, -6], [3, 0]]},
	]})
