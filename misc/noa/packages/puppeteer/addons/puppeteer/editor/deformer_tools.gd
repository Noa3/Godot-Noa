@tool
class_name PuppeteerDeformers
extends RefCounted
## Pure functions on a figure document (the dictionary of FORMAT.md) that put nodes under a new group, lattice or curve, and take
## them out again. [PuppeteerDocument] wraps each in one undoable step; presets use them too. Nothing here needs a window.
##
## The new node takes the place of the nodes it wraps: it gets their parent, and they get it as parent, so what is drawn
## does not change until key shapes move the new node.

const MARGIN := 0.06


## A node id that no node and no parameter uses yet, starting from [param base].
static func unique_id(doc: Dictionary, base: String) -> String:
	var taken := {}
	for n: Dictionary in doc["nodes"]:
		taken[String(n["id"])] = true
	var id := base
	var i := 2
	while taken.has(id):
		id = "%s_%d" % [base, i]
		i += 1
	return id


static func _find(doc: Dictionary, id: String) -> Dictionary:
	for n: Dictionary in doc["nodes"]:
		if n["id"] == id:
			return n
	return {}


## The parent all of [param ids] share, or null (not a String) if they do not share one or one does not exist.
static func common_parent(doc: Dictionary, ids: Array) -> Variant:
	var parent: Variant = null
	for id: String in ids:
		var n := _find(doc, id)
		if n.is_empty():
			return null
		var p := String(n.get("parent", ""))
		if parent != null and parent != p:
			return null
		parent = p
	return parent


static func part_matrix(n: Dictionary) -> Transform2D:
	var o := _vec(n.get("origin", [0, 0]))
	var xf := Transform2D(deg_to_rad(float(n.get("rotate", 0.0))), _vec(n.get("scale", [1, 1])), 0.0, Vector2.ZERO)
	xf.origin = o + _vec(n.get("translate", [0, 0])) - xf.basis_xform(o)
	return xf


static func _vec(a: Variant) -> Vector2:
	return Vector2(float(a[0]), float(a[1]))


## The box around [param ids] in the space of their parent (rest pose: parts' own transforms count, key shapes do not).
## Returns an empty rectangle if there is nothing to measure.
static func bounds_of(doc: Dictionary, ids: Array) -> Rect2:
	var box := Rect2()
	var first := true
	for id: String in ids:
		var n := _find(doc, id)
		if n.is_empty():
			continue
		for p in points_of(doc, n, Transform2D(), 0):
			if first:
				box = Rect2(p, Vector2.ZERO)
				first = false
			else:
				box = box.expand(p)
	return box


## The matrix that carries the space of node [param id]'s children to the figure (its own part matrix and those above it, at rest).
static func world_matrix(doc: Dictionary, id: String) -> Transform2D:
	var xf := Transform2D()
	var cur := id
	var guard := 0
	while cur != "" and guard < 64:
		var n := _find(doc, cur)
		if n.is_empty():
			break
		if String(n["type"]) == "part":
			xf = part_matrix(n) * xf
		cur = String(n.get("parent", ""))
		guard += 1
	return xf


## The points of node [param n] (all vertices below it for a part) carried by [param xf].
static func points_of(doc: Dictionary, n: Dictionary, xf: Transform2D, depth: int) -> PackedVector2Array:
	var out := PackedVector2Array()
	if depth > 64:
		return out
	match String(n["type"]):
		"mesh":
			var v: Array = n.get("vertices", [])
			for i in range(0, v.size() - 1, 2):
				out.append(xf * Vector2(float(v[i]), float(v[i + 1])))
		"warp":
			var r: Array = n["rect"]
			for c in [Vector2(r[0], r[1]), Vector2(float(r[0]) + float(r[2]), r[1]), Vector2(r[0], float(r[1]) + float(r[3])), Vector2(float(r[0]) + float(r[2]), float(r[1]) + float(r[3]))]:
				out.append(xf * c)
		"curve":
			out.append(xf * _vec(n["from"]))
			out.append(xf * _vec(n["to"]))
		"part":
			var inner := xf * part_matrix(n)
			for c: Dictionary in doc["nodes"]:
				if String(c.get("parent", "")) == String(n["id"]):
					out.append_array(points_of(doc, c, inner, depth + 1))
	return out


## Reparents the nodes [param ids] under [param node] and puts it into the node list in front of the first of them.
static func _adopt(doc: Dictionary, ids: Array, node: Dictionary, parent: String) -> void:
	var nodes: Array = doc["nodes"]
	var at := nodes.size()
	for i in nodes.size():
		if ids.has(nodes[i]["id"]):
			at = mini(at, i)
	node["parent"] = parent
	nodes.insert(at, node)
	for n: Dictionary in nodes:
		if ids.has(n["id"]):
			n["parent"] = node["id"]


static func _usable(doc: Dictionary, ids: Array) -> bool:
	if ids.is_empty() or common_parent(doc, ids) == null:
		return false
	for id: String in ids:
		var n := _find(doc, id)
		if not n.is_empty() and not points_of(doc, n, Transform2D(), 0).is_empty():
			return true
	return false


## A group (type part) around [param ids] that moves, turns and scales about [param origin] (in the parent's space).
## Returns its id, or "" if the nodes do not share a parent.
static func group(doc: Dictionary, ids: Array, base_id: String, display_name: String, origin: Vector2) -> String:
	if ids.is_empty() or common_parent(doc, ids) == null:
		return ""
	var id := unique_id(doc, base_id)
	_adopt(doc, ids, {"id": id, "type": "part", "name": display_name, "origin": [origin.x, origin.y]}, String(common_parent(doc, ids)))
	return id


## Fans [param ids] out about [param pivot] (a figure position) on the slider [param param]: every layer gets its own group that turns
## about the pivot, [param deg_min] degrees at the slider's minimum and [param deg_max] at its maximum (0 at its default). Layer number
## i (counted from 0 in the order of [param ids]) turns by (1 + i * [param spread]) times that, so with a spread of 0.15 the second layer
## turns 15 % more than the first, the third 30 % more: feathers of a wing or the ribs of a fan open one after the other. A missing
## slider is made (-1 to 1, default 0). Returns the ids of the groups, or [] if nothing was done (an id is not a layer, the layers have
## no parent group they can be grouped in, the slider has no range).
static func add_fan(doc: Dictionary, ids: Array, pivot: Vector2, param: String, deg_min: float, deg_max: float, spread := 0.0, display_name := "Fan") -> Array:
	if ids.is_empty() or param.is_empty():
		return []
	for id: String in ids:
		if _find(doc, id).is_empty():
			return []
	var def := {}
	for p: Dictionary in doc.get("parameters", []):
		if String(p["id"]) == param:
			def = p
	if def.is_empty():
		def = {"id": param, "name": param, "group": "Fan", "min": -1.0, "max": 1.0, "default": 0.0}
		(doc["parameters"] as Array).append(def)
	var lo := float(def["min"])
	var hi := float(def["max"])
	var mid := float(def["default"])
	if hi <= lo:
		return []
	var out := []
	for i in ids.size():
		var id := String(ids[i])
		var parent := String(_find(doc, id).get("parent", ""))
		var origin := world_matrix(doc, parent).affine_inverse() * pivot
		var g := group(doc, [id], "fan", "%s %d" % [display_name, i + 1], origin)
		if g == "":
			return []
		var f := 1.0 + float(i) * spread
		var keys := [lo, hi] if mid <= lo or mid >= hi else [lo, mid, hi]
		for k: float in keys:
			PuppeteerKeyShapes.ensure_key(doc, g, "rotate", [param], [k])
		PuppeteerKeyShapes.set_value(doc, g, "rotate", [param], [lo], deg_min * f if lo != mid else 0.0)
		PuppeteerKeyShapes.set_value(doc, g, "rotate", [param], [hi], deg_max * f if hi != mid else 0.0)
		out.append(g)
	return out


## A lattice of [param cols] x [param rows] cells around [param ids]. Returns its id, or "" if that is not possible.
static func add_lattice(doc: Dictionary, ids: Array, cols: int, rows: int, base_id := "lattice") -> String:
	if cols < 1 or rows < 1 or cols > 32 or rows > 32 or not _usable(doc, ids):
		return ""
	var box := bounds_of(doc, ids)
	box = box.grow_individual(box.size.x * MARGIN, box.size.y * MARGIN, box.size.x * MARGIN, box.size.y * MARGIN)
	if box.size.x <= 0.0 or box.size.y <= 0.0:
		box = box.grow(1.0)
	var id := unique_id(doc, base_id)
	_adopt(doc, ids, {"id": id, "type": "warp", "name": "Lattice", "rect": [box.position.x, box.position.y, box.size.x, box.size.y], "cols": cols, "rows": rows}, String(common_parent(doc, ids)))
	return id


## A curve with [param count] control points through the middle of [param ids], along the box's width or (vertical) height.
static func add_curve(doc: Dictionary, ids: Array, count: int, vertical := false, base_id := "curve") -> String:
	if count < 3 or count > 32 or not _usable(doc, ids):
		return ""
	var box := bounds_of(doc, ids)
	var from := Vector2(box.get_center().x, box.position.y) if vertical else Vector2(box.position.x, box.get_center().y)
	var to := Vector2(box.get_center().x, box.end.y) if vertical else Vector2(box.end.x, box.get_center().y)
	if from.distance_to(to) <= 0.0001:
		return ""
	var id := unique_id(doc, base_id)
	_adopt(doc, ids, {"id": id, "type": "curve", "name": "Curve", "from": [from.x, from.y], "to": [to.x, to.y], "count": count}, String(common_parent(doc, ids)))
	return id


## Takes a lattice, curve or group out: its children move to its parent (nothing is drawn differently at rest) and key shapes
## on it are removed. Returns false for an unknown node or a mesh.
static func remove_deformer(doc: Dictionary, id: String) -> bool:
	var node := _find(doc, id)
	if node.is_empty() or String(node["type"]) == "mesh":
		return false
	var parent := String(node.get("parent", ""))
	for n: Dictionary in doc["nodes"]:
		if String(n.get("parent", "")) == id:
			n["parent"] = parent
	var nodes: Array = doc["nodes"]
	for i in nodes.size():
		if nodes[i]["id"] == id:
			nodes.remove_at(i)
			break
	var bindings: Array = doc.get("bindings", [])
	for i in range(bindings.size() - 1, -1, -1):
		if bindings[i]["node"] == id:
			bindings.remove_at(i)
	# a chain that bent this curve loses the bend (and goes if it has no outputs either)
	var chains: Array = doc.get("chains", [])
	for i in range(chains.size() - 1, -1, -1):
		if String(chains[i].get("bend", "")) == id:
			chains[i].erase("bend")
			if (chains[i].get("outputs", []) as Array).is_empty():
				chains.remove_at(i)
	return true
