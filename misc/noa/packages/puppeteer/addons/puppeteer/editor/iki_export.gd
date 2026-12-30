@tool
class_name PuppeteerIkiExport
extends RefCounted
## Writes a Puppeteer figure as an ".iki" model (the open character format of the Iki project, MIT, format version 1), so
## other tools can open it. The mapping is the reverse of [PuppeteerIkiImport]: y is flipped and angles change sign, every
## layer becomes a part with a mesh, our groups become matrix deformers, our lattices warp deformers, and key shapes,
## sliders, expressions, motions, loops and spring physics carry over.
##
## Iki cannot carry everything a figure can. What is lost or only approximately kept is listed in the report ("skipped" and
## "approximated"), never dropped silently: curves become lattices (a curve has no counterpart), a key shape on a group that
## is not a straight line between the ends of the slider becomes one, two-slider key shapes on groups, draw order key shapes,
## blend modes, hit areas, slider groups and `repeat` are not carried, hidden layers get opacity 0, layers used only as
## masks are drawn (Iki draws masks too), occlusion is saved when Iki's rules allow it (occluders are plain layers, and a layer
## is not both masked and occluded), a lattice cannot sit under a lattice, and so on.
##
## The result is checked against the rules of the format (written from its description) before anything is returned; a figure
## that would produce a file the format refuses is an error, not a bad file.
##
## Editor code: it is not part of an exported game.

const TOOL_LABEL := "puppeteer@0.26.0"
const MAX_VERTICES := 65536
const PROCEDURAL := ["ParamEyeLOpen", "ParamEyeROpen", "ParamBreath", "ParamAmbientSway"]
const CURVE_LATTICE_COLS := 4
const MARGIN := 0.06

var _doc := {}
var _images: Array[Image] = []
var _report := {"ok": false, "error": "", "parts": 0, "deformers": 0, "skipped": [], "approximated": [], "warnings": []}
var _params := {}
var _by_id := {}
var _kids := {}
var _bindings := {}
var _used := {}
var _deformers: Array = []
var _dinfo := {}
var _meshes: Array = [] # {part, order, index}
var _wants_masks := {}
var _wants_occluders := {} # mesh id -> {by, rest, binding (or {})}
var _approx_seen := {}
var _texture_count := 0
var _plain_texture := false ## a layer without a picture (a generated shape) needs one white pixel block to be colored through


## Converts a document. Returns {ok, error, iki, report}; [param images] are the pictures the document's meshes use.
static func export_document(doc: Dictionary, images: Array[Image]) -> Dictionary:
	var e := PuppeteerIkiExport.new()
	return e._run(doc, images)


## Converts the open figure and writes the file. The result has the same keys as [method export_document].
static func export_file(document: PuppeteerDocument, path: String) -> Dictionary:
	var result := export_document(document.document, document.images)
	if not result["ok"]:
		return result
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		result["ok"] = false
		result["error"] = "Cannot write %s (%s)." % [path, error_string(FileAccess.get_open_error())]
		result["report"]["ok"] = false
		result["report"]["error"] = result["error"]
		return result
	f.store_string(JSON.stringify(result["iki"], "", false, true))
	f.close()
	return result


func _fail(message: String) -> Dictionary:
	_report["ok"] = false
	_report["error"] = message
	return {"ok": false, "error": message, "iki": {}, "report": _report}


func _skip(what: String) -> void:
	(_report["skipped"] as Array).append(what)


func _approx(what: String) -> void:
	if not _approx_seen.has(what):
		_approx_seen[what] = true
		(_report["approximated"] as Array).append(what)


func _new_id(base: String) -> String:
	var id := base
	var n := 2
	while _used.has(id):
		id = "%s_%d" % [base, n]
		n += 1
	_used[id] = true
	return id


# ---------------------------------------------------------------------------------------------------------------

func _run(doc: Dictionary, images: Array[Image]) -> Dictionary:
	var problems := PuppeteerFigureData.validate(doc)
	if not problems.is_empty():
		return _fail("The figure is not valid: %s" % problems[0])
	if String(doc.get("backend", "puppeteer")) != "puppeteer":
		return _fail("This figure is played by another backend; only Puppeteer's own figures can be saved as .iki.")
	_doc = doc
	_images = images
	_texture_count = images.size()
	_plain_texture = false
	for p: Dictionary in doc.get("parameters", []):
		var lo := float(p.get("min", 0.0))
		var hi := float(p.get("max", 1.0))
		if hi <= lo:
			return _fail("The slider \"%s\" has an empty range." % String(p["id"]))
		_params[String(p["id"])] = {"min": lo, "max": hi, "default": clampf(float(p.get("default", lo)), lo, hi)}
		if bool(p.get("repeat", false)):
			_approx("Sliders that wrap around (repeat) do not wrap in Iki.")
	for n: Dictionary in doc["nodes"]:
		_by_id[String(n["id"])] = n
		_used[String(n["id"])] = true
		var parent := String(n.get("parent", ""))
		if not _kids.has(parent):
			_kids[parent] = []
		(_kids[parent] as Array).append(n)
	for b: Dictionary in doc.get("bindings", []):
		var nid := String(b["node"])
		if not _bindings.has(nid):
			_bindings[nid] = []
		(_bindings[nid] as Array).append(b)
	var iki := {"version": 1, "name": String(doc.get("name", "figure")).strip_edges() if String(doc.get("name", "")).strip_edges() != "" else "figure",
			"generator": {"tool": TOOL_LABEL}, "parameters": [], "textures": [], "parts": []}
	for p: Dictionary in doc.get("parameters", []):
		iki["parameters"].append({"id": String(p["id"]), "name": String(p.get("name", p["id"])), "min": _params[String(p["id"])]["min"], "max": _params[String(p["id"])]["max"], "default": _params[String(p["id"])]["default"]})
	for img in images:
		iki["textures"].append({"source": "data:image/png;base64," + Marshalls.raw_to_base64(img.save_png_to_buffer())})
	for n: Dictionary in _kids.get("", []):
		_node(n, "", {"factor": 1.0, "bindings": []})
	if _plain_texture:
		var white := Image.create_empty(4, 4, false, Image.FORMAT_RGBA8)
		white.fill(Color.WHITE)
		iki["textures"].append({"source": "data:image/png;base64," + Marshalls.raw_to_base64(white.save_png_to_buffer())})
	_finish_parts(iki)
	if not _deformers.is_empty():
		iki["deformers"] = _deformers
	_physics(iki)
	_expressions(iki)
	_motions(iki)
	if not (doc.get("hit_areas", []) as Array).is_empty():
		_skip("Hit areas (%d) are not saved: Iki has no clickable regions." % (doc["hit_areas"] as Array).size())
	_standard_note()
	_canvas(iki)
	_report["parts"] = (iki["parts"] as Array).size()
	_report["deformers"] = _deformers.size()
	var bad := check(iki)
	if not bad.is_empty():
		return _fail("Internal error: the .iki model would not pass the format's checks (%s)." % bad[0])
	_report["ok"] = true
	return {"ok": true, "error": "", "iki": iki, "report": _report}


# ---------------------------------------------------------------------------------------------------------------
# The tree

func _node(n: Dictionary, parent_deformer: String, opq: Dictionary) -> void:
	var id := String(n["id"])
	var bs: Array = _bindings.get(id, [])
	match String(n["type"]):
		"part":
			var child_opq := {"factor": float(opq["factor"]) * float(n.get("opacity", 1.0)), "bindings": (opq["bindings"] as Array).duplicate()}
			for b: Dictionary in bs:
				if b["property"] == "opacity":
					if (b["params"] as Array).size() != 1:
						_skip("Group \"%s\": an opacity key shape on two sliders is not saved." % id)
						continue
					var ends := _ends(b, "Group \"%s\" opacity" % id)
					child_opq["bindings"].append({"parameter": String(b["params"][0]), "channel": "opacity", "from": float(ends[0]), "to": float(ends[1])})
			var d := _matrix_for(n, parent_deformer, bs)
			for c: Dictionary in _kids.get(id, []):
				_node(c, d, child_opq)
		"warp":
			var d := _warp_for(n, parent_deformer, bs)
			for c: Dictionary in _kids.get(id, []):
				_node(c, d, opq)
		"curve":
			var d := _curve_for(n, parent_deformer, bs)
			for c: Dictionary in _kids.get(id, []):
				_node(c, d, opq)
		"mesh":
			_mesh(n, parent_deformer, opq, bs)


static func _vec(a: Variant) -> Vector2:
	return Vector2(float(a[0]), float(a[1]))


## A point inside the rest grid of the warp deformer [param warp_id] (Iki's rule for a matrix deformer hanging from a warp)? If not,
## the deformer hangs from the warp's own parent instead, which is noted.
func _attach(parent: String, pivot: Vector2, what: String) -> String:
	var cur := parent
	while cur != "" and _dinfo[cur]["kind"] == "warp":
		var r: Rect2 = _dinfo[cur]["rect"]
		if r.grow(0.0001).has_point(pivot):
			return cur
		_approx("%s lies outside the lattice it hangs from; it is saved outside the lattice, so the lattice no longer bends it." % what)
		cur = String(_dinfo[cur]["parent"])
	return cur


func _matrix_for(n: Dictionary, parent: String, bs: Array) -> String:
	var id := String(n["id"])
	var origin := _vec(n.get("origin", [0, 0]))
	var t := _vec(n.get("translate", [0, 0]))
	var rot := float(n.get("rotate", 0.0))
	var sc := _vec(n.get("scale", [1, 1]))
	var bindings := _matrix_bindings(n, bs, sc)
	var identity := t == Vector2.ZERO and absf(rot) < 0.00001 and sc == Vector2.ONE
	if identity and bindings.is_empty():
		return parent # nothing to carry: the group only ordered layers
	var pivot := Vector2(origin.x, -origin.y)
	var did := _new_id(id)
	var d := {"kind": "matrix", "id": did, "pivot": {"x": pivot.x, "y": pivot.y},
			"transform": {"x": t.x, "y": -t.y, "rotation": -rot, "scaleX": sc.x, "scaleY": sc.y}}
	var par := _attach(parent, pivot, "Group \"%s\"" % id)
	if par != "":
		d["parent"] = par
	if not bindings.is_empty():
		d["bindings"] = bindings
	_deformers.append(d)
	_dinfo[did] = {"kind": "matrix", "parent": par}
	return did


## The values of a one-slider key shape at the two ends of the slider, [param what] names it for the report. A key shape that is not a
## straight line between them is saved as one (noted).
func _ends(b: Dictionary, what: String) -> Array:
	var pid := String(b["params"][0])
	var lo: float = _params[pid]["min"]
	var hi: float = _params[pid]["max"]
	var a: Variant = PuppeteerKeyShapes.evaluate(b, [lo])
	var z: Variant = PuppeteerKeyShapes.evaluate(b, [hi])
	for t in [0.25, 0.5, 0.75]:
		var got: Variant = PuppeteerKeyShapes.evaluate(b, [lerpf(lo, hi, t)])
		var want: Variant = _lerp_any(a, z, t)
		if _distance(got, want) > 0.001 * maxf(1.0, _distance(a, z)):
			_approx("%s is not a straight line between the ends of its slider; it is saved as one (Iki blends linearly over the slider's range)." % what)
			break
	return [a, z]


static func _lerp_any(a: Variant, b: Variant, t: float) -> Variant:
	if a is Array:
		var out := []
		for i in (a as Array).size():
			out.append(lerpf(float(a[i]), float(b[i]), t))
		return out
	return lerpf(float(a), float(b), t)


static func _distance(a: Variant, b: Variant) -> float:
	if a is Array:
		var s := 0.0
		for i in (a as Array).size():
			s += absf(float(a[i]) - float(b[i]))
		return s
	return absf(float(a) - float(b))


func _matrix_bindings(n: Dictionary, bs: Array, base_scale: Vector2) -> Array:
	var out := []
	var id := String(n["id"])
	var scale_count := 0
	for b: Dictionary in bs:
		var prop := String(b["property"])
		if prop == "opacity":
			continue
		if (b["params"] as Array).size() != 1:
			_skip("Group \"%s\": a %s key shape on two sliders is not saved (Iki groups take one slider per key shape)." % [id, prop])
			continue
		if not ["translate", "rotate", "scale"].has(prop):
			_skip("Group \"%s\": a %s key shape is not saved." % [id, prop])
			continue
		var pid := String(b["params"][0])
		var ends := _ends(b, "Group \"%s\" %s" % [id, prop])
		match prop:
			"translate":
				if absf(float(ends[0][0])) > 0.0 or absf(float(ends[1][0])) > 0.0:
					out.append({"parameter": pid, "channel": "translateX", "from": float(ends[0][0]), "to": float(ends[1][0])})
				if absf(float(ends[0][1])) > 0.0 or absf(float(ends[1][1])) > 0.0:
					out.append({"parameter": pid, "channel": "translateY", "from": -float(ends[0][1]), "to": -float(ends[1][1])})
			"rotate":
				out.append({"parameter": pid, "channel": "rotate", "from": -float(ends[0]), "to": -float(ends[1])})
			"scale":
				scale_count += 1
				# ours multiplies the group's own scale, Iki adds to it
				for axis in 2:
					var f0 := float(ends[0][axis])
					var f1 := float(ends[1][axis])
					if absf(f0 - 1.0) > 0.0 or absf(f1 - 1.0) > 0.0:
						out.append({"parameter": pid, "channel": "scaleX" if axis == 0 else "scaleY", "from": base_scale[axis] * (f0 - 1.0), "to": base_scale[axis] * (f1 - 1.0)})
	if scale_count > 1:
		_approx("Group \"%s\": several scale key shapes (multiplied here, added in Iki)." % id)
	return out


# ---------------------------------------------------------------------------------------------------------------
# Lattices and curves

func _grid_points(r: Array, cols: int, rows: int) -> Array:
	var pts := []
	var rx := float(r[0])
	var ry := float(r[1])
	var rw := float(r[2])
	var rh := float(r[3])
	for j in rows + 1:
		for i in cols + 1:
			pts.append(rx + rw * i / cols)
			pts.append(-(ry + rh * j / rows))
	return pts


func _warp_for(n: Dictionary, parent: String, bs: Array) -> String:
	var id := String(n["id"])
	var r: Array = n["rect"]
	var cols := int(n["cols"])
	var rows := int(n["rows"])
	if float(r[2]) <= 0.0 or float(r[3]) <= 0.0:
		_skip("Lattice \"%s\" has no size; it is left out." % id)
		return parent
	var grid := _grid_points(r, cols, rows)
	if n.has("points"):
		var own := _own_grid(n["points"], cols, rows)
		if own.is_empty():
			_approx("Lattice \"%s\": its resting points are not a regular grid (columns and rows lined up); Iki needs one, so they are straightened." % id)
		else:
			grid = own
	var count := 2 * (cols + 1) * (rows + 1)
	var convert := func(flat: Variant) -> Array:
		return _flip_offsets(flat, count, 1.0, 1.0)
	return _add_warp(id, parent, grid, cols, rows, bs, convert, "Lattice \"%s\"" % id)


## The resting points of a lattice as Iki's grid (y flipped), or [] if columns and rows are not lined up as Iki requires.
func _own_grid(points: Array, cols: int, rows: int) -> Array:
	if points.size() != 2 * (cols + 1) * (rows + 1):
		return []
	var out := []
	for i in range(0, points.size() - 1, 2):
		out.append(float(points[i]))
		out.append(-float(points[i + 1]))
	for c in range(1, cols + 1):
		if float(out[2 * c]) <= float(out[2 * (c - 1)]):
			return []
	for r in range(1, rows + 1):
		if float(out[2 * r * (cols + 1) + 1]) >= float(out[2 * (r - 1) * (cols + 1) + 1]):
			return []
	for r in rows + 1:
		for c in cols + 1:
			var k := 2 * (r * (cols + 1) + c)
			if absf(float(out[k]) - float(out[2 * c])) > 0.000001 or absf(float(out[k + 1]) - float(out[2 * r * (cols + 1) + 1])) > 0.000001:
				return []
	return out


func _flip_offsets(flat: Variant, expected: int, sx: float, sy: float) -> Array:
	var out := []
	out.resize(expected)
	out.fill(0.0)
	var src: Array = flat
	for i in range(0, mini(src.size(), expected) - 1, 2):
		out[i] = float(src[i]) / sx
		out[i + 1] = -float(src[i + 1]) / sy
	return out


func _add_warp(id: String, parent: String, grid: Array, cols: int, rows: int, bs: Array, convert: Callable, label: String) -> String:
	var x0 := float(grid[0])
	var x1 := float(grid[2 * cols])
	var y0 := float(grid[1])
	var y1 := float(grid[2 * rows * (cols + 1) + 1])
	var center := Vector2((x0 + x1) * 0.5, (y0 + y1) * 0.5)
	var par := parent
	if parent != "" and _dinfo[parent]["kind"] == "warp":
		# Iki: a lattice hangs from a matrix deformer, never from another lattice; the link keeps its place
		var link := _new_id(id + "_link")
		var lp := _attach(parent, center, label)
		var l := {"kind": "matrix", "id": link, "pivot": {"x": center.x, "y": center.y}}
		if lp != "":
			l["parent"] = lp
		_deformers.append(l)
		_dinfo[link] = {"kind": "matrix", "parent": lp}
		_approx("%s hangs from another lattice; Iki does not nest lattices, so it only rides the outer one rigidly." % label)
		par = link
	var did := _new_id(id)
	var d := {"kind": "warp", "id": did, "grid": {"cols": cols, "rows": rows, "points": grid}}
	if par != "":
		d["parent"] = par
	_grid_bindings(d, bs, convert, label)
	_deformers.append(d)
	var rect := Rect2(x0, y1, x1 - x0, y0 - y1)
	_dinfo[did] = {"kind": "warp", "parent": par, "rect": rect}
	return did


## The key shapes of a lattice as Iki grid warps: one slider each (several allowed), or one two-slider shape (not both).
func _grid_bindings(d: Dictionary, bs: Array, convert: Callable, label: String) -> void:
	var one := []
	var two := []
	for b: Dictionary in bs:
		if b["property"] != "offsets":
			_skip("%s: a %s key shape is not saved." % [label, b["property"]])
			continue
		var forms := _forms(b, convert, label)
		if forms.is_empty():
			continue
		if forms.has("keyforms"):
			one.append(forms)
		else:
			two.append(forms)
	if not one.is_empty():
		d["warps"] = one
		if not two.is_empty():
			_skip("%s: Iki lattices take one-slider shapes or one two-slider shape, not both; %d two-slider shape(s) left out." % [label, two.size()])
	elif not two.is_empty():
		d["warp2d"] = two[0]
		if two.size() > 1:
			_skip("%s: Iki lattices take one two-slider shape; %d more left out." % [label, two.size() - 1])


## [param b] as Iki keyforms (one slider) or a keyform grid (two sliders); [param convert] turns a stored value into Iki's flat offsets.
func _forms(b: Dictionary, convert: Callable, label: String) -> Dictionary:
	var pids: Array = b["params"]
	if pids.size() == 1:
		var pid := String(pids[0])
		var stops := _stops(b["keys"], _params[pid], 1)
		var kfs := []
		for s: float in stops:
			kfs.append({"value": s, "offsets": convert.call(PuppeteerKeyShapes.evaluate(b, [s]))})
		return {"parameter": pid, "keyforms": kfs}
	if pids.size() != 2 or pids[0] == pids[1]:
		_skip("%s: a key shape on these sliders is not saved." % label)
		return {}
	var px := String(pids[0])
	var py := String(pids[1])
	var sx := _stops(b["keys"][0], _params[px], 2)
	var sy := _stops(b["keys"][1], _params[py], 2)
	var kf2 := []
	for j in sy.size():
		for i in sx.size():
			kf2.append({"offsets": convert.call(PuppeteerKeyShapes.evaluate(b, [sx[i], sy[j]]))})
	return {"parameter": px, "parameterY": py, "valuesX": sx, "valuesY": sy, "keyforms2d": kf2}


## The slider values a key shape has keys at, inside the slider's range, ascending and distinct; at least [param at_least] of them
## (a one-key axis gets the far end of the slider as a second stop, where the shape holds the same value).
static func _stops(keys: Array, info: Dictionary, at_least: int) -> Array:
	var lo: float = info["min"]
	var hi: float = info["max"]
	var out: Array = []
	for k in keys:
		var v := clampf(float(k), lo, hi)
		var seen := false
		for o: float in out:
			if absf(o - v) < 0.000001:
				seen = true
		if not seen:
			out.append(v)
	out.sort()
	if out.size() < at_least:
		var extra := lo if absf(out[0] - lo) > 0.000001 else hi
		out.append(extra)
		out.sort()
	return out


func _curve_for(n: Dictionary, parent: String, bs: Array) -> String:
	var id := String(n["id"])
	var from := _vec(n["from"])
	var to := _vec(n["to"])
	var count := int(n["count"])
	var rest_pts := PackedVector2Array()
	var pts := PackedVector2Array()
	var low_x := INF
	var low_y := INF
	var high_x := -INF
	var high_y := -INF
	for c: Dictionary in _kids.get(id, []):
		for p in PuppeteerDeformers.points_of(_doc, c, Transform2D(), 0):
			low_x = minf(low_x, p.x)
			low_y = minf(low_y, p.y)
			high_x = maxf(high_x, p.x)
			high_y = maxf(high_y, p.y)
	if low_x == INF or from.distance_to(to) <= 0.0001:
		return parent # nothing below it to bend
	var gx := maxf((high_x - low_x) * MARGIN, 0.5)
	var gy := maxf((high_y - low_y) * MARGIN, 0.5)
	var r := [low_x - gx, low_y - gy, high_x - low_x + 2.0 * gx, high_y - low_y + 2.0 * gy]
	var cols := CURVE_LATTICE_COLS
	var rows := maxi(8, 4 * (count - 1))
	for j in rows + 1:
		for i in cols + 1:
			rest_pts.append(Vector2(float(r[0]) + float(r[2]) * i / cols, float(r[1]) + float(r[3]) * j / rows))
	var rest_ctrl := PackedVector2Array()
	for i in count:
		rest_ctrl.append(from.lerp(to, float(i) / (count - 1)))
	var convert := func(flat: Variant) -> Array:
		var ctrl := rest_ctrl.duplicate()
		var src: Array = flat
		for i in count:
			if 2 * i + 1 < src.size():
				ctrl[i] += Vector2(float(src[2 * i]), float(src[2 * i + 1]))
		var bent := PuppeteerRuntime.curve_points(rest_pts, ctrl, from, to)
		var out := []
		for i in rest_pts.size():
			out.append(bent[i].x - rest_pts[i].x)
			out.append(-(bent[i].y - rest_pts[i].y))
		return out
	_approx("Curve \"%s\" is saved as a lattice of %d x %d cells (Iki has no curves)." % [id, cols, rows])
	return _add_warp(id, parent, _grid_points(r, cols, rows), cols, rows, bs, convert, "Curve \"%s\"" % id)


# ---------------------------------------------------------------------------------------------------------------
# Layers

func _mesh(n: Dictionary, parent: String, opq: Dictionary, bs: Array) -> void:
	var id := String(n["id"])
	var verts: Array = n["vertices"]
	var count := verts.size() / 2
	if count > MAX_VERTICES:
		_skip("Layer \"%s\" has %d vertices; Iki allows %d. It is left out." % [id, count, MAX_VERTICES])
		return
	var tex := int(n.get("texture", 0))
	var plain := tex < 0 and n.has("generated")
	if String(n.get("generated", "")) == "blink_front" and String(n.get("blend", "normal")) != "normal":
		_approx("The lash copies that keep the lash in front of the iris while blinking are left out (Iki has no multiply blend).")
		return
	if plain:
		tex = _texture_count # the white block is appended after the figure's own pictures
		_plain_texture = true
	elif tex < 0 or tex >= _texture_count:
		_skip("Layer \"%s\" uses a picture the figure does not have. It is left out." % id)
		return
	var low := Vector2(INF, INF)
	var high := Vector2(-INF, -INF)
	for i in count:
		low = Vector2(minf(low.x, float(verts[2 * i])), minf(low.y, float(verts[2 * i + 1])))
		high = Vector2(maxf(high.x, float(verts[2 * i])), maxf(high.y, float(verts[2 * i + 1])))
	var center := (low + high) * 0.5
	var w := maxf(high.x - low.x, 0.001)
	var h := maxf(high.y - low.y, 0.001)
	var local := []
	for i in count:
		local.append((float(verts[2 * i]) - center.x) / w)
		local.append((center.y - float(verts[2 * i + 1])) / h)
	var uvs := []
	for u in n["uvs"]:
		uvs.append(0.5 if plain else clampf(float(u), 0.0, 1.0))
	var tris := []
	for ix in n["indices"]:
		tris.append(int(ix))
	var color := [1.0, 1.0, 1.0, 1.0]
	if n.has("color"):
		for k in 4:
			color[k] = clampf(float(n["color"][k]) if (n["color"] as Array).size() > k else 1.0, 0.0, 1.0)
	var hidden := bool(n.get("hidden", false))
	var mask_only := bool(n.get("mask_only", false))
	var opacity := float(opq["factor"]) * float(n.get("opacity", 1.0))
	if mask_only:
		_approx("Layers that are only masks are drawn in Iki (it draws mask layers too).")
	elif hidden:
		opacity = 0.0
		_approx("Hidden layers are saved with opacity 0.")
	if String(n.get("blend", "normal")) != "normal":
		_skip("Layer \"%s\": the %s blend mode is not saved; it is drawn normally." % [id, n["blend"]])
	if opacity > 1.0:
		_approx("Layer opacity above 1 is saved as 1.")
	var part := {"id": id, "color": color, "width": w, "height": h, "transform": {"x": center.x, "y": -center.y, "opacity": clampf(opacity, 0.0, 1.0)},
			"order": 0, "texture": {"index": tex, "uv": {"x": 0.0, "y": 0.0, "width": 1.0, "height": 1.0}},
			"mesh": {"vertices": local, "uvs": uvs, "indices": tris}}
	if parent != "":
		part["deformer"] = parent
	var pb: Array = (opq["bindings"] as Array).duplicate(true)
	var occlusion_binding := {}
	var warps := []
	var warps2d := []
	var offset_convert := func(flat: Variant) -> Array:
		return _flip_offsets(flat, 2 * count, w, h)
	for b: Dictionary in bs:
		match String(b["property"]):
			"opacity":
				if (b["params"] as Array).size() != 1:
					_skip("Layer \"%s\": an opacity key shape on two sliders is not saved." % id)
				else:
					var ends := _ends(b, "Layer \"%s\" opacity" % id)
					pb.append({"parameter": String(b["params"][0]), "channel": "opacity", "from": float(ends[0]), "to": float(ends[1])})
			"offsets":
				var forms := _forms(b, offset_convert, "Layer \"%s\"" % id)
				if forms.is_empty():
					continue
				if forms.has("keyforms"):
					warps.append(forms)
				else:
					warps2d.append(forms)
			"draw_order":
				_skip("Layer \"%s\": a draw order key shape is not saved (Iki's order is fixed)." % id)
			"occlusion":
				if (b["params"] as Array).size() != 1:
					_skip("Layer \"%s\": an occlusion key shape on two sliders is not saved." % id)
				else:
					occlusion_binding = b
	if n.has("occluded_by") and not (n["occluded_by"] as Array).is_empty():
		_wants_occluders[id] = {"by": (n["occluded_by"] as Array).duplicate(), "rest": clampf(float(n.get("occlusion", 1.0)), 0.0, 1.0), "binding": occlusion_binding}
	if not pb.is_empty():
		part["bindings"] = pb
	if not warps.is_empty():
		part["warps"] = warps
	if not warps2d.is_empty():
		part["warps2d"] = warps2d
	(_meshes as Array).append({"part": part, "order": float(n.get("draw_order", 0.0)), "index": _meshes.size()})
	if n.has("masks") and not (n["masks"] as Array).is_empty():
		_wants_masks[id] = (n["masks"] as Array).duplicate()


func _finish_parts(iki: Dictionary) -> void:
	_meshes.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		return a["order"] < b["order"] or (a["order"] == b["order"] and a["index"] < b["index"]))
	var ids := {}
	for m: Dictionary in _meshes:
		ids[m["part"]["id"]] = m["part"]
	for rank in _meshes.size():
		var part: Dictionary = _meshes[rank]["part"]
		part["order"] = rank
		var wants: Array = _wants_masks.get(part["id"], [])
		var masks := []
		for mid in wants:
			var m := String(mid)
			if m == part["id"] or masks.has(m) or not ids.has(m):
				continue
			if _wants_occluders.has(m):
				_skip("Layer \"%s\": its mask \"%s\" is itself occluded; Iki does not allow that." % [part["id"], m])
				continue
			if _wants_masks.has(m):
				_skip("Layer \"%s\": its mask \"%s\" is itself masked; Iki does not nest masks." % [part["id"], m])
				continue
			masks.append(m)
		if not masks.is_empty():
			part["clip"] = {"masks": masks}
		if _wants_occluders.has(part["id"]):
			_add_occlusion(part, _wants_occluders[part["id"]], ids)
		(iki["parts"] as Array).append(part)


## Occlusion of a layer: the occluders must be other layers that are neither masked nor occluded themselves, and a layer is
## not both masked and occluded. The amount is keyed on one slider (a constant amount is written on the first slider that is
## not a spring's output).
func _add_occlusion(part: Dictionary, want: Dictionary, ids: Dictionary) -> void:
	var id := String(part["id"])
	if part.has("clip"):
		_skip("Layer \"%s\": Iki does not allow a layer to be masked and occluded; the occlusion is left out." % id)
		return
	var by := []
	for oid in want["by"]:
		var o := String(oid)
		if o == id or by.has(o) or not ids.has(o):
			continue
		if _wants_occluders.has(o) or _wants_masks.has(o):
			_skip("Layer \"%s\": its occluder \"%s\" is itself masked or occluded; Iki does not allow that." % [id, o])
			continue
		if float(ids[o]["transform"]["opacity"]) == 0.0:
			_approx("Layer \"%s\" occludes \"%s\" while hidden; Iki saves a hidden layer with opacity 0, so it covers nothing there." % [o, id])
		by.append(o)
	if by.is_empty():
		return
	var rest: float = want["rest"]
	var stops := []
	var b: Dictionary = want["binding"]
	var pid := ""
	if b.is_empty():
		var outputs := {}
		for ph: Dictionary in _doc.get("physics", []):
			outputs[String(ph["output"]["param"])] = true
		for k in _params:
			if not outputs.has(k):
				pid = k
				break
		if pid == "":
			_skip("Layer \"%s\": occlusion needs a slider to be saved on and the figure has none." % id)
			return
		stops.append({"value": float(_params[pid]["default"]), "amount": rest})
	else:
		pid = String(b["params"][0])
		for ph: Dictionary in _doc.get("physics", []):
			if String(ph["output"]["param"]) == pid:
				_skip("Layer \"%s\": its occlusion slider \"%s\" is a spring's output; Iki does not allow that, the occlusion is left out." % [id, pid])
				return
		var lo: float = _params[pid]["min"]
		var hi: float = _params[pid]["max"]
		var last := -INF
		for k: Variant in b["keys"]:
			var v := clampf(float(k), lo, hi)
			if v <= last:
				continue
			last = v
			stops.append({"value": v, "amount": clampf(rest * float(PuppeteerKeyShapes.evaluate(b, [v])), 0.0, 1.0)})
	part["occlusion"] = {"by": by, "parameter": pid, "stops": stops}


# ---------------------------------------------------------------------------------------------------------------
# Physics, expressions, motions

func _physics(iki: Dictionary) -> void:
	var all_inputs := {}
	for p: Dictionary in _doc.get("physics", []):
		for i: Dictionary in p.get("inputs", []):
			all_inputs[String(i["param"])] = true
	var outputs := {}
	var ids := {}
	var out_list := []
	for p: Dictionary in _doc.get("physics", []):
		var out := String(p["output"]["param"])
		var label := "Spring \"%s\"" % String(p.get("id", "?"))
		if not _params.has(out):
			_skip("%s: its output slider does not exist." % label)
			continue
		if outputs.has(out) or all_inputs.has(out):
			_skip("%s: Iki allows one spring per output slider and no feedback from an output into a spring." % label)
			continue
		var ins := []
		var seen := {}
		for i: Dictionary in p.get("inputs", []):
			var pid := String(i["param"])
			if _params.has(pid) and pid != out and not seen.has(pid):
				seen[pid] = true
				ins.append({"parameter": pid, "weight": float(i.get("weight", 1.0)), "mode": "follow"})
		if ins.is_empty():
			_skip("%s: it has no usable input slider." % label)
			continue
		outputs[out] = true
		var w := TAU * maxf(0.1, float(p.get("frequency", 2.0)))
		var zeta := clampf(float(p.get("damping_ratio", 0.25)), 0.02, 4.0)
		var rid := String(p.get("id", "spring"))
		var n := 2
		var base := rid
		while ids.has(rid):
			rid = "%s_%d" % [base, n]
			n += 1
		ids[rid] = true
		if float(p.get("kick", 0.0)) != 0.0:
			_approx("Springs: the \"kick\" (extra push when a slider moves fast) is not saved.")
		_approx("Springs are saved with mass 1 and spring constants from frequency and damping; inputs are normalized around the middle of the slider here and around its default in Iki, so the motion can differ a little.")
		out_list.append({"id": rid, "inputs": ins, "output": {"parameter": out, "scale": float(p["output"].get("scale", 1.0))}, "mass": 1.0, "stiffness": w * w, "damping": 2.0 * zeta * w})
	if not out_list.is_empty():
		iki["physics"] = out_list
	for ch: Dictionary in _doc.get("chains", []):
		_skip("Chain \"%s\" is not saved (Iki's chain physics is a different solver; the hair or skirt will not swing in Iki)." % String(ch.get("id", "?")))


func _expressions(iki: Dictionary) -> void:
	var out := []
	var ids := {}
	for e: Dictionary in _doc.get("expressions", []):
		var entries := []
		var seen := {}
		for en: Dictionary in e.get("entries", []):
			var pid := String(en["param"])
			if _params.has(pid) and not seen.has(pid):
				seen[pid] = true
				entries.append({"parameter": pid, "value": float(en.get("value", 0.0)), "blend": String(en.get("blend", "add"))})
		var id := String(e.get("id", "expression"))
		if entries.is_empty() or ids.has(id):
			_skip("Expression \"%s\" has no usable entries or repeats a name; it is left out." % id)
			continue
		ids[id] = true
		var fade := maxf(0.0, float(e.get("fade", 0.4)))
		out.append({"id": id, "description": id if id.strip_edges() != "" else "expression", "fadeIn": fade, "fadeOut": fade, "parameters": entries})
	if not out.is_empty():
		iki["expressions"] = out


func _motions(iki: Dictionary) -> void:
	var motions := {}
	var loops := {}
	for m: Dictionary in _doc.get("motions", []):
		var id := String(m.get("id", "motion")).strip_edges()
		var duration := float(m.get("duration", 1.0))
		var loop := bool(m.get("loop", false))
		var curves := []
		var seen := {}
		if duration <= 0.0 or id == "":
			_skip("Motion \"%s\" has no length; it is left out." % id)
			continue
		for c: Dictionary in m.get("curves", []):
			var pid := String(c["param"])
			if not _params.has(pid) or seen.has(pid):
				continue
			if loop and PROCEDURAL.has(pid):
				_skip("Loop \"%s\": Iki keeps %s procedural, so its curve there is left out." % [id, pid])
				continue
			var keys := []
			var last := -1.0
			var sorted_keys: Array = (c.get("keys", []) as Array).duplicate()
			sorted_keys.sort_custom(func(a: Array, b: Array) -> bool: return float(a[0]) < float(b[0]))
			for k: Array in sorted_keys:
				var t := clampf(float(k[0]), 0.0, duration)
				if t <= last:
					continue
				last = t
				keys.append([t, float(k[1])])
			if keys.is_empty():
				continue
			seen[pid] = true
			curves.append({"parameter": pid, "keys": keys, "interpolation": "smooth" if String(c.get("interp", "linear")) == "smooth" else "linear"})
		if curves.is_empty():
			_skip("Motion \"%s\" has no usable curves; it is left out." % id)
			continue
		var clip := {"description": id, "duration": duration, "fadeIn": minf(duration, maxf(0.0, float(m.get("fade_in", 0.2)))), "fadeOut": minf(duration, maxf(0.0, float(m.get("fade_out", 0.2)))), "curves": curves}
		if loop:
			loops[id] = [clip]
		else:
			if id == "Idle":
				_approx("A motion named \"Idle\" is saved as \"Idle_motion\" (Iki keeps that name for the loop).")
				id = "Idle_motion"
			motions[id] = [clip]
	if not motions.is_empty():
		iki["motions"] = motions
	if not loops.is_empty():
		iki["loops"] = loops


func _standard_note() -> void:
	var expected := {"eye_open_left": "ParamEyeLOpen", "eye_open_right": "ParamEyeROpen", "look_x": "ParamEyeBallX", "look_y": "ParamEyeBallY",
			"mouth_open": "ParamMouthOpenY", "mouth_smile": "ParamMouthForm", "mouth_width": "ParamMouthWidth", "mouth_x": "ParamMouthX", "mouth_corner": "ParamMouthCorner", "breath": "ParamBreath", "angle_x": "ParamAngleX", "angle_y": "ParamAngleY", "angle_z": "ParamAngleZ"}
	for key: String in _doc.get("standard", {}):
		if expected.has(key) and String(_doc["standard"][key]) != expected[key]:
			_approx("The standard slider names (%s is \"%s\") are not saved; Iki recognizes Live2D-style ids such as %s." % [key, _doc["standard"][key], expected[key]])
			return


func _canvas(iki: Dictionary) -> void:
	var mx := 1.0
	var my := 1.0
	for part: Dictionary in iki["parts"]:
		var t: Dictionary = part["transform"]
		mx = maxf(mx, absf(float(t["x"])) + float(part["width"]) * 0.5)
		my = maxf(my, absf(float(t["y"])) + float(part["height"]) * 0.5)
	var cw := ceilf(2.0 * mx * 1.02)
	var ch := ceilf(2.0 * my * 1.02)
	var old: Array = _doc.get("imported_from", {}).get("canvas", [])
	if old.size() == 2:
		cw = maxf(cw, float(old[0]))
		ch = maxf(ch, float(old[1]))
	iki["canvas"] = {"width": cw, "height": ch}


## A short text of what a save did and did not carry over, for a window.
static func describe(report: Dictionary) -> String:
	if not report.get("ok", false):
		return "Could not save as .iki: %s" % report.get("error", "unknown error")
	var lines := PackedStringArray()
	lines.append("Saved %d layers and %d deformers." % [report["parts"], report["deformers"]])
	for key in ["skipped", "approximated"]:
		var items: Array = report[key]
		if not items.is_empty():
			lines.append("%s (%d):" % ["Not carried over" if key == "skipped" else "Carried over approximately", items.size()])
			for i in mini(items.size(), 14):
				lines.append("  " + String(items[i]))
			if items.size() > 14:
				lines.append("  ... and %d more" % (items.size() - 14))
	return "\n".join(lines)


# ---------------------------------------------------------------------------------------------------------------
# The format's rules (written from its description), applied to the result

## Problems that would make a reader of the format refuse [param m] (empty = fine).
static func check(m: Dictionary) -> PackedStringArray:
	var out := PackedStringArray()
	if int(m.get("version", 0)) != 1:
		out.append("version must be 1")
	var canvas: Dictionary = m.get("canvas", {})
	if float(canvas.get("width", 0)) <= 0.0 or float(canvas.get("height", 0)) <= 0.0:
		out.append("canvas must be larger than 0")
	var params := {}
	for p: Dictionary in m.get("parameters", []):
		if params.has(p["id"]):
			out.append("duplicate parameter id %s" % p["id"])
		params[p["id"]] = [float(p["min"]), float(p["max"])]
		if float(p["min"]) >= float(p["max"]):
			out.append("parameter %s has an empty range" % p["id"])
	var tex_count := (m.get("textures", []) as Array).size()
	for t: Dictionary in m.get("textures", []):
		if not String(t.get("source", "")).begins_with("data:image/"):
			out.append("a texture is not a data:image/ URI")
	var part_ids := {}
	for p: Dictionary in m.get("parts", []):
		if part_ids.has(p["id"]):
			out.append("part id %s is used twice" % p["id"])
		part_ids[p["id"]] = p
	var deformers := {}
	for d: Dictionary in m.get("deformers", []):
		if deformers.has(d["id"]) or part_ids.has(d["id"]):
			out.append("deformer id %s collides" % d["id"])
		deformers[d["id"]] = d
	for d: Dictionary in m.get("deformers", []):
		_check_deformer(d, deformers, params, out)
	for p: Dictionary in m.get("parts", []):
		_check_part(p, deformers, part_ids, params, tex_count, out)
	var outputs := {}
	var inputs := {}
	for r: Dictionary in m.get("physics", []):
		for i: Dictionary in (r.get("inputs", []) as Array) + ([r["input"]] if r.has("input") else []):
			inputs[i["parameter"]] = true
	var rig_ids := {}
	for r: Dictionary in m.get("physics", []):
		if rig_ids.has(r["id"]):
			out.append("duplicate physics id %s" % r["id"])
		rig_ids[r["id"]] = true
		var o := String(r["output"]["parameter"])
		if not params.has(o) or outputs.has(o) or inputs.has(o):
			out.append("physics %s output %s is unknown, shared or fed back" % [r["id"], o])
		outputs[o] = true
		if float(r["mass"]) <= 0.0 or float(r["stiffness"]) <= 0.0 or float(r["damping"]) < 0.0:
			out.append("physics %s has bad constants" % r["id"])
		for i: Dictionary in r.get("inputs", []):
			if not params.has(i["parameter"]) or i["parameter"] == o:
				out.append("physics %s has a bad input" % r["id"])
	var ex_ids := {}
	for e: Dictionary in m.get("expressions", []):
		if ex_ids.has(e["id"]) or String(e.get("description", "")).strip_edges() == "" or (e["parameters"] as Array).is_empty():
			out.append("expression %s is repeated, has no description or no parameters" % e["id"])
		ex_ids[e["id"]] = true
		var seen := {}
		for p: Dictionary in e["parameters"]:
			if not params.has(p["parameter"]) or seen.has(p["parameter"]):
				out.append("expression %s has an unknown or repeated parameter" % e["id"])
			seen[p["parameter"]] = true
	for kind in ["motions", "loops"]:
		for group: String in m.get(kind, {}):
			if group == "" or (kind == "motions" and group == "Idle") or (m[kind][group] as Array).is_empty():
				out.append("%s group \"%s\" is not allowed" % [kind, group])
			for c: Dictionary in m[kind][group]:
				_check_clip(c, params, kind == "loops", out)
	return out


static func _check_clip(c: Dictionary, params: Dictionary, loop: bool, out: PackedStringArray) -> void:
	var dur := float(c.get("duration", 0.0))
	if dur <= 0.0 or String(c.get("description", "")).strip_edges() == "" or (c["curves"] as Array).is_empty():
		out.append("a clip has no length, description or curves")
	for f in ["fadeIn", "fadeOut"]:
		if c.has(f) and (float(c[f]) < 0.0 or float(c[f]) > dur):
			out.append("a clip's %s is outside 0..duration" % f)
	var seen := {}
	for cv: Dictionary in c["curves"]:
		if not params.has(cv["parameter"]) or seen.has(cv["parameter"]) or (loop and PROCEDURAL.has(cv["parameter"])):
			out.append("a clip curve uses an unknown, repeated or procedural parameter (%s)" % cv["parameter"])
		seen[cv["parameter"]] = true
		var last := -1.0
		for k: Array in cv["keys"]:
			if float(k[0]) < 0.0 or float(k[0]) > dur or float(k[0]) <= last:
				out.append("a clip key time is outside 0..duration or not ascending")
			last = float(k[0])


static func _check_grid(g: Dictionary, out: PackedStringArray, id: String) -> void:
	var cols := int(g["cols"])
	var rows := int(g["rows"])
	var pts: Array = g["points"]
	if cols < 1 or rows < 1 or pts.size() != 2 * (cols + 1) * (rows + 1):
		out.append("deformer %s: grid size is wrong" % id)
		return
	for c in range(1, cols + 1):
		if float(pts[2 * c]) <= float(pts[2 * (c - 1)]):
			out.append("deformer %s: grid columns must increase in x" % id)
	for r in range(1, rows + 1):
		if float(pts[2 * r * (cols + 1) + 1]) >= float(pts[2 * (r - 1) * (cols + 1) + 1]):
			out.append("deformer %s: grid rows must decrease in y" % id)
	for r in rows + 1:
		for c in cols + 1:
			var k := 2 * (r * (cols + 1) + c)
			if absf(float(pts[k]) - float(pts[2 * c])) > 0.000001 or absf(float(pts[k + 1]) - float(pts[2 * r * (cols + 1) + 1])) > 0.000001:
				out.append("deformer %s: the resting grid is not regular" % id)
				return


static func _check_forms(w: Dictionary, params: Dictionary, expected: int, label: String, out: PackedStringArray) -> void:
	if w.has("keyforms2d"):
		var px := String(w["parameter"])
		var py := String(w["parameterY"])
		if px == py or not params.has(px) or not params.has(py):
			out.append("%s: two-slider shape uses bad sliders" % label)
			return
		for axis in [["valuesX", px], ["valuesY", py]]:
			var v: Array = w[axis[0]]
			if v.size() < 2:
				out.append("%s: %s needs at least 2 values" % [label, axis[0]])
			for i in v.size():
				if float(v[i]) < params[axis[1]][0] - 0.000001 or float(v[i]) > params[axis[1]][1] + 0.000001 or (i > 0 and float(v[i]) <= float(v[i - 1])):
					out.append("%s: %s is outside the slider or not ascending" % [label, axis[0]])
					break
		if (w["keyforms2d"] as Array).size() != (w["valuesX"] as Array).size() * (w["valuesY"] as Array).size():
			out.append("%s: wrong number of keyforms" % label)
		for k: Dictionary in w["keyforms2d"]:
			if (k["offsets"] as Array).size() != expected:
				out.append("%s: a keyform has the wrong number of offsets" % label)
				break
		return
	var pid := String(w["parameter"])
	if not params.has(pid) or (w["keyforms"] as Array).is_empty():
		out.append("%s: unknown slider or no keyforms" % label)
		return
	var last := -INF
	for k: Dictionary in w["keyforms"]:
		var v := float(k["value"])
		if v < params[pid][0] - 0.000001 or v > params[pid][1] + 0.000001 or v < last:
			out.append("%s: a keyform is outside the slider or not ascending" % label)
		last = v
		if (k["offsets"] as Array).size() != expected:
			out.append("%s: a keyform has the wrong number of offsets" % label)


static func _check_deformer(d: Dictionary, deformers: Dictionary, params: Dictionary, out: PackedStringArray) -> void:
	var id := String(d["id"])
	var parent := String(d.get("parent", ""))
	if parent != "":
		if parent == id or not deformers.has(parent):
			out.append("deformer %s has a bad parent" % id)
		else:
			var cur := parent
			var guard := 0
			while cur != "" and guard < 1000:
				if cur == id:
					out.append("deformers contain a cycle at %s" % id)
					break
				cur = String(deformers[cur].get("parent", ""))
				guard += 1
	var kind := String(d.get("kind", "matrix"))
	if kind == "warp":
		_check_grid(d["grid"], out, id)
		if d.has("warps") and d.has("warp2d"):
			out.append("deformer %s has both warps and warp2d" % id)
		var seen := {}
		var count := 2 * (int(d["grid"]["cols"]) + 1) * (int(d["grid"]["rows"]) + 1)
		for w: Dictionary in d.get("warps", []):
			if seen.has(w["parameter"]):
				out.append("deformer %s drives %s twice" % [id, w["parameter"]])
			seen[w["parameter"]] = true
			_check_forms(w, params, count, "deformer " + id, out)
		if d.has("warp2d"):
			_check_forms(d["warp2d"], params, count, "deformer " + id, out)
		if parent != "" and deformers.has(parent) and String(deformers[parent].get("kind", "matrix")) == "warp":
			out.append("warp deformer %s hangs from a warp deformer" % id)
	else:
		if parent != "" and deformers.has(parent) and String(deformers[parent].get("kind", "matrix")) == "warp":
			var g: Dictionary = deformers[parent]["grid"]
			var pts: Array = g["points"]
			var cols := int(g["cols"])
			var rows := int(g["rows"])
			var x0 := float(pts[0])
			var x1 := float(pts[2 * cols])
			var y0 := float(pts[1])
			var y1 := float(pts[2 * rows * (cols + 1) + 1])
			var px := float(d["pivot"]["x"])
			var py := float(d["pivot"]["y"])
			if px < x0 - 0.000001 or px > x1 + 0.000001 or py > y0 + 0.000001 or py < y1 - 0.000001:
				out.append("deformer %s: its pivot lies outside the lattice it hangs from" % id)
		for b: Dictionary in d.get("bindings", []):
			if not params.has(b["parameter"]) or not ["translateX", "translateY", "rotate", "scaleX", "scaleY"].has(b["channel"]):
				out.append("deformer %s has a bad binding" % id)


static func _check_part(p: Dictionary, deformers: Dictionary, part_ids: Dictionary, params: Dictionary, tex_count: int, out: PackedStringArray) -> void:
	var id := String(p["id"])
	var t: Dictionary = p["transform"]
	if float(t.get("opacity", 1.0)) < 0.0 or float(t.get("opacity", 1.0)) > 1.0:
		out.append("part %s: opacity must be 0..1" % id)
	for c in p["color"]:
		if float(c) < 0.0 or float(c) > 1.0:
			out.append("part %s: colour must be 0..1" % id)
	if p.has("texture"):
		var ti := int(p["texture"]["index"])
		if ti < 0 or ti >= tex_count:
			out.append("part %s: picture %d does not exist" % [id, ti])
	for b: Dictionary in p.get("bindings", []):
		if not params.has(b["parameter"]) or not ["translateX", "translateY", "rotate", "scaleX", "scaleY", "opacity"].has(b["channel"]):
			out.append("part %s has a bad binding" % id)
	if p.has("deformer"):
		if not deformers.has(p["deformer"]):
			out.append("part %s hangs from an unknown deformer" % id)
		elif String(deformers[p["deformer"]].get("kind", "matrix")) == "warp" and not p.has("mesh"):
			out.append("part %s hangs from a warp deformer and needs a mesh" % id)
	if p.has("mesh"):
		var v: Array = p["mesh"]["vertices"]
		var count := v.size() / 2
		if v.size() % 2 != 0 or count < 3 or count > MAX_VERTICES:
			out.append("part %s: mesh needs 3 to %d vertices" % [id, MAX_VERTICES])
			return
		if (p["mesh"]["uvs"] as Array).size() != v.size():
			out.append("part %s: uvs and vertices differ in length" % id)
		for u in p["mesh"]["uvs"]:
			if float(u) < 0.0 or float(u) > 1.0:
				out.append("part %s: a uv is outside 0..1" % id)
				break
		var tris: Array = p["mesh"]["indices"]
		if tris.is_empty() or tris.size() % 3 != 0:
			out.append("part %s: indices must be a positive multiple of 3" % id)
		for ix in tris:
			if int(ix) < 0 or int(ix) >= count:
				out.append("part %s: an index is out of range" % id)
				break
		for w: Dictionary in p.get("warps", []):
			_check_forms(w, params, v.size(), "part " + id, out)
		for w: Dictionary in p.get("warps2d", []):
			_check_forms(w, params, v.size(), "part " + id, out)
	if p.has("occlusion"):
		var oc: Dictionary = p["occlusion"]
		if p.has("clip"):
			out.append("part %s: it is both clipped and occluded" % id)
		if not params.has(oc.get("parameter", "")):
			out.append("part %s: occlusion uses an unknown parameter" % id)
		var seen_by := {}
		for oid in oc.get("by", []):
			if oid == id or seen_by.has(oid) or not part_ids.has(oid) or not (part_ids[oid] as Dictionary).has("mesh") or (part_ids[oid] as Dictionary).has("clip") or (part_ids[oid] as Dictionary).has("occlusion"):
				out.append("part %s: occluder %s is not allowed" % [id, oid])
			seen_by[oid] = true
		if (oc.get("by", []) as Array).is_empty():
			out.append("part %s: occlusion.by is empty" % id)
		var last_v := -INF
		for st: Dictionary in oc.get("stops", []):
			if float(st["value"]) <= last_v or float(st["amount"]) < 0.0 or float(st["amount"]) > 1.0:
				out.append("part %s: occlusion stops must ascend and have amounts 0..1" % id)
				break
			last_v = float(st["value"])
		if (oc.get("stops", []) as Array).is_empty():
			out.append("part %s: occlusion has no stops" % id)
	if p.has("clip"):
		var seen := {}
		var masks: Array = p["clip"]["masks"]
		if masks.is_empty():
			out.append("part %s: clip.masks is empty" % id)
		for mid in masks:
			if mid == id or seen.has(mid) or not part_ids.has(mid) or not (part_ids[mid] as Dictionary).has("mesh") or (part_ids[mid] as Dictionary).has("clip"):
				out.append("part %s: mask %s is not allowed" % [id, mid])
			seen[mid] = true
