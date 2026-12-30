@tool
class_name PuppeteerIkiImport
extends RefCounted
## Turns an ".iki" model (the open character format of the Iki project, MIT, https://github.com/zeikar/iki) into a Puppeteer
## document. Only data is read: the file is JSON, pictures are data: URIs that are decoded as PNG, JPEG or WebP, nothing in it is
## ever executed or loaded as a resource. Format version 1 only; other versions are refused with a message.
##
## Coordinates: Iki has +y up and the canvas center as origin, Puppeteer has +y down and the same origin, so y and rotation
## change sign. Every Iki part becomes a mesh whose vertices already include the part's own position, rotation and size; a part
## that has transform key shapes gets a wrapper part (rotating about the part's center). Matrix deformers become parts, warp
## deformers become warps, occlusion (a part hidden where others cover it) becomes "occluded_by" plus a key shape on "occlusion", parameters, expressions, motions and loops carry over.
##
## Chain physics become rods hanging under gravity (approximate, see [method _read_chain]).
##
## What does not carry over is listed in the report ("skipped" and "approximated"), never dropped silently:
## a matrix deformer hanging from a warp (it rides the warp
## rigidly in Iki), several scale key shapes on one channel (summed in Iki, multiplied here), spring physics details (the spring constants are converted to frequency and damping, the inputs are normalized a
## little differently) and spring inputs in "lag" mode.
##
## Editor code: it is not part of an exported game.

const MAX_FILE_BYTES := 128 * 1024 * 1024
const MAX_PARTS := 5000
const MAX_TEXTURES := 64
const MAX_IMAGE_SIDE := 8192
const MAX_TOTAL_PIXELS := 100 * 1024 * 1024
const MAX_VERTICES_PER_MESH := 200000

var _report := {"ok": false, "error": "", "parts": 0, "deformers": 0, "skipped": [], "approximated": [], "warnings": []}
var _iki := {}
var _doc := {}
var _images: Array[Image] = []
var _white_texture := -1
var _used_ids := {}
var _param_info := {} # id -> {min, max, default}
var _deformer_node := {} # iki deformer id -> our node id
var _deformer_kind := {} # iki deformer id -> "matrix" | "warp"
var _deformer_by_id := {}
var _texture_ok := []
var _part_ids := {}
var _mesh_ids := {} # figure node ids of the parts that became meshes
var _pending_occlusion: Array = []
var _approx_seen := {}
var _lag_inputs := 0


## Reads a file. Returns {ok, error, document, images, report}.
static func import_file(path: String) -> Dictionary:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return _failure("Cannot open %s." % path)
	if f.get_length() > MAX_FILE_BYTES:
		return _failure("The file is larger than %d MB; it is not read." % (MAX_FILE_BYTES / (1024 * 1024)))
	var text := f.get_as_text()
	f.close()
	var json := JSON.new()
	if json.parse(text) != OK or not (json.data is Dictionary):
		return _failure("The file is not valid JSON (line %d: %s)." % [json.get_error_line(), json.get_error_message()])
	return import_model(json.data, path.get_file().get_basename())


static func _failure(message: String) -> Dictionary:
	var rep := {"ok": false, "error": message, "parts": 0, "deformers": 0, "skipped": [], "approximated": [], "warnings": []}
	return {"ok": false, "error": message, "document": {}, "images": [] as Array[Image], "report": rep}


## Converts a parsed model. [param base_name] names the figure when the model has no name.
static func import_model(iki: Dictionary, base_name := "figure") -> Dictionary:
	var c := PuppeteerIkiImport.new()
	return c._run(iki, base_name)


# ---------------------------------------------------------------------------------------------------------------

func _run(iki: Dictionary, base_name: String) -> Dictionary:
	_iki = iki
	if not iki.has("version") or int(iki["version"]) != 1:
		return _fail("This .iki file has format version %s; this importer reads version 1." % str(iki.get("version", "?")))
	if not (iki.get("canvas") is Dictionary) or not (iki.get("parts") is Array) or not (iki.get("parameters") is Array):
		return _fail("The file is missing its canvas, parameters or parts.")
	if (iki["parts"] as Array).size() > MAX_PARTS:
		return _fail("The model has more than %d parts; it is not read." % MAX_PARTS)
	var name := String(iki.get("name", base_name)).strip_edges()
	_doc = {"format": PuppeteerFigureData.FORMAT_NAME, "version": PuppeteerFigureData.FORMAT_VERSION, "backend": "puppeteer",
			"name": name if name != "" else base_name, "imported_from": {"format": "iki", "version": 1, "generator": iki.get("generator", {}),
					"canvas": [float(iki["canvas"].get("width", 0)), float(iki["canvas"].get("height", 0))]},
			"parameters": [], "nodes": [], "bindings": [], "expressions": [], "motions": [], "physics": [], "standard": {}}
	if not _read_parameters():
		return _result()
	if not _read_textures():
		return _result()
	_read_deformers()
	_read_parts()
	_read_physics()
	_read_animations()
	_set_standard()
	var names: Array = []
	for i in _images.size():
		names.append("%s_atlas%s.png" % [String(_doc["name"]).validate_filename(), "" if i == 0 else "_%d" % (i + 1)])
	_doc["textures"] = names
	var problems := PuppeteerFigureData.validate(_doc)
	if not problems.is_empty():
		return _fail("The converted figure is not valid: %s" % problems[0])
	_report["ok"] = true
	return _result()


func _fail(message: String) -> Dictionary:
	_report["error"] = message
	return _result()


func _result() -> Dictionary:
	return {"ok": _report["ok"], "error": _report["error"], "document": _doc if _report["ok"] else {}, "images": _images if _report["ok"] else ([] as Array[Image]), "report": _report}


func _skip(what: String) -> void:
	(_report["skipped"] as Array).append(what)


func _approx(what: String) -> void:
	if not _approx_seen.has(what):
		_approx_seen[what] = true
		(_report["approximated"] as Array).append(what)


func _unique(base: String) -> String:
	var id := base
	var n := 2
	while _used_ids.has(id):
		id = "%s_%d" % [base, n]
		n += 1
	_used_ids[id] = true
	return id


static func _flip(v: Vector2) -> Vector2:
	return Vector2(v.x, -v.y)


# ---------------------------------------------------------------------------------------------------------------
# Parameters and pictures

func _read_parameters() -> bool:
	for p: Variant in _iki["parameters"]:
		if not (p is Dictionary) or not p.has("id"):
			_fail("A parameter has no id.")
			return false
		var id := String(p["id"])
		if _param_info.has(id):
			_fail("The parameter id \"%s\" is used twice." % id)
			return false
		var lo := float(p.get("min", 0.0))
		var hi := float(p.get("max", 1.0))
		if hi <= lo:
			_fail("The parameter \"%s\" has an empty range." % id)
			return false
		var d := clampf(float(p.get("default", lo)), lo, hi)
		_param_info[id] = {"min": lo, "max": hi, "default": d}
		(_doc["parameters"] as Array).append({"id": id, "name": String(p.get("name", id)), "group": _group_of(id), "min": lo, "max": hi, "default": d})
	return true


static func _group_of(id: String) -> String:
	if id.contains("BodyAngle") or id.contains("Breath"):
		return "Body"
	if id.contains("Angle"):
		return "Head"
	if id.contains("EyeBall") or id.contains("Eye"):
		return "Eyes"
	if id.contains("Brow"):
		return "Brows"
	if id.contains("Mouth"):
		return "Mouth"
	if id.contains("Cheek"):
		return "Face"
	if id.contains("Hair"):
		return "Hair"
	if id.contains("Arm") or id.contains("Elbow"):
		return "Arms"
	return "Other"


func _read_textures() -> bool:
	var list: Array = _iki.get("textures", [])
	if list.size() > MAX_TEXTURES:
		_fail("The model has more than %d pictures; it is not read." % MAX_TEXTURES)
		return false
	var pixels := 0
	for i in list.size():
		var entry: Variant = list[i]
		var src := String(entry.get("source", "")) if entry is Dictionary else ""
		var img := _decode(src)
		if img == null:
			_texture_ok.append(false)
			_images.append(Image.create_empty(1, 1, false, Image.FORMAT_RGBA8))
			(_report["warnings"] as Array).append("Picture %d could not be read (only embedded PNG, JPEG and WebP pictures are supported); parts that use it are left out." % i)
			continue
		pixels += img.get_width() * img.get_height()
		if img.get_width() > MAX_IMAGE_SIDE or img.get_height() > MAX_IMAGE_SIDE or pixels > MAX_TOTAL_PIXELS:
			_fail("The pictures are larger than allowed (%d px a side, %d million pixels in all)." % [MAX_IMAGE_SIDE, MAX_TOTAL_PIXELS / 1000000])
			return false
		img.convert(Image.FORMAT_RGBA8)
		_texture_ok.append(true)
		_images.append(img)
	return true


static func _decode(source: String) -> Image:
	if not source.begins_with("data:image/"):
		return null
	var comma := source.find(",")
	if comma < 0 or not source.substr(0, comma).ends_with(";base64"):
		return null
	var mime := source.substr(11, source.find(";") - 11).to_lower()
	var bytes := Marshalls.base64_to_raw(source.substr(comma + 1))
	if bytes.is_empty():
		return null
	var img := Image.new()
	var err := ERR_FILE_UNRECOGNIZED
	match mime:
		"png": err = img.load_png_from_buffer(bytes)
		"jpeg", "jpg": err = img.load_jpg_from_buffer(bytes)
		"webp": err = img.load_webp_from_buffer(bytes)
	if err != OK or img.is_empty():
		return null
	return img


func _white() -> int:
	if _white_texture < 0:
		var img := Image.create(2, 2, false, Image.FORMAT_RGBA8)
		img.fill(Color.WHITE)
		_images.append(img)
		_texture_ok.append(true)
		_white_texture = _images.size() - 1
	return _white_texture


# ---------------------------------------------------------------------------------------------------------------
# Bindings

func _node(id: String) -> Dictionary:
	for n: Dictionary in _doc["nodes"]:
		if n["id"] == id:
			return n
	return {}


func _add_binding(node: String, property: String, params: Array, keys: Variant, values: Array) -> void:
	(_doc["bindings"] as Array).append({"node": node, "property": property, "params": params, "keys": keys, "values": values})


## A key shape that mapped a parameter linearly from `from` (at the minimum) to `to` (at the maximum). [param base] is the value
## the node has without the key shape.
func _linear_binding(node: String, channel: String, binding: Dictionary, base: Dictionary, what: String) -> void:
	var pid := String(binding.get("parameter", ""))
	if not _param_info.has(pid):
		_skip("%s: a key shape uses the unknown parameter \"%s\"." % [what, pid])
		return
	var info: Dictionary = _param_info[pid]
	var from := float(binding.get("from", 0.0))
	var to := float(binding.get("to", 0.0))
	var keys := [info["min"], info["max"]]
	match channel:
		"translateX": _add_binding(node, "translate", [pid], keys, [[from, 0.0], [to, 0.0]])
		"translateY": _add_binding(node, "translate", [pid], keys, [[0.0, -from], [0.0, -to]])
		"rotate": _add_binding(node, "rotate", [pid], keys, [-from, -to])
		"opacity": _add_binding(node, "opacity", [pid], keys, [from, to])
		"scaleX", "scaleY":
			var b := float(base.get("scaleX" if channel == "scaleX" else "scaleY", 1.0))
			if absf(b) < 0.0001:
				_skip("%s: a scale key shape on a part whose own scale is 0." % what)
				return
			var v0 := (b + from) / b
			var v1 := (b + to) / b
			if channel == "scaleX":
				_add_binding(node, "scale", [pid], keys, [[v0, 1.0], [v1, 1.0]])
			else:
				_add_binding(node, "scale", [pid], keys, [[1.0, v0], [1.0, v1]])
		_:
			_skip("%s: unknown key shape channel \"%s\"." % [what, channel])


## Offsets of Iki (flat dx, dy, ...) as a flat list for Puppeteer; [param basis] turns them into figure units (a part's offsets
## live in its ±0.5 square, a warp's in the figure's units).
static func _offsets(flat: Array, basis: Transform2D) -> Array:
	var out := []
	out.resize(flat.size())
	var i := 0
	while i + 1 < flat.size():
		var d := basis.basis_xform(Vector2(float(flat[i]), float(flat[i + 1])))
		out[i] = d.x
		out[i + 1] = -d.y
		i += 2
	return out


## [param keyforms] of a 1D warp ({parameter, keyforms: [{value, offsets}]}) as a binding on [param node].
func _binding_1d(node: String, warp: Dictionary, basis: Transform2D, expected: int, what: String) -> void:
	var pid := String(warp.get("parameter", ""))
	if not _param_info.has(pid):
		_skip("%s: a shape uses the unknown parameter \"%s\"." % [what, pid])
		return
	var keys := []
	var values := []
	for k: Dictionary in warp.get("keyforms", []):
		var off: Array = k.get("offsets", [])
		if off.size() != expected:
			_skip("%s: a keyform has %d numbers, %d were expected." % [what, off.size(), expected])
			return
		keys.append(float(k.get("value", 0.0)))
		values.append(_offsets(off, basis))
	if keys.is_empty():
		return
	_add_binding(node, "offsets", [pid], keys, values)


func _binding_2d(node: String, warp: Dictionary, basis: Transform2D, expected: int, what: String) -> void:
	var px := String(warp.get("parameter", ""))
	var py := String(warp.get("parameterY", ""))
	if not _param_info.has(px) or not _param_info.has(py):
		_skip("%s: a two-parameter shape uses an unknown parameter." % what)
		return
	var vx: Array = warp.get("valuesX", [])
	var vy: Array = warp.get("valuesY", [])
	var forms: Array = warp.get("keyforms2d", [])
	if forms.size() != vx.size() * vy.size() or vx.size() < 2 or vy.size() < 2:
		_skip("%s: a two-parameter shape has the wrong number of keyforms." % what)
		return
	var values := []
	for i in vx.size():
		for j in vy.size():
			var off: Array = forms[j * vx.size() + i].get("offsets", [])
			if off.size() != expected:
				_skip("%s: a keyform has %d numbers, %d were expected." % [what, off.size(), expected])
				return
			values.append(_offsets(off, basis))
	_add_binding(node, "offsets", [px, py], [vx.duplicate(), vy.duplicate()], values)


# ---------------------------------------------------------------------------------------------------------------
# Deformers

func _read_deformers() -> void:
	var list: Array = _iki.get("deformers", [])
	for d: Variant in list:
		if d is Dictionary and d.has("id"):
			_deformer_by_id[String(d["id"])] = d
	for d: Dictionary in list:
		var kind := String(d.get("kind", "matrix"))
		var node_id := _unique("deformer_" + String(d["id"]))
		_deformer_node[String(d["id"])] = node_id
		_deformer_kind[String(d["id"])] = kind
	for d: Dictionary in list:
		var id := String(d["id"])
		var node_id: String = _deformer_node[id]
		var parent_id := String(d.get("parent", ""))
		var parent_node: String = _deformer_node.get(parent_id, "")
		if parent_id != "" and parent_node == "":
			_skip("Deformer \"%s\": its parent \"%s\" does not exist; it is moved to the top." % [id, parent_id])
		if _deformer_kind[id] == "warp":
			_add_warp(d, node_id, parent_node)
		else:
			_add_matrix(d, node_id, parent_node)
		_report["deformers"] += 1


func _add_matrix(d: Dictionary, node_id: String, parent_node: String) -> void:
	var t: Dictionary = d.get("transform", {})
	var pivot: Dictionary = d.get("pivot", {"x": 0, "y": 0})
	var parent_id := String(d.get("parent", ""))
	if parent_id != "" and _deformer_kind.get(parent_id, "") == "warp":
		_approx("A matrix deformer hangs from a warp (rigid in Iki, deformed with the warp here): %s." % String(d["id"]))
	(_doc["nodes"] as Array).append({"id": node_id, "type": "part", "name": String(d["id"]), "parent": parent_node,
			"origin": [float(pivot.get("x", 0.0)), -float(pivot.get("y", 0.0))],
			"translate": [float(t.get("x", 0.0)), -float(t.get("y", 0.0))], "rotate": -float(t.get("rotation", 0.0)),
			"scale": [float(t.get("scaleX", 1.0)), float(t.get("scaleY", 1.0))]})
	for b: Dictionary in d.get("bindings", []):
		_linear_binding(node_id, String(b.get("channel", "")), b, t, "Deformer \"%s\"" % String(d["id"]))


func _add_warp(d: Dictionary, node_id: String, parent_node: String) -> void:
	var grid: Dictionary = d.get("grid", {})
	var cols := int(grid.get("cols", 0))
	var rows := int(grid.get("rows", 0))
	var pts: Array = grid.get("points", [])
	var what := "Warp deformer \"%s\"" % String(d["id"])
	if cols < 1 or rows < 1 or pts.size() != 2 * (cols + 1) * (rows + 1):
		_skip("%s: its grid is not valid; it is left out and its parts are drawn undeformed." % what)
		_deformer_node[String(d["id"])] = parent_node
		_deformer_kind[String(d["id"])] = "matrix"
		return
	var x0 := float(pts[0])
	var y0 := float(pts[1])
	var x1 := float(pts[2 * cols])
	var y1 := float(pts[2 * rows * (cols + 1) + 1])
	var rest := []
	rest.resize(pts.size())
	for i in range(0, pts.size(), 2):
		rest[i] = float(pts[i])
		rest[i + 1] = -float(pts[i + 1])
	var warp := {"id": node_id, "type": "warp", "name": String(d["id"]), "parent": parent_node,
			"rect": [x0, -y0, x1 - x0, -(y1 - y0)], "cols": cols, "rows": rows}
	if (warp["rect"][2] as float) <= 0.0 or (warp["rect"][3] as float) <= 0.0:
		_skip("%s: its grid is not an upright lattice; it is left out." % what)
		_deformer_node[String(d["id"])] = parent_node
		_deformer_kind[String(d["id"])] = "matrix"
		return
	# A lattice that is not a regular grid of the rectangle keeps its own rest points.
	var regular := true
	for j in rows + 1:
		for i in cols + 1:
			var k := 2 * (j * (cols + 1) + i)
			var ex := x0 + (x1 - x0) * i / cols
			var ey := y0 + (y1 - y0) * j / rows
			if absf(float(pts[k]) - ex) > 0.01 or absf(float(pts[k + 1]) - ey) > 0.01:
				regular = false
	if not regular:
		warp["points"] = rest
	(_doc["nodes"] as Array).append(warp)
	for w: Dictionary in d.get("warps", []):
		_binding_1d(node_id, w, Transform2D(), pts.size(), what)
	if d.has("warp2d"):
		_binding_2d(node_id, d["warp2d"], Transform2D(), pts.size(), what)


# ---------------------------------------------------------------------------------------------------------------
# Parts

func _read_parts() -> void:
	var order := 0
	for p: Variant in _iki["parts"]:
		if p is Dictionary and p.has("id"):
			_part_ids[String(p["id"])] = _unique(String(p["id"]))
	for p: Variant in _iki["parts"]:
		if not (p is Dictionary) or not p.has("id"):
			continue
		_add_part(p, order)
		order += 1
	for want: Dictionary in _pending_occlusion: # the occluders are known only when every part has been read
		var keyed := _read_occlusion(want["mesh"], want["occlusion"], want["what"])
		if not keyed.is_empty():
			_add_binding(String(want["mesh"]["id"]), "occlusion", [String(want["occlusion"]["parameter"])], keyed[0], keyed[1])


func _add_part(p: Dictionary, order: int) -> void:
	var id := String(p["id"])
	var node_id: String = _part_ids[id]
	var what := "Part \"%s\"" % id
	var tex_index := -1
	if p.has("texture"):
		tex_index = int(p["texture"].get("index", -1))
		if tex_index < 0 or tex_index >= _texture_ok.size() or not _texture_ok[tex_index]:
			_skip("%s: its picture is not available; the part is left out." % what)
			return
	var t: Dictionary = p.get("transform", {})
	var w := float(p.get("width", 1.0))
	var h := float(p.get("height", 1.0))
	var sx := float(t.get("scaleX", 1.0))
	var sy := float(t.get("scaleY", 1.0))
	var rot := float(t.get("rotation", 0.0))
	var center := Vector2(float(t.get("x", 0.0)), float(t.get("y", 0.0)))
	# The part's own matrix in Iki space (y up): T(center) R(rotation) S(size * scale).
	var own := Transform2D(deg_to_rad(rot), Vector2(w * sx, h * sy), 0.0, center)

	var local: Array = []
	var uvs: Array = []
	var indices: Array = []
	if p.has("mesh"):
		var m: Dictionary = p["mesh"]
		var verts: Array = m.get("vertices", [])
		var uv: Array = m.get("uvs", [])
		var tri: Array = m.get("indices", [])
		if verts.size() < 6 or verts.size() % 2 != 0 or uv.size() != verts.size() or tri.size() % 3 != 0 or tri.is_empty() or verts.size() / 2 > MAX_VERTICES_PER_MESH:
			_skip("%s: its mesh is not valid; the part is left out." % what)
			return
		local = verts
		uvs = uv
		indices = tri
	else:
		local = [-0.5, -0.5, 0.5, -0.5, -0.5, 0.5, 0.5, 0.5]
		indices = [0, 1, 2, 2, 1, 3]
		if tex_index >= 0:
			var r: Dictionary = p["texture"].get("uv", {"x": 0, "y": 0, "width": 1, "height": 1})
			for i in range(0, 8, 2):
				uvs.append(float(r.get("x", 0.0)) + (local[i] + 0.5) * float(r.get("width", 1.0)))
				uvs.append(float(r.get("y", 0.0)) + (0.5 - local[i + 1]) * float(r.get("height", 1.0)))
		else:
			uvs = [0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5]
	if tex_index < 0:
		tex_index = _white()
		uvs = []
		for i in range(local.size() / 2):
			uvs.append_array([0.5, 0.5])
	# A part with transform key shapes gets a wrapper that turns about the part's center, so the baked vertices keep only the
	# size and position; without them the turn is baked in too.
	var has_transform_bindings := false
	for b: Dictionary in p.get("bindings", []):
		if String(b.get("channel", "")) != "opacity":
			has_transform_bindings = true
	var own_baked := Transform2D(0.0 if has_transform_bindings else deg_to_rad(rot), Vector2(w * sx, h * sy), 0.0, center)
	var baked := []
	baked.resize(local.size())
	for i in range(0, local.size(), 2):
		var q := own_baked * Vector2(float(local[i]), float(local[i + 1]))
		baked[i] = q.x
		baked[i + 1] = -q.y
	var count := local.size() / 2
	for ix: Variant in indices:
		if int(ix) < 0 or int(ix) >= count:
			_skip("%s: a triangle uses a vertex that does not exist; the part is left out." % what)
			return

	# Parent: the deformer it hangs from, through a wrapper part if it has transform key shapes.
	var parent_node: String = _deformer_node.get(String(p.get("deformer", "")), "")
	if p.has("deformer") and parent_node == "" and not _deformer_node.has(String(p["deformer"])):
		_skip("%s: its deformer \"%s\" does not exist; it hangs from the top." % [what, String(p["deformer"])])
	var transform_bindings: Array = []
	var opacity_bindings: Array = []
	var scale_per_channel := {}
	for b: Dictionary in p.get("bindings", []):
		var channel := String(b.get("channel", ""))
		if channel == "opacity":
			opacity_bindings.append(b)
		else:
			transform_bindings.append(b)
			if channel == "scaleX" or channel == "scaleY":
				scale_per_channel[channel] = int(scale_per_channel.get(channel, 0)) + 1
	for channel: String in scale_per_channel:
		if scale_per_channel[channel] > 1:
			_approx("%s: several %s key shapes (summed in Iki, multiplied here)." % [what, channel])
	var mesh_parent := parent_node
	if not transform_bindings.is_empty():
		var wrapper := _unique(node_id + "_move")
		(_doc["nodes"] as Array).append({"id": wrapper, "type": "part", "name": id + " (move)", "parent": parent_node, "origin": [center.x, -center.y], "rotate": -rot})
		for b: Dictionary in transform_bindings:
			_linear_binding(wrapper, String(b.get("channel", "")), b, t, what)
		mesh_parent = wrapper

	var color: Array = p.get("color", [1, 1, 1, 1])
	var mesh := {"id": node_id, "type": "mesh", "name": id, "parent": mesh_parent, "vertices": baked, "uvs": uvs, "indices": indices,
			"texture": tex_index, "draw_order": float(p.get("order", order)), "opacity": float(t.get("opacity", 1.0)),
			"color": [float(color[0]), float(color[1]), float(color[2]), float(color[3])] if color.size() == 4 else [1, 1, 1, 1]}
	if p.has("clip") and p["clip"] is Dictionary:
		var masks := []
		for mid: Variant in p["clip"].get("masks", []):
			if _part_ids.has(String(mid)):
				masks.append(_part_ids[String(mid)])
			else:
				_skip("%s: its clipping mask \"%s\" does not exist." % [what, String(mid)])
		if not masks.is_empty():
			mesh["masks"] = masks
	(_doc["nodes"] as Array).append(mesh)
	_mesh_ids[node_id] = true
	if p.has("occlusion") and p["occlusion"] is Dictionary:
		_pending_occlusion.append({"mesh": mesh, "occlusion": p["occlusion"], "what": what})
	for b: Dictionary in opacity_bindings:
		_linear_binding(node_id, "opacity", b, t, what)
	# Offsets are in the part's own ±0.5 square: scale and turn them like the vertices (without the position).
	var basis := Transform2D(0.0 if has_transform_bindings else deg_to_rad(rot), Vector2(w * sx, h * sy), 0.0, Vector2.ZERO)
	if p.has("mesh"):
		for warp: Dictionary in p.get("warps", []):
			_binding_1d(node_id, warp, basis, local.size(), what)
		if p.has("warp2d"):
			_binding_2d(node_id, p["warp2d"], basis, local.size(), what)
		for warp2: Dictionary in p.get("warps2d", []):
			_binding_2d(node_id, warp2, basis, local.size(), what)
	elif p.has("warps") or p.has("warp2d") or p.has("warps2d"):
		_skip("%s: vertex shapes need a mesh; they are left out." % what)
	_report["parts"] += 1


## Occlusion: the part is hidden where the "by" parts cover it ("occluded_by"). One stop is a constant amount (the mesh's own
## "occlusion"); several stops become a key shape on the "occlusion" property of the mesh. Returns [keys, values] for the key
## shape, or an empty array when none is needed.
func _read_occlusion(mesh: Dictionary, occ: Dictionary, what: String) -> Array:
	var by := []
	var listed: Variant = occ.get("by", [])
	if not (listed is Array) or not (occ.get("stops", []) is Array):
		_skip("%s: occlusion is not in the expected form (\"by\" and \"stops\" are lists); it is left out." % what)
		return []
	for oid: Variant in listed:
		if _part_ids.has(String(oid)) and _mesh_ids.has(_part_ids[String(oid)]) and _part_ids[String(oid)] != mesh["id"]:
			by.append(_part_ids[String(oid)])
		else:
			_skip("%s: its occluder \"%s\" does not exist." % [what, String(oid)])
	if by.is_empty():
		return []
	if mesh.has("masks"):
		_skip("%s: it is clipped and occluded (Iki does not allow both); the occlusion is left out." % what)
		return []
	var stops: Array = occ.get("stops", [])
	if stops.is_empty():
		_skip("%s: occlusion without stops." % what)
		return []
	mesh["occluded_by"] = by
	var pid := String(occ.get("parameter", ""))
	if stops.size() == 1 or not _param_info.has(pid):
		if stops.size() > 1:
			_skip("%s: occlusion keyed on the unknown parameter \"%s\"; the first stop's amount is used." % [what, pid])
		mesh["occlusion"] = clampf(float(stops[0].get("amount", 1.0)), 0.0, 1.0)
		return []
	var keys := []
	var values := []
	for st: Dictionary in stops:
		keys.append(float(st.get("value", 0.0)))
		values.append(clampf(float(st.get("amount", 1.0)), 0.0, 1.0))
	return [keys, values]


# ---------------------------------------------------------------------------------------------------------------
# Physics, expressions, motions

func _read_physics() -> void:
	for ph: Dictionary in _iki.get("physics", []):
		var what := "Physics \"%s\"" % String(ph.get("id", "?"))
		var out: Dictionary = ph.get("output", {})
		var out_id := String(out.get("parameter", ""))
		if not _param_info.has(out_id):
			_skip("%s: its output parameter does not exist." % what)
			continue
		var inputs_src: Array = ph.get("inputs", [ph["input"]] if ph.has("input") else [])
		var inputs := []
		for i: Dictionary in inputs_src:
			if not _param_info.has(String(i.get("parameter", ""))):
				continue
			inputs.append({"param": String(i["parameter"]), "weight": float(i.get("weight", 1.0))})
			if String(i.get("mode", "follow")) == "lag":
				_lag_inputs += 1
		var mass := maxf(0.0001, float(ph.get("mass", 1.0)))
		var k := maxf(0.0001, float(ph.get("stiffness", 1.0)))
		var c := maxf(0.0, float(ph.get("damping", 0.0)))
		_approx("Spring physics were converted to frequency and damping; the motion can differ a little.")
		(_doc["physics"] as Array).append({"id": String(ph.get("id", "spring")), "frequency": sqrt(k / mass) / TAU, "damping_ratio": c / (2.0 * sqrt(k * mass)),
				"kick": 0.0, "inputs": inputs, "output": {"param": out_id, "scale": float(out.get("scale", 1.0))}})
	if _lag_inputs > 0:
		_approx("Spring inputs in \"lag\" mode (%d) are followed like the others." % _lag_inputs)
	for ch: Dictionary in _iki.get("physicsChains", []):
		_read_chain(ch)


## An Iki angular-pendulum chain becomes a [PuppeteerChain] entry: the segments, the output sliders (degrees, as in Iki) and, as inputs,
## the sliders that move the anchor matrix deformer (a rotation binding = tilt, a horizontal binding = a shift of the root). The two
## solvers are different (Iki: masses, spring constants and dampers per segment; here: rods hanging under gravity), so the swing is
## approximate: the stiffness of the first segment gives the frequency and the damping of the first segment the drag.
func _read_chain(ch: Dictionary) -> void:
	var what := "Chain physics \"%s\"" % String(ch.get("id", "?"))
	var segs: Array = ch.get("segments", [])
	if segs.is_empty() or segs.size() > 8:
		_skip("%s: it has %d segments (1 to 8 are supported)." % [what, segs.size()])
		return
	var outputs := []
	for i in segs.size():
		var o: Dictionary = (segs[i] as Dictionary).get("output", {})
		if _param_info.has(String(o.get("parameter", ""))):
			outputs.append({"segment": i, "param": String(o["parameter"]), "scale": 45.0 * float(o.get("scale", 1.0))})
	if outputs.is_empty():
		_skip("%s: none of its output parameters exist." % what)
		return
	var inputs := []
	var anchor := String(ch.get("anchorDeformer", ""))
	var seen := {}
	while anchor != "" and _deformer_by_id.has(anchor) and not seen.has(anchor):
		seen[anchor] = true
		var d: Dictionary = _deformer_by_id[anchor]
		for b: Dictionary in d.get("bindings", []):
			if not _param_info.has(String(b.get("parameter", ""))):
				continue
			var span := (float(b.get("to", 0.0)) - float(b.get("from", 0.0))) * 0.5
			match String(b.get("channel", "")):
				"rotate": # counter-clockwise in Iki, clockwise here
					inputs.append({"param": String(b["parameter"]), "weight": -span / 20.0, "kind": "angle"})
				"translateX":
					inputs.append({"param": String(b["parameter"]), "weight": span / 20.0, "kind": "x"})
		anchor = String(d.get("parent", ""))
	if inputs.is_empty():
		_skip("%s: nothing moves its anchor, so it would hang still." % what)
		return
	var first: Dictionary = segs[0]
	var mass := maxf(0.0001, float(first.get("mass", 1.0)))
	var k := maxf(0.0001, float(first.get("stiffness", 1.0)))
	var c := maxf(0.0, float(first.get("damping", 0.0)))
	var length := 300.0 * float(segs.size())
	var entry := {"id": String(ch.get("id", "chain")), "segments": segs.size(), "length": length, "drag": clampf(c / (2.0 * sqrt(k * mass)) / 1.5, 0.0, 1.0),
			"inputs": inputs, "outputs": outputs, "reach": 20.0}
	if k > 0.001:
		entry["frequency"] = clampf(sqrt(k / mass) / TAU, 0.2, 6.0)
	else:
		entry["stiffness"] = "low"
	_approx("Chain physics \"%s\" were converted to rods that hang under gravity; the swing differs from Iki's, and the direction of the output is not checked against Iki." % String(ch.get("id", "?")))
	if not _doc.has("chains"):
		_doc["chains"] = []
	(_doc["chains"] as Array).append(entry)


func _read_animations() -> void:
	for e: Dictionary in _iki.get("expressions", []):
		var entries := []
		for p: Dictionary in e.get("parameters", []):
			if _param_info.has(String(p.get("parameter", ""))):
				entries.append({"param": String(p["parameter"]), "blend": String(p.get("blend", "add")), "value": float(p.get("value", 0.0))})
		(_doc["expressions"] as Array).append({"id": String(e.get("id", "expression")), "fade": float(e.get("fadeIn", 0.4)), "description": String(e.get("description", "")), "entries": entries})
	_read_clips(_iki.get("motions", {}), false)
	_read_clips(_iki.get("loops", {}), true)


func _read_clips(groups: Variant, loop: bool) -> void:
	if not (groups is Dictionary):
		return
	for group: String in groups:
		var clips: Array = groups[group]
		for n in clips.size():
			var c: Dictionary = clips[n]
			var curves := []
			for cv: Dictionary in c.get("curves", []):
				if not _param_info.has(String(cv.get("parameter", ""))):
					continue
				curves.append({"param": String(cv["parameter"]), "interp": String(cv.get("interpolation", "smooth")), "keys": cv.get("keys", [])})
			var id := group if n == 0 else "%s_%d" % [group, n + 1]
			(_doc["motions"] as Array).append({"id": id, "loop": loop, "duration": float(c.get("duration", 1.0)), "fade_in": float(c.get("fadeIn", 0.2)),
					"fade_out": float(c.get("fadeOut", 0.2)), "description": String(c.get("description", "")), "curves": curves})


func _set_standard() -> void:
	var map := {
		"eye_open_left": "ParamEyeLOpen", "eye_open_right": "ParamEyeROpen", "look_x": "ParamEyeBallX", "look_y": "ParamEyeBallY",
		"mouth_open": "ParamMouthOpenY", "mouth_smile": "ParamMouthForm", "mouth_width": "ParamMouthWidth", "mouth_x": "ParamMouthX", "mouth_corner": "ParamMouthCorner", "breath": "ParamBreath",
		"angle_x": "ParamAngleX", "angle_y": "ParamAngleY", "angle_z": "ParamAngleZ",
	}
	for key: String in map:
		if _param_info.has(map[key]):
			_doc["standard"][key] = map[key]


## A short text of what an import did and did not carry over, for a window.
static func describe(report: Dictionary) -> String:
	if not report.get("ok", false):
		return "Could not import: %s" % report.get("error", "unknown error")
	var lines := PackedStringArray()
	lines.append("Imported %d parts and %d deformers." % [report["parts"], report["deformers"]])
	for key in ["skipped", "approximated"]:
		var items: Array = report[key]
		if not items.is_empty():
			lines.append("%s (%d):" % ["Not carried over" if key == "skipped" else "Carried over approximately", items.size()])
			for i in mini(items.size(), 12):
				lines.append("  " + String(items[i]))
			if items.size() > 12:
				lines.append("  ... and %d more" % (items.size() - 12))
	for w in report["warnings"]:
		lines.append("Warning: %s" % w)
	return "\n".join(lines)
