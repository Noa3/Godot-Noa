@tool
class_name PuppeteerAnimEdits
extends RefCounted
## Editing of the three kinds of time-based data of a figure document: spring physics, expressions and motions (see FORMAT.md).
## Every function changes the plain document [Dictionary] it is given and returns true if something changed; it never
## touches a [PuppeteerDocument], which wraps each call in one undoable step. Editor code: not part of an exported game.

const BLENDS := ["add", "multiply", "overwrite"]
const INTERPS := ["linear", "smooth"]
const MIN_KEY_GAP := 0.001

# ---------------------------------------------------------------------------------------------------------------
# Common

static func _list(doc: Dictionary, key: String) -> Array:
	if not doc.has(key) or not (doc[key] is Array):
		doc[key] = []
	return doc[key]


static func _find(list: Array, id: String) -> Dictionary:
	for e: Dictionary in list:
		if String(e.get("id", "")) == id:
			return e
	return {}


static func _has_param(doc: Dictionary, id: String) -> bool:
	for p: Dictionary in doc.get("parameters", []):
		if String(p["id"]) == id:
			return true
	return false


static func _param(doc: Dictionary, id: String) -> Dictionary:
	for p: Dictionary in doc.get("parameters", []):
		if String(p["id"]) == id:
			return p
	return {}


## An id that is not used in [param list] yet: "base", "base_2", ...
static func unique_id(list: Array, base: String) -> String:
	var id := base
	var n := 2
	while not _find(list, id).is_empty():
		id = "%s_%d" % [base, n]
		n += 1
	return id


# ---------------------------------------------------------------------------------------------------------------
# Spring physics

## A spring that follows [param inputs] (Array of {param, weight}) and writes to the slider [param output_param].
static func add_spring(doc: Dictionary, id: String, inputs: Array, output_param: String, scale: float, frequency := 3.0, damping_ratio := 0.35, kick := 0.0) -> bool:
	var list := _list(doc, "physics")
	if id.is_empty() or not _find(list, id).is_empty() or not _has_param(doc, output_param) or inputs.is_empty():
		return false
	for inp: Dictionary in inputs:
		if not _has_param(doc, String(inp["param"])) or String(inp["param"]) == output_param:
			return false
	# one spring per output slider, as the file format of other tools has it, and no feedback loops
	for p: Dictionary in list:
		if String(p["output"]["param"]) == output_param:
			return false
		for i: Dictionary in p["inputs"]:
			if String(i["param"]) == output_param:
				return false
	for p: Dictionary in list:
		for inp: Dictionary in inputs:
			if String(inp["param"]) == String(p["output"]["param"]):
				return false
	var entries := []
	for inp: Dictionary in inputs:
		entries.append({"param": String(inp["param"]), "weight": float(inp.get("weight", 1.0))})
	list.append({"id": id, "frequency": frequency, "damping_ratio": damping_ratio, "kick": kick, "inputs": entries,
			"output": {"param": output_param, "scale": scale}})
	return true


## Fields: "frequency", "damping_ratio", "kick", "scale" (of the output). Values are kept in a sensible range.
static func set_spring_value(doc: Dictionary, id: String, field: String, value: float) -> bool:
	var p := _find(_list(doc, "physics"), id)
	if p.is_empty():
		return false
	match field:
		"frequency": value = clampf(value, 0.1, 30.0)
		"damping_ratio": value = clampf(value, 0.0, 2.0)
		"kick": value = clampf(value, 0.0, 5.0)
		"scale": pass
		_: return false
	var old: float = float(p["output"]["scale"]) if field == "scale" else float(p[field])
	if is_equal_approx(old, value):
		return false
	if field == "scale":
		p["output"]["scale"] = value
	else:
		p[field] = value
	return true


static func set_spring_input_weight(doc: Dictionary, id: String, param: String, weight: float) -> bool:
	var p := _find(_list(doc, "physics"), id)
	for i: Dictionary in p.get("inputs", []):
		if String(i["param"]) == param:
			if is_equal_approx(float(i["weight"]), weight):
				return false
			i["weight"] = weight
			return true
	return false


static func remove_spring(doc: Dictionary, id: String) -> bool:
	var list := _list(doc, "physics")
	for i in list.size():
		if String(list[i].get("id", "")) == id:
			list.remove_at(i)
			return true
	return false


# ---------------------------------------------------------------------------------------------------------------
# Chains

## See [method PuppeteerDocument.add_chain]. A slider that a spring or another chain writes to is refused as an output, as is a slider that
## is its own input (no feedback).
static func add_chain(doc: Dictionary, id: String, inputs: Array, outputs: Array, config: Dictionary) -> bool:
	var list := _list(doc, "chains")
	var segments := int(config.get("segments", 3))
	var bend := String(config.get("bend", ""))
	if bend != "":
		var ok := false
		for nd: Dictionary in doc.get("nodes", []):
			if String(nd.get("id", "")) == bend and String(nd.get("type", "")) == "curve":
				ok = true
		if not ok:
			return false
	if id.is_empty() or not _find(list, id).is_empty() or inputs.is_empty() or (outputs.is_empty() and bend == "") or segments < 1 or segments > 8:
		return false
	if float(config.get("length", 300.0)) <= 0.0:
		return false
	var in_ids := {}
	var in_entries := []
	for inp: Dictionary in inputs:
		var kind := String(inp.get("kind", "x"))
		if not _has_param(doc, String(inp["param"])) or not kind in ["x", "angle"]:
			return false
		in_ids[String(inp["param"])] = true
		in_entries.append({"param": String(inp["param"]), "weight": float(inp.get("weight", 1.0)), "kind": kind})
	var taken := {}
	for p: Dictionary in _list(doc, "physics"):
		taken[String(p["output"]["param"])] = true
	for ch: Dictionary in list:
		for o: Dictionary in ch["outputs"]:
			taken[String(o["param"])] = true
	var out_entries := []
	for o: Dictionary in outputs:
		var param := String(o["param"])
		var seg: Variant = o.get("segment", "tip")
		var ok_segment: bool = (seg is String and seg == "tip") or ((seg is int or seg is float) and int(seg) >= 0 and int(seg) < segments)
		if not _has_param(doc, param) or in_ids.has(param) or taken.has(param) or not ok_segment:
			return false
		taken[param] = true
		var oe := {"segment": seg if seg is String else int(seg), "param": param, "scale": float(o.get("scale", 1.0))}
		if o.get("relative", false):
			oe["relative"] = true
		out_entries.append(oe)
	var entry := {"id": id, "segments": segments, "length": float(config.get("length", 300.0)), "drag": clampf(float(config.get("drag", 0.4)), 0.0, 1.0),
			"inputs": in_entries, "outputs": out_entries}
	if config.has("frequency"):
		entry["frequency"] = clampf(float(config["frequency"]), 0.05, 20.0)
	else:
		entry["stiffness"] = String(config.get("stiffness", "mid"))
		if not entry["stiffness"] in ["soft", "low", "mid", "high"]:
			return false
	for key: String in ["wind", "intensity", "reach", "tilt"]:
		if config.has(key):
			entry[key] = float(config[key])
	if bend != "":
		entry["bend"] = bend
	list.append(entry)
	return true


static func set_chain_value(doc: Dictionary, id: String, field: String, value: float) -> bool:
	var c := _find(_list(doc, "chains"), id)
	if c.is_empty():
		return false
	match field:
		"length": value = maxf(1.0, value)
		"frequency": value = clampf(value, 0.05, 20.0)
		"drag", "wind": value = clampf(value, 0.0, 1.0)
		"intensity": value = clampf(value, 0.0, 2.0)
		"reach", "tilt": pass
		"scale":
			var changed := false
			for o: Dictionary in c["outputs"]:
				if not is_equal_approx(float(o["scale"]), value):
					o["scale"] = value
					changed = true
			return changed
		_: return false
	if c.has(field) and is_equal_approx(float(c[field]), value):
		return false
	if field == "frequency":
		c.erase("stiffness")
	c[field] = value
	return true


## Sets how stiff a chain is: "soft", "low", "mid" or "high" (replaces a [code]frequency[/code] set before).
static func set_chain_stiffness(doc: Dictionary, id: String, stiffness: String) -> bool:
	var c := _find(_list(doc, "chains"), id)
	if c.is_empty() or not stiffness in ["soft", "low", "mid", "high"]:
		return false
	if String(c.get("stiffness", "")) == stiffness and not c.has("frequency"):
		return false
	c.erase("frequency")
	c["stiffness"] = stiffness
	return true


## Adds a slider that moves the chain's root ([param kind] "x" shifts it sideways, "angle" tilts it). Refused for a slider that
## the chain already follows, one that the chain writes to, or one that any spring or chain writes to (no feedback).
static func add_chain_input(doc: Dictionary, id: String, param: String, weight: float, kind: String) -> bool:
	var c := _find(_list(doc, "chains"), id)
	if c.is_empty() or not _has_param(doc, param) or not kind in ["x", "angle"]:
		return false
	for i: Dictionary in c["inputs"]:
		if String(i["param"]) == param:
			return false
	for p: Dictionary in _list(doc, "physics"):
		if String(p["output"]["param"]) == param:
			return false
	for ch: Dictionary in _list(doc, "chains"):
		for o: Dictionary in ch["outputs"]:
			if String(o["param"]) == param:
				return false
	(c["inputs"] as Array).append({"param": param, "weight": weight, "kind": kind})
	return true


## Changes the weight (and, if given, the kind) of one input of a chain.
static func set_chain_input(doc: Dictionary, id: String, param: String, weight: float, kind := "") -> bool:
	var c := _find(_list(doc, "chains"), id)
	if c.is_empty() or not (kind == "" or kind in ["x", "angle"]):
		return false
	for i: Dictionary in c["inputs"]:
		if String(i["param"]) == param:
			var new_kind := kind if kind != "" else String(i.get("kind", "x"))
			if is_equal_approx(float(i["weight"]), weight) and String(i.get("kind", "x")) == new_kind:
				return false
			i["weight"] = weight
			i["kind"] = new_kind
			return true
	return false


## Removes one input of a chain; the last one stays (a chain without input does not move).
static func remove_chain_input(doc: Dictionary, id: String, param: String) -> bool:
	var c := _find(_list(doc, "chains"), id)
	if c.is_empty() or (c["inputs"] as Array).size() < 2:
		return false
	var inputs: Array = c["inputs"]
	for k in inputs.size():
		if String(inputs[k]["param"]) == param:
			inputs.remove_at(k)
			return true
	return false


static func remove_chain(doc: Dictionary, id: String) -> bool:
	var list := _list(doc, "chains")
	for i in list.size():
		if String(list[i].get("id", "")) == id:
			list.remove_at(i)
			return true
	return false


# ---------------------------------------------------------------------------------------------------------------
# Expressions

static func add_expression(doc: Dictionary, id: String, fade := 0.3) -> bool:
	var list := _list(doc, "expressions")
	if id.is_empty() or not _find(list, id).is_empty():
		return false
	list.append({"id": id, "fade": fade, "entries": []})
	return true


static func set_expression_fade(doc: Dictionary, id: String, fade: float) -> bool:
	var e := _find(_list(doc, "expressions"), id)
	fade = clampf(fade, 0.01, 10.0)
	if e.is_empty() or is_equal_approx(float(e.get("fade", 0.3)), fade):
		return false
	e["fade"] = fade
	return true


## Sets (or adds) what an expression does to a slider. [param blend] is "add", "multiply" or "overwrite".
static func set_expression_entry(doc: Dictionary, id: String, param: String, blend: String, value: float) -> bool:
	var e := _find(_list(doc, "expressions"), id)
	if e.is_empty() or not _has_param(doc, param) or not BLENDS.has(blend):
		return false
	for en: Dictionary in e["entries"]:
		if String(en["param"]) == param:
			if String(en["blend"]) == blend and is_equal_approx(float(en["value"]), value):
				return false
			en["blend"] = blend
			en["value"] = value
			return true
	e["entries"].append({"param": param, "blend": blend, "value": value})
	return true


static func remove_expression_entry(doc: Dictionary, id: String, param: String) -> bool:
	var e := _find(_list(doc, "expressions"), id)
	var entries: Array = e.get("entries", [])
	for i in entries.size():
		if String(entries[i]["param"]) == param:
			entries.remove_at(i)
			return true
	return false


static func remove_expression(doc: Dictionary, id: String) -> bool:
	var list := _list(doc, "expressions")
	for i in list.size():
		if String(list[i].get("id", "")) == id:
			list.remove_at(i)
			return true
	return false


## Fills an expression from slider values: every slider that is not at its default becomes an "add" entry with the
## difference (the entries that were there are replaced). [param values] is {slider id: value}.
static func capture_expression(doc: Dictionary, id: String, values: Dictionary) -> bool:
	var e := _find(_list(doc, "expressions"), id)
	if e.is_empty():
		return false
	var entries := []
	for pid: String in values:
		var def := _param(doc, pid)
		if def.is_empty():
			continue
		var diff := float(values[pid]) - float(def["default"])
		if absf(diff) > 0.001 * maxf(1.0, float(def["max"]) - float(def["min"])):
			entries.append({"param": pid, "blend": "add", "value": snappedf(diff, 0.0001)})
	if entries == e["entries"]:
		return false
	e["entries"] = entries
	return true


# ---------------------------------------------------------------------------------------------------------------
# Motions

static func add_motion(doc: Dictionary, id: String, duration := 2.0, loop := false) -> bool:
	var list := _list(doc, "motions")
	if id.is_empty() or not _find(list, id).is_empty() or duration <= 0.0:
		return false
	list.append({"id": id, "loop": loop, "duration": duration, "fade_in": 0.2, "fade_out": 0.2, "curves": []})
	return true


## Fields: "duration" (never shorter than the last key), "fade_in", "fade_out" (seconds), "loop" (0 or 1).
static func set_motion_value(doc: Dictionary, id: String, field: String, value: float) -> bool:
	var m := _find(_list(doc, "motions"), id)
	if m.is_empty():
		return false
	match field:
		"duration": value = maxf(value, maxf(last_key_time(m), 0.1))
		"fade_in", "fade_out": value = clampf(value, 0.0, float(m["duration"]))
		"loop":
			var on := value >= 0.5
			if bool(m.get("loop", false)) == on:
				return false
			m["loop"] = on
			return true
		_: return false
	if is_equal_approx(float(m.get(field, 0.0)), value):
		return false
	m[field] = value
	return true


static func last_key_time(motion: Dictionary) -> float:
	var t := 0.0
	for c: Dictionary in motion.get("curves", []):
		if not (c["keys"] as Array).is_empty():
			t = maxf(t, float((c["keys"] as Array)[-1][0]))
	return t


static func _curve(m: Dictionary, param: String) -> Dictionary:
	for c: Dictionary in m["curves"]:
		if String(c["param"]) == param:
			return c
	return {}


## Puts a key on the curve of [param param] at [param time] (replacing a key within 1 ms), making the curve if needed.
## A key after the end makes the motion longer. The value is kept inside the slider's range.
static func set_motion_key(doc: Dictionary, id: String, param: String, time: float, value: float) -> bool:
	var m := _find(_list(doc, "motions"), id)
	var def := _param(doc, param)
	if m.is_empty() or def.is_empty() or time < 0.0:
		return false
	value = clampf(value, float(def["min"]), float(def["max"]))
	var c := _curve(m, param)
	if c.is_empty():
		c = {"param": param, "interp": "linear", "keys": []}
		m["curves"].append(c)
	var keys: Array = c["keys"]
	for k: Array in keys:
		if absf(float(k[0]) - time) < MIN_KEY_GAP:
			if is_equal_approx(float(k[1]), value):
				return false
			k[1] = value
			return true
	var at := keys.size()
	for i in keys.size():
		if float(keys[i][0]) > time:
			at = i
			break
	keys.insert(at, [time, value])
	if time > float(m["duration"]):
		m["duration"] = time
	return true


static func remove_motion_key(doc: Dictionary, id: String, param: String, index: int) -> bool:
	var m := _find(_list(doc, "motions"), id)
	if m.is_empty():
		return false
	var c := _curve(m, param)
	if c.is_empty() or index < 0 or index >= (c["keys"] as Array).size():
		return false
	(c["keys"] as Array).remove_at(index)
	if (c["keys"] as Array).is_empty():
		(m["curves"] as Array).erase(c)
	return true


static func set_curve_interp(doc: Dictionary, id: String, param: String, interp: String) -> bool:
	var m := _find(_list(doc, "motions"), id)
	var c := _curve(m, param) if not m.is_empty() else {}
	if c.is_empty() or not INTERPS.has(interp) or String(c.get("interp", "linear")) == interp:
		return false
	c["interp"] = interp
	return true


static func remove_motion_curve(doc: Dictionary, id: String, param: String) -> bool:
	var m := _find(_list(doc, "motions"), id)
	if m.is_empty():
		return false
	var c := _curve(m, param)
	if c.is_empty():
		return false
	(m["curves"] as Array).erase(c)
	return true


static func remove_motion(doc: Dictionary, id: String) -> bool:
	var list := _list(doc, "motions")
	for i in list.size():
		if String(list[i].get("id", "")) == id:
			list.remove_at(i)
			return true
	return false


## Keys every slider in [param values] ({slider id: value}) at [param time]: the usual way to pose the sliders and press
## "key here". Sliders that are not in a curve yet get one only if they differ from their default.
static func capture_motion_keys(doc: Dictionary, id: String, time: float, values: Dictionary) -> bool:
	var m := _find(_list(doc, "motions"), id)
	if m.is_empty():
		return false
	var changed := false
	for pid: String in values:
		var def := _param(doc, pid)
		if def.is_empty():
			continue
		if _curve(m, pid).is_empty() and is_equal_approx(float(values[pid]), float(def["default"])):
			continue
		changed = set_motion_key(doc, id, pid, time, float(values[pid])) or changed
	return changed


## The value of a motion's curve at a time, as the runtime evaluates it (before fades): -INF if there is no such curve.
static func sample(motion: Dictionary, param: String, time: float) -> float:
	var c := _curve(motion, param)
	if c.is_empty() or (c["keys"] as Array).is_empty():
		return -INF
	var keys: Array = c["keys"]
	var smooth := String(c.get("interp", "linear")) == "smooth"
	if time <= float(keys[0][0]):
		return float(keys[0][1])
	for i in keys.size() - 1:
		var t1 := float(keys[i + 1][0])
		if time <= t1:
			var t0 := float(keys[i][0])
			var w := (time - t0) / maxf(0.00001, t1 - t0)
			if smooth:
				w = w * w * (3.0 - 2.0 * w)
			return lerpf(float(keys[i][1]), float(keys[i + 1][1]), w)
	return float(keys[-1][1])


# ---------------------------------------------------------------------------------------------------------------
# Godot animations

const SMOOTH_STEPS := 8

## Makes an [Animation] from a motion so Godot's AnimationPlayer can play it on a [PuppeteerFigure]: one value track per curve on
## "<figure_path>:parameters/<slider>". "smooth" curves are written as short linear steps (8 per segment, within 0.5% of the
## curve). The fades of the motion are not part of an animation (the AnimationPlayer's blend time does that).
static func to_animation(motion: Dictionary, figure_path := NodePath(".")) -> Animation:
	var anim := Animation.new()
	anim.length = maxf(float(motion.get("duration", 0.0)), 0.01)
	anim.loop_mode = Animation.LOOP_LINEAR if bool(motion.get("loop", false)) else Animation.LOOP_NONE
	for c: Dictionary in motion.get("curves", []):
		var keys: Array = c["keys"]
		if keys.is_empty():
			continue
		var track := anim.add_track(Animation.TYPE_VALUE)
		anim.track_set_path(track, NodePath("%s:parameters/%s" % [figure_path, c["param"]]))
		anim.track_set_interpolation_type(track, Animation.INTERPOLATION_LINEAR)
		var smooth := String(c.get("interp", "linear")) == "smooth"
		for i in keys.size():
			anim.track_insert_key(track, float(keys[i][0]), float(keys[i][1]))
			if smooth and i < keys.size() - 1:
				for s in range(1, SMOOTH_STEPS):
					var t := lerpf(float(keys[i][0]), float(keys[i + 1][0]), float(s) / SMOOTH_STEPS)
					anim.track_insert_key(track, t, sample(motion, String(c["param"]), t))
	return anim
