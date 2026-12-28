extends SceneTree
## Makes the demo figure "Pomi" (an original design: a round bun creature with a leaf sprout) with code only, so
## the package carries no art from anyone else:
##   godot --headless --path misc/noa/packages/puppeteer -s addons/puppeteer/demo/make_pomi.gd
## Writes pomi.puppet and pomi_atlas.png next to this script.

const SIZE := 512
const OUT_DIR := "res://addons/puppeteer/demo/"

var atlas: Image
# Regions in the atlas, in pixels: x, y, w, h
var regions := {
	"head": Rect2i(0, 0, 256, 224),
	"body": Rect2i(256, 0, 192, 192),
	"eye_white": Rect2i(0, 224, 64, 80),
	"pupil": Rect2i(64, 224, 32, 32),
	"smile": Rect2i(96, 224, 64, 32),
	"mouth_open": Rect2i(160, 224, 64, 48),
	"cheek": Rect2i(224, 224, 48, 32),
	"leaf": Rect2i(0, 320, 48, 112),
	"lash": Rect2i(64, 272, 64, 24),
}

const OUTLINE := Color("5b4636")
const CREAM := Color("f7e9c9")
const CREAM_SHADE := Color("e6cf9f")


func _initialize() -> void:
	atlas = Image.create(SIZE, SIZE, false, Image.FORMAT_RGBA8)
	atlas.fill(Color(0, 0, 0, 0))
	_paint_atlas()
	atlas.save_png(OUT_DIR + "pomi_atlas.png")
	var doc := _build_document()
	var f := FileAccess.open(OUT_DIR + "pomi.puppet", FileAccess.WRITE)
	f.store_string(JSON.stringify(doc, "\t", false))
	f.close()
	print("Wrote pomi.puppet (%d nodes, %d bindings)" % [doc["nodes"].size(), doc["bindings"].size()])
	quit()


# ---------------------------------------------------------------------------------------------------------------
# Painting

func _aa(d: float) -> float:
	# d: signed distance in pixels, negative inside. 1 px wide edge.
	return clampf(0.5 - d, 0.0, 1.0)


func _paint(region: String, shader: Callable) -> void:
	var r: Rect2i = regions[region]
	for y in r.size.y:
		for x in r.size.x:
			var c: Color = shader.call(Vector2(x + 0.5, y + 0.5), Vector2(r.size))
			if c.a > 0.0:
				atlas.set_pixel(r.position.x + x, r.position.y + y, c)


func _over(base: Color, top: Color) -> Color:
	var a := top.a + base.a * (1.0 - top.a)
	if a <= 0.0:
		return Color(0, 0, 0, 0)
	var rgb := (Vector3(top.r, top.g, top.b) * top.a + Vector3(base.r, base.g, base.b) * base.a * (1.0 - top.a)) / a
	return Color(rgb.x, rgb.y, rgb.z, a)


func _paint_atlas() -> void:
	# Head and body: a rounded square with a soft top light, outline 5 px.
	for name in ["head", "body"]:
		_paint(name, func(p: Vector2, s: Vector2) -> Color:
			var q := (p - s * 0.5) / (s * 0.5 - Vector2(3, 3))
			var n := pow(pow(absf(q.x), 2.6) + pow(absf(q.y), 2.6), 1.0 / 2.6)
			var d := (n - 1.0) * minf(s.x, s.y) * 0.5
			var inside := _aa(d)
			if inside <= 0.0:
				return Color(0, 0, 0, 0)
			var shade := clampf(0.5 + q.y * 0.5 + q.x * 0.12, 0.0, 1.0)
			var fill := CREAM.lerp(CREAM_SHADE, shade * shade)
			var outline := clampf(1.0 - (-d) / 5.0, 0.0, 1.0)
			var col := fill.lerp(OUTLINE, outline)
			col.a = inside
			return col)
	_paint("eye_white", func(p: Vector2, s: Vector2) -> Color:
		var q := (p - s * 0.5) / (s * 0.5 - Vector2(2, 2))
		var d := (q.length() - 1.0) * minf(s.x, s.y) * 0.5
		var inside := _aa(d)
		if inside <= 0.0:
			return Color(0, 0, 0, 0)
		var col := Color("fffdf6").lerp(OUTLINE, clampf(1.0 - (-d) / 3.0, 0.0, 1.0))
		col.a = inside
		return col)
	_paint("pupil", func(p: Vector2, s: Vector2) -> Color:
		var c := p - s * 0.5
		var d := c.length() - s.x * 0.5 + 1.0
		var col := Color("2a2036").lerp(Color("5a4a78"), clampf(-c.y / 20.0 + 0.2, 0.0, 0.6))
		col.a = _aa(d)
		var hl := _aa((p - Vector2(s.x * 0.34, s.y * 0.32)).length() - 4.0)
		return _over(col, Color(1, 1, 1, hl)) if col.a > 0.0 else Color(0, 0, 0, 0))
	_paint("smile", func(p: Vector2, s: Vector2) -> Color:
		var x := (p.x - s.x * 0.5) / (s.x * 0.5 - 4.0)
		var y_curve := s.y * 0.5 + 3.0 - x * x * 8.0
		var d := absf(p.y - y_curve) / sqrt(1.0 + x * x * 0.3) - 2.2
		# round ends
		var end := maxf(0.0, absf(p.x - s.x * 0.5) - (s.x * 0.5 - 5.0))
		var col := OUTLINE
		col.a = _aa(d) * clampf(1.0 - end, 0.0, 1.0)
		return col)
	_paint("lash", func(p: Vector2, s: Vector2) -> Color:
		var x := (p.x - s.x * 0.5) / (s.x * 0.5 - 4.0)
		var y_curve := s.y * 0.5 + 3.0 - x * x * 6.0
		var d := absf(p.y - y_curve) - 2.0
		var col := OUTLINE
		col.a = _aa(d) * clampf(1.0 - maxf(0.0, absf(x) - 0.92) * 12.0, 0.0, 1.0)
		return col)
	_paint("mouth_open", func(p: Vector2, s: Vector2) -> Color:
		var q := (p - Vector2(s.x * 0.5, s.y * 0.35)) / Vector2(s.x * 0.5 - 3.0, s.y * 0.62)
		var inside_d := (q.length() - 1.0) * s.x * 0.45
		# flat top: cut the upper part
		var cut := (s.y * 0.2 - p.y) * 1.0
		var d := maxf(inside_d, cut)
		var a := _aa(d)
		if a <= 0.0:
			return Color(0, 0, 0, 0)
		var col := Color("8a3a4a")
		var tongue := clampf((p.y - s.y * 0.62) / 8.0, 0.0, 1.0) * clampf(1.0 - absf(p.x - s.x * 0.5) / (s.x * 0.34), 0.0, 1.0)
		col = col.lerp(Color("e8808c"), tongue)
		col = col.lerp(OUTLINE, clampf(1.0 - (-d) / 2.5, 0.0, 1.0))
		col.a = a
		return col)
	_paint("cheek", func(p: Vector2, s: Vector2) -> Color:
		var q := (p - s * 0.5) / (s * 0.5)
		var a := clampf(1.0 - q.length(), 0.0, 1.0)
		return Color(0.98, 0.52, 0.55, a * a * 0.9))
	_paint("leaf", func(p: Vector2, s: Vector2) -> Color:
		var y := p.y / s.y # 0 tip .. 1 base
		var half := (s.x * 0.5 - 3.0) * sin(clampf(y, 0.0, 1.0) * PI * 0.92 + 0.05) * (1.0 - 0.25 * y)
		var d := absf(p.x - s.x * 0.5) - half
		var a := _aa(d)
		if a <= 0.0:
			return Color(0, 0, 0, 0)
		var col := Color("86cf7c").lerp(Color("4f9d58"), clampf(0.5 + (p.x - s.x * 0.5) / s.x, 0.0, 1.0))
		col = col.lerp(Color("c4ec9d"), clampf(1.0 - absf(p.x - s.x * 0.5) / 2.0, 0.0, 1.0) * 0.8)
		col = col.lerp(Color("3a6a3a"), clampf(1.0 - (-d) / 2.0, 0.0, 1.0))
		col.a = a
		return col)


# ---------------------------------------------------------------------------------------------------------------
# Figure document

func _uv(region: String) -> Rect2:
	var r: Rect2i = regions[region]
	return Rect2(Vector2(r.position) / SIZE, Vector2(r.size) / SIZE)


## A grid mesh over [param rect] that shows the atlas region [param region].
func _grid(rect: Rect2, nx: int, ny: int, region: String) -> Dictionary:
	var verts := PackedVector2Array()
	var uvs := PackedVector2Array()
	var idx := PackedInt32Array()
	var uv := _uv(region)
	for j in range(ny + 1):
		for i in range(nx + 1):
			verts.append(rect.position + Vector2(rect.size.x * i / nx, rect.size.y * j / ny))
			uvs.append(uv.position + Vector2(uv.size.x * i / nx, uv.size.y * j / ny))
	for j in ny:
		for i in nx:
			var a := j * (nx + 1) + i
			idx.append_array([a, a + 1, a + nx + 1, a + 1, a + nx + 2, a + nx + 1])
	return {"vertices": verts, "uvs": uvs, "indices": idx}


func _mesh(id: String, parent: String, rect: Rect2, nx: int, ny: int, region: String, order: float, extra := {}) -> Dictionary:
	var g := _grid(rect, nx, ny, region)
	var d := {"id": id, "type": "mesh", "parent": parent, "texture": 0, "draw_order": order,
			"vertices": _flat(g["vertices"]), "uvs": _flat(g["uvs"], 4), "indices": Array(g["indices"])}
	d.merge(extra, true)
	return d


func _flat(a: PackedVector2Array, decimals := 2) -> Array:
	var out := []
	var m := pow(10.0, decimals)
	for p in a:
		out.append(snappedf(p.x, 1.0 / m))
		out.append(snappedf(p.y, 1.0 / m))
	return out


func _offsets(flat_rest: Array, fn: Callable) -> Array:
	var out := []
	for i in range(0, flat_rest.size(), 2):
		var o: Vector2 = fn.call(Vector2(flat_rest[i], flat_rest[i + 1]))
		out.append(snappedf(o.x, 0.01))
		out.append(snappedf(o.y, 0.01))
	return out


func _build_document() -> Dictionary:
	var nodes := []
	var bindings := []
	var head_rect := Rect2(-150, -190, 300, 250)

	nodes.append({"id": "body_root", "type": "part", "name": "Body", "origin": [0, 210]})
	nodes.append(_mesh("body", "body_root", Rect2(-92, 40, 184, 170), 3, 3, "body", 10))
	nodes.append({"id": "head_part", "type": "part", "name": "Head", "parent": "body_root", "origin": [0, 50]})
	nodes.append({"id": "sprout", "type": "part", "name": "Sprout", "parent": "head_part", "origin": [0, -183]})
	nodes.append({"id": "sprout_bend", "type": "warp", "parent": "sprout", "rect": [-30, -300, 60, 118], "cols": 1, "rows": 3})
	nodes.append(_mesh("leaf", "sprout_bend", Rect2(-24, -296, 48, 112), 1, 3, "leaf", 15))
	nodes.append({"id": "head_warp", "type": "warp", "parent": "head_part", "rect": [-165, -205, 330, 280], "cols": 3, "rows": 3})
	nodes.append(_mesh("head", "head_warp", head_rect, 4, 4, "head", 20))
	for side in [-1, 1]:
		var s := "l" if side < 0 else "r"
		var c := Vector2(side * 62, -55)
		nodes.append(_mesh("cheek_" + s, "head_warp", Rect2(Vector2(side * 98, 0) - Vector2(26, 15), Vector2(52, 30)), 2, 2, "cheek", 30))
		nodes.append(_mesh("eye_white_" + s, "head_warp", Rect2(c - Vector2(30, 36), Vector2(60, 72)), 3, 4, "eye_white", 40))
		nodes.append(_mesh("pupil_" + s, "head_warp", Rect2(c - Vector2(17, 17) + Vector2(0, 4), Vector2(34, 34)), 2, 2, "pupil", 41, {"masks": ["eye_white_" + s]}))
		nodes.append(_mesh("lash_" + s, "head_warp", Rect2(c + Vector2(-26, -4), Vector2(52, 20)), 3, 1, "lash", 42))
	nodes.append(_mesh("smile", "head_warp", Rect2(-34, 4, 68, 34), 4, 2, "smile", 43))
	nodes.append(_mesh("mouth_open", "head_warp", Rect2(-26, 8, 52, 44), 3, 3, "mouth_open", 44))

	var params := [
		_p("head_angle_x", "Head Angle X", "Head", -30, 30, 0),
		_p("head_angle_y", "Head Angle Y", "Head", -30, 30, 0),
		_p("head_angle_z", "Head Angle Z", "Head", -20, 20, 0),
		_p("eye_open_left", "Eye Open Left", "Eyes", 0, 1, 1),
		_p("eye_open_right", "Eye Open Right", "Eyes", 0, 1, 1),
		_p("eye_ball_x", "Eye Ball X", "Eyes", -1, 1, 0),
		_p("eye_ball_y", "Eye Ball Y", "Eyes", -1, 1, 0),
		_p("mouth_open", "Mouth Open", "Mouth", 0, 1, 0),
		_p("mouth_smile", "Mouth Smile", "Mouth", -1, 1, 0.4),
		_p("cheek_blush", "Cheek Blush", "Face", 0, 1, 0.55),
		_p("body_angle", "Body Angle", "Body", -10, 10, 0),
		_p("breath", "Breath", "Body", 0, 1, 0),
		_p("sprout_sway", "Sprout Sway", "Sprout", -1, 1, 0),
	]

	# --- head turn: the lattice points near the middle move more than the edges (fake depth) ---
	var warp_rest := _lattice(Rect2(-165, -205, 330, 280), 3, 3)
	var yaw := func(s: float) -> Array:
		var out := []
		for pt: Vector2 in warp_rest:
			var u := (pt.x + 165.0) / 330.0 - 0.5
			var depth := 1.0 - pow(absf(u) * 2.0, 2.0)
			out.append_array([s * (26.0 * depth + 6.0), -s * 10.0 * u])
		return out
	var pitch := func(t: float) -> Array:
		var out := []
		for pt: Vector2 in warp_rest:
			var v := (pt.y + 205.0) / 280.0 - 0.5
			var depth := 1.0 - pow(absf(v) * 2.0, 2.0)
			out.append_array([0.0, t * (18.0 * depth + 4.0)])
		return out
	bindings.append({"node": "head_warp", "property": "offsets", "params": ["head_angle_x"], "keys": [-30, 0, 30], "values": [yaw.call(-1.0), yaw.call(0.0), yaw.call(1.0)]})
	bindings.append({"node": "head_warp", "property": "offsets", "params": ["head_angle_y"], "keys": [-30, 0, 30], "values": [pitch.call(-1.0), pitch.call(0.0), pitch.call(1.0)]})
	# The two angles together bend the face a little more: a real two-parameter binding (3 x 3 key positions).
	var couple := func(s: float, t: float) -> Array:
		var out := []
		for pt: Vector2 in warp_rest:
			var u := (pt.x + 165.0) / 330.0 - 0.5
			var v := (pt.y + 205.0) / 280.0 - 0.5
			out.append_array([-s * t * 8.0 * v, s * t * 6.0 * u])
		return out
	var cvals := []
	for sx in [-1.0, 0.0, 1.0]:
		for ty in [-1.0, 0.0, 1.0]:
			cvals.append(couple.call(sx, ty))
	bindings.append({"node": "head_warp", "property": "offsets", "params": ["head_angle_x", "head_angle_y"], "keys": [[-30, 0, 30], [-30, 0, 30]], "values": cvals})
	bindings.append({"node": "head_part", "property": "rotate", "params": ["head_angle_z"], "keys": [-20, 0, 20], "values": [-14, 0, 14]})
	bindings.append({"node": "body_root", "property": "rotate", "params": ["body_angle"], "keys": [-10, 0, 10], "values": [-7, 0, 7]})
	bindings.append({"node": "body_root", "property": "scale", "params": ["breath"], "keys": [0, 1], "values": [[1.0, 1.0], [1.012, 1.03]]})

	# --- eyes ---
	for side in [-1, 1]:
		var s := "l" if side < 0 else "r"
		var pid := "eye_open_left" if side < 0 else "eye_open_right"
		var cy := -55.0
		for part in ["eye_white_", "pupil_"]:
			var node := _node_by_id(nodes, part + s)
			var rest: Array = node["vertices"]
			bindings.append({"node": part + s, "property": "offsets", "params": [pid], "keys": [0, 1],
					"values": [_offsets(rest, func(p: Vector2) -> Vector2: return Vector2(0, (cy - p.y) * 0.96)), _offsets(rest, func(_p: Vector2) -> Vector2: return Vector2.ZERO)]})
		bindings.append({"node": "lash_" + s, "property": "opacity", "params": [pid], "keys": [0, 0.35, 1], "values": [1.0, 0.0, 0.0]})
		var pupil: Dictionary = _node_by_id(nodes, "pupil_" + s)
		bindings.append({"node": "pupil_" + s, "property": "offsets", "params": ["eye_ball_x"], "keys": [-1, 0, 1],
				"values": [_offsets(pupil["vertices"], func(_p: Vector2) -> Vector2: return Vector2(-11, 0)), _offsets(pupil["vertices"], func(_p: Vector2) -> Vector2: return Vector2.ZERO), _offsets(pupil["vertices"], func(_p: Vector2) -> Vector2: return Vector2(11, 0))]})
		bindings.append({"node": "pupil_" + s, "property": "offsets", "params": ["eye_ball_y"], "keys": [-1, 0, 1],
				"values": [_offsets(pupil["vertices"], func(_p: Vector2) -> Vector2: return Vector2(0, 11)), _offsets(pupil["vertices"], func(_p: Vector2) -> Vector2: return Vector2.ZERO), _offsets(pupil["vertices"], func(_p: Vector2) -> Vector2: return Vector2(0, -11))]})
		bindings.append({"node": "cheek_" + s, "property": "opacity", "params": ["cheek_blush"], "keys": [0, 1], "values": [0.0, 1.0]})

	# --- mouth ---
	var smile_rest: Array = _node_by_id(nodes, "smile")["vertices"]
	var smile_off := func(k: float) -> Array:
		return _offsets(smile_rest, func(p: Vector2) -> Vector2:
			var x := p.x / 34.0
			return Vector2(0, -k * (x * x * 11.0 - 4.0)))
	bindings.append({"node": "smile", "property": "offsets", "params": ["mouth_smile"], "keys": [-1, 0, 1], "values": [smile_off.call(-1.0), smile_off.call(0.0), smile_off.call(1.0)]})
	bindings.append({"node": "smile", "property": "opacity", "params": ["mouth_open"], "keys": [0, 0.12], "values": [1.0, 0.0]})
	var mo_rest: Array = _node_by_id(nodes, "mouth_open")["vertices"]
	bindings.append({"node": "mouth_open", "property": "opacity", "params": ["mouth_open"], "keys": [0, 0.08, 1], "values": [0.0, 1.0, 1.0]})
	bindings.append({"node": "mouth_open", "property": "offsets", "params": ["mouth_open"], "keys": [0, 1],
			"values": [_offsets(mo_rest, func(p: Vector2) -> Vector2: return Vector2(0, (8.0 - p.y) * 0.65)), _offsets(mo_rest, func(_p: Vector2) -> Vector2: return Vector2.ZERO)]})

	# --- sprout: rotates with the physics and bends along its length ---
	bindings.append({"node": "sprout", "property": "rotate", "params": ["sprout_sway"], "keys": [-1, 0, 1], "values": [-24, 0, 24]})
	var bend_rest := _lattice(Rect2(-30, -300, 60, 118), 1, 3)
	var bend := func(k: float) -> Array:
		var out := []
		for pt: Vector2 in bend_rest:
			var h := 1.0 - (pt.y + 300.0) / 118.0 # 1 at the tip
			out.append_array([k * 20.0 * h * h, 0.0])
		return out
	bindings.append({"node": "sprout_bend", "property": "offsets", "params": ["sprout_sway"], "keys": [-1, 0, 1], "values": [bend.call(-1.0), bend.call(0.0), bend.call(1.0)]})

	return {
		"format": "puppeteer-figure", "version": 1, "name": "Pomi", "textures": ["pomi_atlas.png"],
		"nodes": nodes, "parameters": params, "bindings": bindings,
		"standard": {
			"eye_open_left": "eye_open_left", "eye_open_right": "eye_open_right", "look_x": "eye_ball_x", "look_y": "eye_ball_y",
			"mouth_open": "mouth_open", "mouth_smile": "mouth_smile", "breath": "breath",
			"angle_x": "head_angle_x", "angle_y": "head_angle_y", "angle_z": "head_angle_z",
		},
		"hit_areas": [{"id": "head", "node": "head"}, {"id": "body", "node": "body"}, {"id": "sprout", "node": "leaf"}],
		"expressions": [
			{"id": "happy", "fade": 0.35, "entries": [{"param": "mouth_smile", "blend": "add", "value": 0.7}, {"param": "cheek_blush", "blend": "add", "value": 0.45}]},
			{"id": "surprised", "fade": 0.15, "entries": [{"param": "mouth_open", "blend": "overwrite", "value": 0.8}, {"param": "cheek_blush", "blend": "overwrite", "value": 0.0}]},
			{"id": "sleepy", "fade": 0.6, "entries": [{"param": "eye_open_left", "blend": "multiply", "value": 0.3}, {"param": "eye_open_right", "blend": "multiply", "value": 0.3}, {"param": "mouth_smile", "blend": "add", "value": -0.3}]},
		],
		"motions": [
			{"id": "idle", "loop": true, "duration": 4.0, "fade_in": 0.4, "fade_out": 0.4, "curves": [
				{"param": "head_angle_z", "interp": "smooth", "keys": [[0, 0], [1, 4], [2, 0], [3, -4], [4, 0]]},
				{"param": "head_angle_x", "interp": "smooth", "keys": [[0, 0], [1.3, -6], [2.6, 6], [4, 0]]},
			]},
			{"id": "nod", "loop": false, "duration": 1.2, "fade_in": 0.1, "fade_out": 0.2, "curves": [
				{"param": "head_angle_y", "interp": "smooth", "keys": [[0, 0], [0.3, 18], [0.6, -4], [0.9, 12], [1.2, 0]]},
				{"param": "mouth_smile", "keys": [[0, 0.4], [0.3, 1.0], [1.2, 0.4]]},
			]},
			{"id": "look_around", "loop": true, "duration": 5.0, "fade_in": 0.3, "fade_out": 0.3, "curves": [
				{"param": "eye_ball_x", "interp": "smooth", "keys": [[0, 0], [1, 1], [2, 0], [3, -1], [4, 0], [5, 0]]},
				{"param": "head_angle_x", "interp": "smooth", "keys": [[0, 0], [1, 14], [2, 0], [3, -14], [4, 0], [5, 0]]},
			]},
		],
		"physics": [
			{"id": "sprout", "frequency": 2.4, "damping_ratio": 0.16, "kick": 1.0,
				"inputs": [{"param": "head_angle_x", "weight": 1.0}, {"param": "head_angle_z", "weight": 0.7}, {"param": "body_angle", "weight": 0.6}],
				"output": {"param": "sprout_sway", "scale": 0.9}},
		],
	}


func _p(id: String, nm: String, group: String, lo: float, hi: float, def: float) -> Dictionary:
	return {"id": id, "name": nm, "group": group, "min": lo, "max": hi, "default": def}


func _lattice(r: Rect2, cols: int, rows: int) -> Array:
	var out := []
	for j in range(rows + 1):
		for i in range(cols + 1):
			out.append(r.position + Vector2(r.size.x * i / cols, r.size.y * j / rows))
	return out


func _node_by_id(nodes: Array, id: String) -> Dictionary:
	for n: Dictionary in nodes:
		if n["id"] == id:
			return n
	return {}
