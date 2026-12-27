extends SceneTree
## Makes "Pomi (swing)" from the demo figure Pomi: the same figure with two side tufts and a two-tier frill that hang on chains (see FORMAT.md,
## "chains"), so hair and skirt swing when the head turns or the body sways. Code only, no art from anyone else:
##   godot --headless --path misc/noa/packages/puppeteer -s addons/puppeteer/demo/make_pomi_swing.gd
## Needs pomi.puppet and pomi_atlas.png (make_pomi.gd); writes pomi_swing.puppet and pomi_swing_atlas.png next to this script.

const DIR := "res://addons/puppeteer/demo/"
const OUTLINE := Color("5b4636")
const TUFT := Color("e8b66a")
const TUFT_SHADE := Color("c98f45")
const FRILL := Color("f3a9b8")
const FRILL_SHADE := Color("d9788e")

var atlas: Image


func _initialize() -> void:
	var errors := []
	var doc: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(DIR + "pomi.puppet"))
	atlas = Image.load_from_file(ProjectSettings.globalize_path(DIR + "pomi_atlas.png"))
	atlas.convert(Image.FORMAT_RGBA8)
	_paint_pills()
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


# Atlas regions: "tuft" at (0, 440) 40 x 64, "frill" at (48, 440) 128 x 48.
func _paint_pills() -> void:
	_pill(Rect2i(0, 440, 40, 64), TUFT, TUFT_SHADE, 18.0)
	_pill(Rect2i(48, 440, 128, 48), FRILL, FRILL_SHADE, 20.0)


func _pill(r: Rect2i, fill: Color, shade: Color, radius: float) -> void:
	for y in r.size.y:
		for x in r.size.x:
			var p := Vector2(x + 0.5, y + 0.5) - Vector2(r.size) * 0.5
			var half := Vector2(r.size) * 0.5 - Vector2(3, 3)
			var q := p.abs() - half + Vector2(radius, radius)
			var d := Vector2(maxf(q.x, 0.0), maxf(q.y, 0.0)).length() + minf(maxf(q.x, q.y), 0.0) - radius
			var inside := _aa(d)
			if inside <= 0.0:
				continue
			var col := fill.lerp(shade, clampf(0.5 + p.y / float(r.size.y), 0.0, 1.0) * 0.8).lerp(OUTLINE, clampf(1.0 - (-d) / 4.0, 0.0, 1.0))
			col.a = inside
			atlas.set_pixel(r.position.x + x, r.position.y + y, col)


func _grid(rect: Rect2, region: Rect2i) -> Dictionary:
	var verts := []
	var uvs := []
	for j in 2:
		for i in 2:
			var p := rect.position + Vector2(rect.size.x * i, rect.size.y * j)
			verts.append_array([p.x, p.y])
			uvs.append_array([float(region.position.x + region.size.x * i) / 512.0, float(region.position.y + region.size.y * j) / 512.0])
	return {"vertices": verts, "uvs": uvs, "indices": [0, 1, 2, 1, 3, 2]}


func _extend(doc: Dictionary) -> void:
	doc["name"] = "Pomi (swing)"
	doc["textures"] = ["pomi_swing_atlas.png"]
	var nodes: Array = doc["nodes"]
	var params: Array = doc["parameters"]
	var bindings: Array = doc["bindings"]
	var chains := []
	var tuft := Rect2i(0, 440, 40, 64)
	var frill := Rect2i(48, 440, 128, 48)
	# side tufts: three rods hanging one from the other, behind the head
	for side in [-1, 1]:
		var s := "l" if side < 0 else "r"
		var x := float(side) * 138.0
		var parent := "head_part"
		var outputs := []
		for k in 3:
			var y0 := -40.0 + float(k) * 52.0
			var w := 21.0 - float(k) * 3.0
			var id := "tuft_%s%d" % [s, k + 1]
			var pid := "tuft_%s_%d" % [s, k + 1]
			nodes.append({"id": id, "type": "part", "name": "Tuft %s %d" % [s.to_upper(), k + 1], "parent": parent, "origin": [x, y0]})
			var g := _grid(Rect2(x - w, y0 - 4.0, w * 2.0, 60.0), tuft)
			g.merge({"id": id + "_mesh", "type": "mesh", "parent": id, "texture": 0, "draw_order": 5.0 - float(k) * 0.1}, true)
			nodes.append(g)
			params.append({"id": pid, "name": "Tuft %s %d" % [s.to_upper(), k + 1], "group": "Swing", "min": -1, "max": 1, "default": 0})
			bindings.append({"node": id, "property": "rotate", "params": [pid], "keys": [-1, 0, 1], "values": [45, 0, -45]})
			outputs.append({"segment": k, "param": pid, "scale": 1.0, "relative": true})
			parent = id
		chains.append({"id": "tuft_" + s, "segments": 3, "length": 156.0, "stiffness": "low", "drag": 0.3, "reach": 40.0, "tilt": 18.0,
				"inputs": [{"param": "head_angle_x", "weight": 1.0, "kind": "x"}, {"param": "head_angle_z", "weight": 1.2, "kind": "angle"}, {"param": "body_angle", "weight": 0.8, "kind": "angle"}],
				"outputs": outputs})
	# frill: two tiers around the lower body
	var parent2 := "body_root"
	var outputs2 := []
	for k in 2:
		var y0 := 168.0 + float(k) * 30.0
		var w := 112.0 + float(k) * 14.0
		var id := "frill_%d" % (k + 1)
		var pid := "frill_%d" % (k + 1)
		nodes.append({"id": id, "type": "part", "name": "Frill %d" % (k + 1), "parent": parent2, "origin": [0, y0]})
		var g := _grid(Rect2(-w, y0 - 6.0, w * 2.0, 40.0), frill)
		g.merge({"id": id + "_mesh", "type": "mesh", "parent": id, "texture": 0, "draw_order": 9.0 - float(k) * 0.5}, true)
		nodes.append(g)
		params.append({"id": pid, "name": "Frill %d" % (k + 1), "group": "Swing", "min": -1, "max": 1, "default": 0})
		bindings.append({"node": id, "property": "rotate", "params": [pid], "keys": [-1, 0, 1], "values": [10, 0, -10]})
		outputs2.append({"segment": k, "param": pid, "scale": 1.0, "relative": true})
		parent2 = id
	chains.append({"id": "frill", "segments": 2, "length": 60.0, "stiffness": "mid", "drag": 0.4, "reach": 30.0, "tilt": 12.0,
			"inputs": [{"param": "body_angle", "weight": 1.5, "kind": "angle"}, {"param": "head_angle_x", "weight": 0.5, "kind": "x"}],
			"outputs": outputs2})
	doc["chains"] = chains
	doc["motions"].append({"id": "sway", "loop": true, "duration": 3.0, "fade_in": 0.3, "fade_out": 0.3, "curves": [
		{"param": "head_angle_x", "interp": "smooth", "keys": [[0, 0], [0.75, 24], [1.5, 0], [2.25, -24], [3, 0]]},
		{"param": "head_angle_z", "interp": "smooth", "keys": [[0, 0], [0.75, 10], [1.5, 0], [2.25, -10], [3, 0]]},
		{"param": "body_angle", "interp": "smooth", "keys": [[0, 0], [0.75, 6], [1.5, 0], [2.25, -6], [3, 0]]},
	]})
