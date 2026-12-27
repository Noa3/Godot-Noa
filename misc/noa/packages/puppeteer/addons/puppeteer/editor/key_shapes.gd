@tool
class_name PuppeteerKeyShapes
extends RefCounted
## Reading and changing the key shapes ("bindings") of a figure document. Pure functions on the document's dictionaries,
## no window and no undo here: [PuppeteerDocument] wraps them into undoable steps.
##
## A binding has one or two parameters. With one, `keys` is a sorted list of parameter values and `values` has one value per
## key. With two, `keys` is two sorted lists and `values` runs over the first list, and for each of its keys over the second
## (index = i * keys_y.size() + j). A value is a number (rotate, opacity, draw_order), a pair [x, y] (translate, scale) or a
## flat list of pairs (offsets). Between keys the value is blended linearly, outside the keys it stays at the end value.
##
## Editor code: it is not part of an exported game.

const SAME_KEY := 0.0001 # two parameter values closer than this (in units of the range) are the same key


static func find_binding(doc: Dictionary, node_id: String, property: String, params: Array) -> Dictionary:
	for b: Dictionary in doc.get("bindings", []):
		if b["node"] == node_id and b["property"] == property and _same_params(b["params"], params):
			return b
	return {}


static func find_bindings_of(doc: Dictionary, node_id: String) -> Array:
	var out := []
	for b: Dictionary in doc.get("bindings", []):
		if b["node"] == node_id:
			out.append(b)
	return out


static func _same_params(a: Array, b: Array) -> bool:
	if a.size() != b.size():
		return false
	for i in a.size():
		if String(a[i]) != String(b[i]):
			return false
	return true


## The properties a key shape can drive on a node of this type.
static func properties_of(node_type: String) -> PackedStringArray:
	match node_type:
		"part": return PackedStringArray(["translate", "rotate", "scale", "opacity"])
		"warp", "curve": return PackedStringArray(["offsets"])
		"mesh": return PackedStringArray(["offsets", "opacity", "draw_order", "occlusion"])
	return PackedStringArray()


## What the node does for a binding that has no effect (all of them add up or multiply on top of the node's own value).
static func rest_value(property: String, node: Dictionary) -> Variant:
	match property:
		"translate": return [0.0, 0.0]
		"scale": return [1.0, 1.0]
		"rotate", "draw_order": return 0.0
		"opacity", "occlusion": return 1.0
		"offsets":
			var count := 0
			if node["type"] == "mesh":
				count = (node.get("vertices", []) as Array).size()
			elif node["type"] == "warp":
				count = 2 * (int(node["cols"]) + 1) * (int(node["rows"]) + 1)
			elif node["type"] == "curve":
				count = 2 * int(node["count"])
			var zeros := []
			zeros.resize(count)
			zeros.fill(0.0)
			return zeros
	return 0.0


static func _mix(a: Variant, b: Variant, t: float) -> Variant:
	if a is Array:
		var out := []
		out.resize((a as Array).size())
		for i in out.size():
			out[i] = lerpf(float(a[i]), float(b[i]), t)
		return out
	return lerpf(float(a), float(b), t)


static func _copy(v: Variant) -> Variant:
	return (v as Array).duplicate() if v is Array else v


## Position of x among sorted keys: Vector2(index of the lower key, weight of the upper one).
static func _segment(keys: Array, x: float) -> Vector2:
	var n := keys.size()
	if n <= 1 or x <= float(keys[0]):
		return Vector2(0.0, 0.0)
	if x >= float(keys[n - 1]):
		return Vector2(n - 1, 0.0)
	for i in n - 1:
		if x <= float(keys[i + 1]):
			return Vector2(i, (x - float(keys[i])) / maxf(0.00001, float(keys[i + 1]) - float(keys[i])))
	return Vector2(n - 1, 0.0)


## The value of a binding when its parameters are at [param at] (one number per parameter).
static func evaluate(b: Dictionary, at: Array) -> Variant:
	var values: Array = b["values"]
	var keys: Array = b["keys"]
	if (b["params"] as Array).size() == 1:
		var seg := _segment(keys, float(at[0]))
		var i := int(seg.x)
		return _copy(values[i]) if seg.y <= 0.0 else _mix(values[i], values[i + 1], seg.y)
	var kx: Array = keys[0]
	var ky: Array = keys[1]
	var sx := _segment(kx, float(at[0]))
	var sy := _segment(ky, float(at[1]))
	var ny := ky.size()
	var ix := int(sx.x)
	var iy := int(sy.x)
	var a: Variant = values[ix * ny + iy]
	var bb: Variant = _copy(a) if sy.y <= 0.0 else _mix(a, values[ix * ny + iy + 1], sy.y)
	if sx.y <= 0.0:
		return bb
	var c: Variant = values[(ix + 1) * ny + iy]
	var d: Variant = _copy(c) if sy.y <= 0.0 else _mix(c, values[(ix + 1) * ny + iy + 1], sy.y)
	return _mix(bb, d, sx.y)


static func _find_key(keys: Array, x: float, tolerance: float) -> int:
	for i in keys.size():
		if absf(float(keys[i]) - x) <= tolerance:
			return i
	return -1


static func _tolerance(doc: Dictionary, param_id: String) -> float:
	for p: Dictionary in doc.get("parameters", []):
		if p["id"] == param_id:
			return maxf(0.000001, (float(p["max"]) - float(p["min"])) * SAME_KEY)
	return 0.000001


static func _default_of(doc: Dictionary, param_id: String) -> float:
	for p: Dictionary in doc.get("parameters", []):
		if p["id"] == param_id:
			return float(p["default"])
	return 0.0


## Makes sure the binding exists and has a key at [param at] on every axis, without changing what the figure looks like at
## any parameter value (a new key gets the value the binding already has there; a new binding starts as "no effect").
## Returns the binding, or {} if the node, parameters or property do not fit.
static func ensure_key(doc: Dictionary, node_id: String, property: String, params: Array, at: Array) -> Dictionary:
	var node := {}
	for n: Dictionary in doc.get("nodes", []):
		if n["id"] == node_id:
			node = n
	if node.is_empty() or not properties_of(node["type"]).has(property) or params.is_empty() or params.size() > 2 or at.size() != params.size():
		return {}
	if params.size() == 2 and String(params[0]) == String(params[1]):
		return {}
	var b := find_binding(doc, node_id, property, params)
	if b.is_empty():
		var keys: Array = []
		var rest := rest_value(property, node)
		for i in params.size():
			var d := _default_of(doc, String(params[i]))
			var axis := [d]
			if absf(float(at[i]) - d) > _tolerance(doc, String(params[i])):
				axis.append(float(at[i]))
				axis.sort()
			keys.append(axis)
		var cells := 1
		for axis: Array in keys:
			cells *= axis.size()
		var values := []
		for i in cells:
			values.append(_copy(rest))
		b = {"node": node_id, "property": property, "params": params.duplicate(), "keys": keys[0] if params.size() == 1 else keys, "values": values}
		if not doc.has("bindings"):
			doc["bindings"] = []
		(doc["bindings"] as Array).append(b)
		return b
	# Existing binding: insert missing keys, resampling so the shape stays the same everywhere.
	var axes: Array = [b["keys"]] if params.size() == 1 else b["keys"]
	var new_axes: Array = []
	var changed := false
	for i in params.size():
		var axis: Array = (axes[i] as Array).duplicate()
		if _find_key(axis, float(at[i]), _tolerance(doc, String(params[i]))) < 0:
			axis.append(float(at[i]))
			axis.sort()
			changed = true
		new_axes.append(axis)
	if changed:
		var old := b.duplicate(true)
		var new_values := []
		if params.size() == 1:
			for x in new_axes[0]:
				new_values.append(evaluate(old, [x]))
		else:
			for x in new_axes[0]:
				for y in new_axes[1]:
					new_values.append(evaluate(old, [x, y]))
		b["keys"] = new_axes[0] if params.size() == 1 else new_axes
		b["values"] = new_values
	return b


## The index into `values` of the key at [param at] (every axis needs a key there), or -1.
static func value_index(doc: Dictionary, b: Dictionary, at: Array) -> int:
	var params: Array = b["params"]
	var axes: Array = [b["keys"]] if params.size() == 1 else b["keys"]
	var idx: Array = []
	for i in params.size():
		var k := _find_key(axes[i], float(at[i]), _tolerance(doc, String(params[i])))
		if k < 0:
			return -1
		idx.append(k)
	return idx[0] if params.size() == 1 else (idx[0] * (axes[1] as Array).size() + idx[1])


## Sets the value of the key at [param at] (creating the key first). Returns false if that did not work.
static func set_value(doc: Dictionary, node_id: String, property: String, params: Array, at: Array, value: Variant) -> bool:
	var b := ensure_key(doc, node_id, property, params, at)
	if b.is_empty():
		return false
	var i := value_index(doc, b, at)
	if i < 0:
		return false
	(b["values"] as Array)[i] = _copy(value)
	return true


## Adds [param deltas] to the offsets of the vertices (or control points) [param indices] at the key at [param at].
static func add_offsets(doc: Dictionary, node_id: String, params: Array, at: Array, indices: PackedInt32Array, deltas: PackedVector2Array) -> bool:
	var b := ensure_key(doc, node_id, "offsets", params, at)
	if b.is_empty():
		return false
	var i := value_index(doc, b, at)
	if i < 0:
		return false
	var offsets: Array = (b["values"] as Array)[i]
	for k in indices.size():
		var j := indices[k] * 2
		if j + 1 >= offsets.size():
			return false
		offsets[j] = float(offsets[j]) + deltas[k].x
		offsets[j + 1] = float(offsets[j + 1]) + deltas[k].y
	return true


## Removes the key at [param at_value] on one axis (and every value that belongs to it). The last key of an axis stays.
static func remove_key(doc: Dictionary, node_id: String, property: String, params: Array, axis: int, at_value: float) -> bool:
	var b := find_binding(doc, node_id, property, params)
	if b.is_empty():
		return false
	var axes: Array = [b["keys"]] if params.size() == 1 else b["keys"]
	if axis < 0 or axis >= axes.size() or (axes[axis] as Array).size() <= 1:
		return false
	var k := _find_key(axes[axis], at_value, _tolerance(doc, String(params[axis])))
	if k < 0:
		return false
	var values: Array = b["values"]
	var kept := []
	if params.size() == 1:
		for i in values.size():
			if i != k:
				kept.append(values[i])
	else:
		var nx: int = (axes[0] as Array).size()
		var ny: int = (axes[1] as Array).size()
		for i in nx:
			for j in ny:
				if (axis == 0 and i == k) or (axis == 1 and j == k):
					continue
				kept.append(values[i * ny + j])
	(axes[axis] as Array).remove_at(k)
	b["values"] = kept
	return true


static func remove_binding(doc: Dictionary, node_id: String, property: String, params: Array) -> bool:
	var list: Array = doc.get("bindings", [])
	for i in list.size():
		var b: Dictionary = list[i]
		if b["node"] == node_id and b["property"] == property and _same_params(b["params"], params):
			list.remove_at(i)
			return true
	return false
