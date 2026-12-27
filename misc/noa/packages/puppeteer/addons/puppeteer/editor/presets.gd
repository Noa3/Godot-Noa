@tool
class_name PuppeteerPresets
extends RefCounted
## Starting rigs made from layers that have role names ("Face", "Eye L", "iris_R", "brow_l", "Mouth", "lip_lower", "Nose", "Hair front",
## "hair_back", "hair_side_L", "Body", ...). A preset adds the sliders with the usual ids (ParamAngleX, ParamEyeLOpen, ...), groups
## or lattices around the right layers, and key shapes. The values are own choices written for 2D anime style figures; they are
## a starting point to look at and then change with the key shape tools, not a finished rig. The way the Iki project describes
## its auto-rig (head units, depth of the nose, how far the eyes slide) was the model for the proportions, see the package license.
##
## All functions work on a figure document (a Dictionary) and are called from [PuppeteerDocument.apply_presets] as one undoable step.
## They assume layers lie in the same space (at the top, or in groups without their own transform): positions are measured at rest.

const KINDS := ["head_tilt", "head_turn", "head_nod", "blink", "eye_look", "mouth_open", "breath", "hair_sway"]
const _ROLES_OF_HEAD := ["face", "eye_l", "eye_r", "eye", "lid_l", "lid_r", "lid", "iris", "brow", "nose", "mouth", "mouth_inner", "lip_upper", "lip_lower", "blush", "hair_front", "hair_side", "hair_back"]

const TITLES := {
	"head_tilt": "Head tilt (ParamAngleZ)", "head_turn": "Head turn (ParamAngleX)", "head_nod": "Head nod (ParamAngleY)",
	"blink": "Blink (ParamEyeLOpen, ParamEyeROpen)", "eye_look": "Eyes look around (ParamEyeBallX/Y)",
	"mouth_open": "Mouth opens (ParamMouthOpenY)", "breath": "Breathing (ParamBreath)", "hair_sway": "Hair sways (ParamHairSway, follows the head)",
}


# ---------------------------------------------------------------------------------------------------------------
# Roles

static func _tokens(text: String) -> PackedStringArray:
	var spaced := ""
	for i in text.length():
		var ch := text[i]
		if i > 0 and ch != ch.to_lower() and text[i - 1] == text[i - 1].to_lower() and text[i - 1] != "_" and text[i - 1] != " ":
			spaced += "_"
		spaced += ch
	var out := PackedStringArray()
	for t in spaced.to_lower().replace("-", "_").replace(" ", "_").replace(".", "_").split("_", false):
		out.append(t)
	return out


## The role of a node from its name ("" if it has none). Sides are the figure's own: "l" and "left" are one side, "r" and "right" the other.
static func role_of(node: Dictionary) -> String:
	if String(node["type"]) != "mesh" or bool(node.get("hidden", false)) or bool(node.get("mask_only", false)):
		return ""
	var t := _tokens(String(node.get("name", node["id"])))
	var has := func(words: Array) -> bool:
		for w: String in words:
			if t.has(w):
				return true
		return false
	var side := "l" if has.call(["l", "left"]) else ("r" if has.call(["r", "right"]) else "")
	if has.call(["hair"]):
		if has.call(["front", "bangs", "fringe"]):
			return "hair_front"
		if has.call(["back"]):
			return "hair_back"
		if has.call(["side", "lock", "locks", "sidelock"]) or side != "":
			return "hair_side_" + side if side != "" else "hair_side"
		return ""
	if has.call(["iris", "pupil", "eyeball"]):
		return "iris"
	if has.call(["closed", "shut"]) and has.call(["eye", "eyes", "lid", "lids", "eyelid", "lash", "lashes", "eyelash"]):
		return "lid_" + side if side != "" else "lid"
	if has.call(["lash", "lashes", "eyelash", "eyelid", "lid"]) or (has.call(["eye", "eyes"]) and not has.call(["brow", "eyebrow"])):
		return "eye_" + side if side != "" else "eye"
	if has.call(["brow", "eyebrow", "brows"]):
		return "brow"
	if has.call(["lip", "lips"]):
		if has.call(["upper", "top"]):
			return "lip_upper"
		return "lip_lower" if has.call(["lower", "bottom", "under"]) else "mouth"
	if has.call(["mouth", "teeth", "tongue"]):
		return "mouth_inner" if has.call(["inner", "open", "inside", "teeth", "tongue"]) else "mouth"
	if has.call(["nose"]):
		return "nose"
	if has.call(["blush", "cheek", "cheeks"]):
		return "blush"
	if has.call(["face", "head"]):
		return "face"
	if has.call(["body", "torso", "chest", "arm", "arms", "hand", "hands"]):
		return "body"
	return ""


## {role: [node ids]} for the whole document.
static func find_roles(doc: Dictionary) -> Dictionary:
	var roles := {}
	for n: Dictionary in doc["nodes"]:
		var r := role_of(n)
		if r != "":
			if not roles.has(r):
				roles[r] = []
			(roles[r] as Array).append(String(n["id"]))
	return roles


## The nodes with any of the roles in [param wanted] (each once). "eye" and "hair_side" also take their left and right kinds.
static func _ids(roles: Dictionary, wanted: Array) -> Array:
	var out := []
	var seen := {}
	for r: String in wanted:
		var keys := [r]
		if r == "hair_side" or r == "eye" or r == "lid":
			for k: String in roles:
				if k.begins_with(r + "_"):
					keys.append(k)
		for k: String in keys:
			for id: String in roles.get(k, []):
				if not seen.has(id):
					seen[id] = true
					out.append(id)
	return out


# ---------------------------------------------------------------------------------------------------------------
# Building blocks

static func _find(doc: Dictionary, id: String) -> Dictionary:
	for n: Dictionary in doc["nodes"]:
		if n["id"] == id:
			return n
	return {}


## The box around [param ids] in the figure (rest pose).
static func _box(doc: Dictionary, ids: Array) -> Rect2:
	var box := Rect2()
	var first := true
	for id: String in ids:
		var n := _find(doc, id)
		if n.is_empty():
			continue
		for p in PuppeteerDeformers.points_of(doc, n, PuppeteerDeformers.world_matrix(doc, String(n.get("parent", ""))), 0):
			if first:
				box = Rect2(p, Vector2.ZERO)
				first = false
			else:
				box = box.expand(p)
	return box


static func _ensure_param(doc: Dictionary, id: String, display: String, group: String, lo: float, hi: float, def: float, repeat := false) -> void:
	for p: Dictionary in doc["parameters"]:
		if p["id"] == id:
			return
	var p := {"id": id, "name": display, "group": group, "min": lo, "max": hi, "default": def}
	if repeat:
		p["repeat"] = true
	(doc["parameters"] as Array).append(p)


static func _has_param(doc: Dictionary, id: String) -> bool:
	for p: Dictionary in doc["parameters"]:
		if p["id"] == id:
			return true
	return false


static func _bind(doc: Dictionary, node: String, property: String, params: Array, keys: Variant, values: Array) -> void:
	if not doc.has("bindings"):
		doc["bindings"] = []
	(doc["bindings"] as Array).append({"node": node, "property": property, "params": params, "keys": keys, "values": values})


## Groups [param ids] by parent (a group needs one) and puts a group node about [param origin_fig] (a figure position) around
## each. Returns the new ids. Every group is marked "preset": [param kind].
static func _groups(doc: Dictionary, ids: Array, kind: String, display: String, origin_fig: Vector2) -> Array:
	var by_parent := {}
	for id: String in ids:
		var parent := String(_find(doc, id).get("parent", ""))
		if not by_parent.has(parent):
			by_parent[parent] = []
		(by_parent[parent] as Array).append(id)
	var out := []
	for parent: String in by_parent:
		var origin := PuppeteerDeformers.world_matrix(doc, parent).affine_inverse() * origin_fig
		var g := PuppeteerDeformers.group(doc, by_parent[parent], "preset_" + kind, display, origin)
		if g != "":
			_find(doc, g)["preset"] = kind
			out.append(g)
	return out


static func _deformers(doc: Dictionary, ids: Array, kind: String, make: Callable) -> Array:
	var by_parent := {}
	for id: String in ids:
		var parent := String(_find(doc, id).get("parent", ""))
		if not by_parent.has(parent):
			by_parent[parent] = []
		(by_parent[parent] as Array).append(id)
	var out := []
	for parent: String in by_parent:
		var d: String = make.call(by_parent[parent])
		if d != "":
			_find(doc, d)["preset"] = kind
			out.append(d)
	return out


# ---------------------------------------------------------------------------------------------------------------
# The presets

## Adds the presets named in [param kinds] (see [constant KINDS]; empty = all). Returns {applied, skipped: [{kind, reason}], parameters}.
## A preset whose slider already exists is skipped: it has been applied (or the figure has its own).
static func apply(doc: Dictionary, kinds: Array = []) -> Dictionary:
	var report := {"applied": [], "skipped": [], "parameters": [], "roles": {}}
	var wanted: Array = KINDS if kinds.is_empty() else kinds
	var roles := find_roles(doc)
	for r: String in roles:
		report["roles"][r] = (roles[r] as Array).size()
	var head := _box(doc, _ids(roles, _ROLES_OF_HEAD.filter(func(r: String) -> bool: return not r.begins_with("hair"))))
	var before := _param_ids(doc)
	for kind: String in KINDS: # a fixed order: the tilt wraps everything, so it comes first
		if not wanted.has(kind):
			continue
		var why := _apply_one(doc, kind, roles, head)
		if why == "":
			(report["applied"] as Array).append(kind)
		else:
			(report["skipped"] as Array).append({"kind": kind, "reason": why})
	for id: String in _param_ids(doc):
		if not before.has(id):
			(report["parameters"] as Array).append(id)
	_fill_standard(doc)
	return report


static func _param_ids(doc: Dictionary) -> Array:
	var out := []
	for p: Dictionary in doc["parameters"]:
		out.append(String(p["id"]))
	return out


static func _apply_one(doc: Dictionary, kind: String, roles: Dictionary, head: Rect2) -> String:
	match kind:
		"head_tilt":
			if _has_param(doc, "ParamAngleZ"):
				return "ParamAngleZ already exists."
			var ids := _ids(roles, _ROLES_OF_HEAD)
			if ids.is_empty() or head.size.y <= 0.0:
				return "No layers named face, eyes, mouth or hair found."
			_ensure_param(doc, "ParamAngleZ", "Head tilt", "Head", -30.0, 30.0, 0.0)
			var chin := Vector2(head.get_center().x, head.end.y)
			var made := _groups(doc, ids, kind, "Head tilt", chin)
			if made.is_empty():
				return "The head layers do not share a parent group."
			for g: String in made:
				_bind(doc, g, "rotate", ["ParamAngleZ"], [-30.0, 30.0], [-14.0, 14.0])
			return ""
		"head_turn", "head_nod":
			return _head_slide(doc, kind, roles, head)
		"blink":
			return _blink(doc, roles)
		"eye_look":
			return _eye_look(doc, roles)
		"mouth_open":
			return _mouth_open(doc, roles, head)
		"breath":
			return _breath(doc, roles)
		"hair_sway":
			return _hair_sway(doc, roles)
	return "Unknown preset."


## The head turns (angle X) or nods (angle Y): features slide over the face, the nose most, hair in front a little, hair at the back
## the other way, which gives some depth.
static func _head_slide(doc: Dictionary, kind: String, roles: Dictionary, head: Rect2) -> String:
	var turn := kind == "head_turn"
	var pid := "ParamAngleX" if turn else "ParamAngleY"
	if _has_param(doc, pid):
		return "%s already exists." % pid
	if head.size.y <= 0.0 or (not roles.has("face") and _ids(roles, ["eye"]).is_empty()):
		return "No layers named face or eyes found."
	# Distances are measured in heads of the FACE, not of everything that is drawn at the head (long hair would make the head twice as tall).
	var face_box := _box(doc, _ids(roles, ["face"]))
	var unit := face_box.size.y if face_box.size.y > 0.0 else head.size.y
	# role list, how far it slides at +30 degrees in head heights, and how much its width changes (turning only): features on the far side
	# of the face get narrower and the ones on the near side wider, the whole face is a little narrower.
	var table := [
		[["eye", "lid", "iris", "brow"], 0.075 if turn else 0.05, true],
		[["mouth", "mouth_inner", "lip_upper", "lip_lower"], 0.075 if turn else 0.05, false],
		[["nose"], 0.15 if turn else 0.08, false],
		[["blush"], 0.07 if turn else 0.045, true],
		[["face"], 0.02 if turn else 0.015, false],
		[["hair_front"], 0.05 if turn else 0.03, false],
		[["hair_side"], 0.07 if turn else 0.02, true],
		[["hair_back"], -0.04 if turn else -0.025, false],
	]
	_ensure_param(doc, pid, "Head turn" if turn else "Head nod", "Head", -30.0, 30.0, 0.0)
	var made := 0
	var middle := head.get_center().x if face_box.size.x <= 0.0 else face_box.get_center().x
	for row: Array in table:
		var ids := _ids(roles, row[0])
		if ids.is_empty():
			continue
		var slide: float = row[1] * unit
		var sets: Array = [ids]
		if turn and bool(row[2]):
			var left := []
			var right := []
			for id: String in ids:
				(left if _box(doc, [id]).get_center().x < middle else right).append(id)
			sets = []
			for part: Array in [left, right]:
				if not part.is_empty():
					sets.append(part)
		for set: Array in sets:
			var scale_low := 1.0
			var scale_high := 1.0
			if turn:
				# the far side of a turned head shrinks and the near side grows; one straight line over the slider
				# (Iki saves slider blends as straight lines, so no "narrower at both ends" shapes here)
				if sets.size() == 2:
					var on_right := _box(doc, set).get_center().x >= middle
					scale_low = 1.1 if on_right else 0.9
					scale_high = 0.9 if on_right else 1.1
				for g: String in _groups(doc, set, kind, "Head turn", head.get_center()):
					_bind(doc, g, "translate", [pid], [-30.0, 0.0, 30.0], [[-slide, 0.0], [0.0, 0.0], [slide, 0.0]])
					if not (is_equal_approx(scale_low, 1.0) and is_equal_approx(scale_high, 1.0)):
						_bind(doc, g, "scale", [pid], [-30.0, 0.0, 30.0], [[scale_low, 1.0], [1.0, 1.0], [scale_high, 1.0]])
					made += 1
			else:
				for g: String in _groups(doc, set, kind, "Head nod", head.get_center()):
					_bind(doc, g, "translate", [pid], [-30.0, 0.0, 30.0], [[0.0, slide], [0.0, 0.0], [0.0, -slide]])
					made += 1
	if made == 0:
		return "Nothing to move: the layers were not found."
	return ""


static func _blink(doc: Dictionary, roles: Dictionary) -> String:
	var done := 0
	for side in ["l", "r"]:
		var pid := "ParamEye%sOpen" % side.to_upper()
		if _has_param(doc, pid):
			continue
		var eye := _ids(roles, ["eye_" + side])
		if eye.is_empty():
			continue
		var irises := _iris_of_side(doc, roles, side, _box(doc, eye))
		var all := eye.duplicate()
		all.append_array(irises)
		var box := _box(doc, all)
		var eye_box := _box(doc, eye)
		# The iris is not squeezed with the white: it keeps its round shape and is clipped by the eye (a mask), so a half-closed
		# eye shows a round iris behind the lid. Only the lash line and the white move.
		_clip_to_eye(doc, irises, eye)
		var lids := _lids_of_side(doc, roles, side, eye_box)
		_ensure_param(doc, pid, "Eye %s open" % side.to_upper(), "Eyes", 0.0, 1.0, 1.0)
		if not lids.is_empty():
			# A drawn closed eye (a curved lash line): the open eye flattens while the closed one fades in at the end of the blink.
			for g: String in _groups(doc, eye, "blink", "Blink " + side.to_upper(), Vector2(box.get_center().x, box.position.y + box.size.y * 0.15)):
				_bind(doc, g, "scale", [pid], [0.0, 0.3, 1.0], [[1.0, 0.3], [1.0, 0.3], [1.0, 1.0]])
				_bind(doc, g, "opacity", [pid], [0.0, 0.3], [0.0, 1.0])
				done += 1
			for lid: String in lids:
				_bind(doc, lid, "opacity", [pid], [0.0, 0.3], [1.0, 0.0])
			for iris: String in irises:
				_bind(doc, iris, "opacity", [pid], [0.0, 0.3], [0.0, 1.0])
			continue
		# No drawn closed eye: a lattice bends the upper lash line down onto the lower lid as one curve that keeps its thickness; the white
		# and the iris below it are squeezed away to nothing.
		for iris: String in irises:
			_bind(doc, iris, "opacity", [pid], [0.0, 0.25], [0.0, 1.0])
		for d: String in _deformers(doc, eye, "blink", func(group: Array) -> String: return PuppeteerDeformers.add_lattice(doc, group, _BLINK_COLS, _BLINK_ROWS, "preset_blink_lattice")):
			var rect: Array = _find(doc, d)["rect"]
			var spacing: float = float(rect[3]) / float(_BLINK_ROWS)
			var band := spacing * 2.0 # the lash line moves rigidly; everything below it is squeezed away below it
			# Where the upper lash line is in every column of the lattice (the upper edge of the eye layers), so that the shut eye keeps its
			# thickness all along the line, also where the open eye's line curves down at its corners.
			var tops := _upper_edge(doc, eye, float(rect[0]), float(rect[2]), _BLINK_COLS)
			var smooth := tops.duplicate() # the line of the shut eye must not zigzag with the pixels of the open one
			for c in tops.size():
				smooth[c] = (float(tops[maxi(c - 1, 0)]) + 2.0 * float(tops[c]) + float(tops[mini(c + 1, tops.size() - 1)])) * 0.25
			tops = smooth
			var closed_mid: float = eye_box.position.y + eye_box.size.y * 0.5
			var sag := eye_box.size.y * 0.16 # the shut line curves down: its middle is lowest, its corners are higher
			var offsets := []
			for r in _BLINK_ROWS + 1:
				var from_y: float = float(rect[1]) + float(r) * spacing
				for c in _BLINK_COLS + 1:
					var u := 2.0 * float(c) / float(_BLINK_COLS) - 1.0
					var closed_c := closed_mid + sag * (1.0 - u * u) - band * 0.3
					var depth: float = from_y - float(tops[c])
					var to_y := closed_c + depth
					if depth > band:
						to_y = closed_c + band + (depth - band) * 0.03
					offsets.append_array([0.0, to_y - from_y])
			var zero := []
			zero.resize(offsets.size())
			zero.fill(0.0)
			_bind(doc, d, "offsets", [pid], [0.0, 1.0], [offsets, zero])
			done += 1
	return "" if done > 0 else "No layers named \"Eye L\" and \"Eye R\" (or eye_l, eye_r) found, or the sliders exist."


## Clips every iris in [param irises] to the eye layers [param eye] (the iris is only drawn where the eye is opaque). An iris that has
## masks or occlusion of its own is left as it is.
static func _clip_to_eye(doc: Dictionary, irises: Array, eye: Array) -> void:
	for iris: String in irises:
		var n := _find(doc, iris)
		if n.is_empty() or not (n.get("masks", []) as Array).is_empty() or not (n.get("occluded_by", []) as Array).is_empty():
			continue
		n["masks"] = eye.duplicate()


## The y of the upper edge of the layers [param ids] at [param cols] + 1 evenly spaced x positions from [param x0] over [param width]
## (figure coordinates): the highest point of any triangle edge there. A column the layers do not reach takes the value of the nearest
## column they reach.
static func _upper_edge(doc: Dictionary, ids: Array, x0: float, width: float, cols: int) -> Array:
	var out := []
	for c in cols + 1:
		out.append(INF)
	for id: String in ids:
		var n := _find(doc, id)
		if n.is_empty():
			continue
		var pts := PuppeteerDeformers.points_of(doc, n, PuppeteerDeformers.world_matrix(doc, String(n.get("parent", ""))), 0)
		var idx: Array = n.get("indices", [])
		for t in range(0, idx.size() - 2, 3):
			var tri := [pts[int(idx[t])], pts[int(idx[t + 1])], pts[int(idx[t + 2])]]
			for e in 3:
				var a: Vector2 = tri[e]
				var b: Vector2 = tri[(e + 1) % 3]
				for c in cols + 1:
					var x := x0 + width * float(c) / float(cols)
					if (a.x - x) * (b.x - x) <= 0.0 and not is_equal_approx(a.x, b.x):
						out[c] = minf(out[c], lerpf(a.y, b.y, (x - a.x) / (b.x - a.x)))
	for c in cols + 1:
		if out[c] == INF:
			var best := -1
			for k in cols + 1:
				if out[k] != INF and (best < 0 or absi(k - c) < absi(best - c)):
					best = k
			out[c] = out[best] if best >= 0 else x0
	return out


const _BLINK_COLS := 8
const _BLINK_ROWS := 14


## The closed-eye layers of one side: named for the side, or without one when their center lies within the eye's box.
static func _lids_of_side(doc: Dictionary, roles: Dictionary, side: String, eye_box: Rect2) -> Array:
	var out := []
	for id: String in roles.get("lid_" + side, []):
		out.append(id)
	for id: String in roles.get("lid", []):
		if eye_box.grow(eye_box.size.x * 0.2).has_point(_box(doc, [id]).get_center()):
			out.append(id)
	return out


## The irises on one side: the ones whose center lies within the eye's box (the name of an iris may have no side).
static func _iris_of_side(doc: Dictionary, roles: Dictionary, side: String, eye_box: Rect2) -> Array:
	var out := []
	for id: String in _ids(roles, ["iris"]):
		var n := _find(doc, id)
		var t := _tokens(String(n.get("name", id)))
		var named_side := "l" if (t.has("l") or t.has("left")) else ("r" if (t.has("r") or t.has("right")) else "")
		var c := _box(doc, [id]).get_center()
		if named_side == side or (named_side == "" and eye_box.grow(eye_box.size.x * 0.2).has_point(c)):
			out.append(id)
	return out


static func _eye_look(doc: Dictionary, roles: Dictionary) -> String:
	var irises := _ids(roles, ["iris"])
	if irises.is_empty():
		return "No layers named iris or pupil found."
	if _has_param(doc, "ParamEyeBallX"):
		return "ParamEyeBallX already exists."
	var one := _box(doc, [irises[0]])
	var dx := one.size.x * 0.30
	var dy := one.size.y * 0.20
	_ensure_param(doc, "ParamEyeBallX", "Look left/right", "Eyes", -1.0, 1.0, 0.0)
	_ensure_param(doc, "ParamEyeBallY", "Look up/down", "Eyes", -1.0, 1.0, 0.0)
	# One group per iris, about its own center: a group sitting inside an eye's blink lattice must have its origin inside that lattice.
	for iris: String in irises:
		for g: String in _groups(doc, [iris], "eye_look", "Eyes look", _box(doc, [iris]).get_center()):
			_bind(doc, g, "translate", ["ParamEyeBallX"], [-1.0, 1.0], [[-dx, 0.0], [dx, 0.0]])
			_bind(doc, g, "translate", ["ParamEyeBallY"], [-1.0, 1.0], [[0.0, dy], [0.0, -dy]])
	return ""


static func _mouth_open(doc: Dictionary, roles: Dictionary, head: Rect2) -> String:
	if _has_param(doc, "ParamMouthOpenY"):
		return "ParamMouthOpenY already exists."
	var lower := _ids(roles, ["lip_lower"])
	var inner := _ids(roles, ["mouth_inner"])
	var plain := _ids(roles, ["mouth"])
	if lower.is_empty() and inner.is_empty() and plain.is_empty():
		return "No layers named mouth or lip_lower found."
	_ensure_param(doc, "ParamMouthOpenY", "Mouth open", "Mouth", 0.0, 1.0, 0.0)
	var unit := maxf(head.size.y, 1.0)
	if not lower.is_empty():
		var box := _box(doc, lower)
		var drop := maxf(box.size.y * 0.9, unit * 0.04)
		for g: String in _groups(doc, lower, "mouth_open", "Lower lip", box.get_center()):
			_bind(doc, g, "translate", ["ParamMouthOpenY"], [0.0, 1.0], [[0.0, 0.0], [0.0, drop]])
	if not inner.is_empty():
		var box := _box(doc, inner)
		for g: String in _groups(doc, inner, "mouth_open", "Mouth inside", Vector2(box.get_center().x, box.position.y)):
			_bind(doc, g, "scale", ["ParamMouthOpenY"], [0.0, 1.0], [[1.0, 0.05], [1.0, 1.0]])
			_bind(doc, g, "opacity", ["ParamMouthOpenY"], [0.0, 0.12], [0.0, 1.0]) # nothing of the inside shows through a shut mouth
	if lower.is_empty() and inner.is_empty():
		var box := _box(doc, plain)
		for g: String in _groups(doc, plain, "mouth_open", "Mouth", Vector2(box.get_center().x, box.position.y)):
			_bind(doc, g, "scale", ["ParamMouthOpenY"], [0.0, 1.0], [[1.0, 1.0], [1.0, 1.6]])
	return ""


static func _breath(doc: Dictionary, roles: Dictionary) -> String:
	var body := _ids(roles, ["body"])
	if body.is_empty():
		return "No layers named body or torso found."
	if _has_param(doc, "ParamBreath"):
		return "ParamBreath already exists."
	var box := _box(doc, body)
	_ensure_param(doc, "ParamBreath", "Breath", "Body", 0.0, 1.0, 0.0)
	for g: String in _groups(doc, body, "breath", "Breathing", Vector2(box.get_center().x, box.end.y)):
		_bind(doc, g, "scale", ["ParamBreath"], [0.0, 1.0], [[1.0, 1.0], [1.01, 1.018]])
	return ""


static func _hair_sway(doc: Dictionary, roles: Dictionary) -> String:
	if _has_param(doc, "ParamHairSway"):
		return "ParamHairSway already exists."
	var back := _ids(roles, ["hair_back"])
	var front := _ids(roles, ["hair_front"])
	var sides := {"l": _ids(roles, ["hair_side_l"]), "r": _ids(roles, ["hair_side_r"]), "": _ids(roles, ["hair_side"]).filter(func(id: String) -> bool: return not (roles.get("hair_side_l", []) as Array).has(id) and not (roles.get("hair_side_r", []) as Array).has(id))}
	if back.is_empty() and front.is_empty() and sides["l"].is_empty() and sides["r"].is_empty() and sides[""].is_empty():
		return "No layers named hair back, hair front or hair side found."
	_ensure_param(doc, "ParamHairSway", "Hair sway", "Hair", -1.0, 1.0, 0.0)
	# Lattices (3 x 3 cells) for the big pieces: the top row stays, lower rows swing more.
	for pair in [[back, 0.10], [front, 0.025]]:
		var ids: Array = pair[0]
		if ids.is_empty():
			continue
		var height := _box(doc, ids).size.y
		for d: String in _deformers(doc, ids, "hair_sway", func(group: Array) -> String: return PuppeteerDeformers.add_lattice(doc, group, 3, 3, "preset_hair_lattice")):
			var amp: float = height * float(pair[1])
			var flat_hi := []
			var flat_lo := []
			var flat_0 := []
			for r in 4:
				for c in 4:
					var x := amp * pow(float(r) / 3.0, 1.5)
					flat_hi.append_array([x, 0.0])
					flat_lo.append_array([-x, 0.0])
					flat_0.append_array([0.0, 0.0])
			_bind(doc, d, "offsets", ["ParamHairSway"], [-1.0, 0.0, 1.0], [flat_lo, flat_0, flat_hi])
	# Side locks bend along a curve instead (5 control points, vertical).
	for side: String in sides:
		var ids: Array = sides[side]
		if ids.is_empty():
			continue
		var height := _box(doc, ids).size.y
		for d: String in _deformers(doc, ids, "hair_sway", func(group: Array) -> String: return PuppeteerDeformers.add_curve(doc, group, 5, true, "preset_hair_curve")):
			var amp := height * 0.10
			var hi := []
			var lo := []
			var zero := []
			for i in 5:
				var x := amp * pow(float(i) / 4.0, 1.6)
				hi.append_array([x, 0.0])
				lo.append_array([-x, 0.0])
				zero.append_array([0.0, 0.0])
			_bind(doc, d, "offsets", ["ParamHairSway"], [-1.0, 0.0, 1.0], [lo, zero, hi])
	# The hair follows the head with a delay.
	if _has_param(doc, "ParamAngleX"):
		if not doc.has("physics"):
			doc["physics"] = []
		(doc["physics"] as Array).append({"id": "preset_hair_sway", "frequency": 2.2, "damping_ratio": 0.22, "kick": 1.0,
				"inputs": [{"param": "ParamAngleX", "weight": 1.0}], "output": {"param": "ParamHairSway", "scale": 0.8}})
	return ""


static func _fill_standard(doc: Dictionary) -> void:
	if not doc.has("standard"):
		doc["standard"] = {}
	var map := {"eye_open_left": "ParamEyeLOpen", "eye_open_right": "ParamEyeROpen", "look_x": "ParamEyeBallX", "look_y": "ParamEyeBallY",
			"mouth_open": "ParamMouthOpenY", "breath": "ParamBreath", "angle_x": "ParamAngleX", "angle_y": "ParamAngleY", "angle_z": "ParamAngleZ"}
	for key: String in map:
		if _has_param(doc, map[key]) and not (doc["standard"] as Dictionary).has(key):
			doc["standard"][key] = map[key]


## A short text for a window: what was added and what was not.
static func describe(report: Dictionary) -> String:
	var lines := PackedStringArray()
	if (report["applied"] as Array).is_empty():
		lines.append("Nothing was added.")
	else:
		lines.append("Added:")
		for k: String in report["applied"]:
			lines.append("  " + String(TITLES.get(k, k)))
	for s: Dictionary in report["skipped"]:
		lines.append("Not added: %s. %s" % [TITLES.get(s["kind"], s["kind"]), s["reason"]])
	var roles: Dictionary = report["roles"]
	if roles.is_empty():
		lines.append("No layer has a role name. Name layers like Face, Eye L, Eye R, Iris L, Brow L, Nose, Mouth, Lip lower, Hair front, Hair back, Hair side L, Body.")
	else:
		var names := PackedStringArray()
		for r: String in roles:
			names.append("%s (%d)" % [r, roles[r]])
		lines.append("Layers found: " + ", ".join(names))
	return "\n".join(lines)
