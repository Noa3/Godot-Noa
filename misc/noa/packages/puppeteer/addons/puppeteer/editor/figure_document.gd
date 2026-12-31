@tool
class_name PuppeteerDocument
extends RefCounted
## The figure the Puppeteer Studio edits: the parsed ".puppet" document, its pictures and the undo history.
##
## Every change goes through [method apply] (or [method set_state] for changes that also replace pictures): one call is
## one undoable step. There is no window code in here, so scripts (and later the editor's MCP server) can call the same
## functions the Studio does.
##
## Editor code: it is not part of an exported game.

## Emitted after every change, undo and redo included. [param what] is "edit" (a change or a redo) or "undo".
signal changed(what: String)
signal saved

## True for a figure that exists only in memory (made by an import): it counts as having unsaved changes.
var never_saved := false
var path := ""
var document := {}
var images: Array[Image] = []

var _undo := UndoRedo.new()
var _saved_version := 0
var _textures := {} # Image instance id -> ImageTexture


## Reads a ".puppet" file and its pictures. Returns null and fills [param errors] if that does not work.
static func load_file(file_path: String, errors: Array = []) -> PuppeteerDocument:
	var data := PuppeteerFigureData.from_file(file_path, errors)
	if data == null:
		return null
	if data.backend != "puppeteer":
		errors.append("The Studio edits Puppeteer's own figures; this one is played by the \"%s\" backend." % data.backend)
		return null
	var out := PuppeteerDocument.new()
	out.path = file_path
	out.document = data.document
	var dir := file_path.get_base_dir()
	for tex_name in out.document.get("textures", []):
		var tex_path := String(tex_name)
		if tex_path.is_relative_path():
			tex_path = dir.path_join(tex_path)
		var img := Image.new()
		var bytes := FileAccess.get_file_as_bytes(tex_path)
		match tex_path.get_extension().to_lower():
			"jpg", "jpeg": img.load_jpg_from_buffer(bytes)
			"webp": img.load_webp_from_buffer(bytes)
			_: img.load_png_from_buffer(bytes)
		out.images.append(img)
	out._saved_version = out._undo.get_version()
	return out


## Reads an ".iki" model (see [PuppeteerIkiImport]) into a document that is saved next to it as a ".puppet" file. Returns
## {document, report}; the document is null if the file cannot be read (the report says why).
static func from_iki(iki_path: String) -> Dictionary:
	var result := PuppeteerIkiImport.import_file(iki_path)
	if not result["ok"]:
		return {"document": null, "report": result["report"]}
	var doc := PuppeteerDocument.from_parts(result["document"], result["images"], iki_path.get_basename() + ".puppet")
	doc.never_saved = true
	return {"document": doc, "report": result["report"]}


## A new, empty document in memory (used by tests and by "new from PSD").
static func from_parts(doc: Dictionary, pictures: Array[Image], file_path := "") -> PuppeteerDocument:
	var out := PuppeteerDocument.new()
	out.document = doc
	out.images = pictures
	out.path = file_path
	out._saved_version = out._undo.get_version()
	return out


func is_dirty() -> bool:
	return never_saved or _undo.get_version() != _saved_version


func can_undo() -> bool:
	return _undo.has_undo()


func can_redo() -> bool:
	return _undo.has_redo()


func get_undo_name() -> String:
	return _undo.get_current_action_name() if _undo.has_undo() else ""


## One undoable step. [param mutator] is called with a copy of the document and changes it in place. Steps with the same
## [param merge_key] that follow each other (a slider being dragged) become one step.
func apply(action: String, mutator: Callable, merge_key := "") -> void:
	var next := document.duplicate(true)
	mutator.call(next)
	set_state(action, next, images, merge_key)


## One undoable step that replaces the document and, if given, the pictures.
## [param kind] is what listeners are told ("edit", or "bindings" when only the values of key shapes changed, so the Studio can
## update the figure in place).
func set_state(action: String, new_document: Dictionary, new_images: Array[Image], merge_key := "", kind := "edit") -> void:
	var before_doc := document
	var before_images := images
	_undo.create_action(merge_key if merge_key != "" else action, UndoRedo.MERGE_ENDS if merge_key != "" else UndoRedo.MERGE_DISABLE)
	_undo.add_do_method(_restore.bind(new_document, new_images))
	_undo.add_undo_method(_restore.bind(before_doc, before_images))
	_undo.commit_action()
	changed.emit(kind) # after the step is on the stack, so has_undo() and is_dirty() are right in the listeners


func undo() -> void:
	if _undo.has_undo():
		_undo.undo()
		changed.emit("undo")


func redo() -> void:
	if _undo.has_redo():
		_undo.redo()
		changed.emit("edit")


func _restore(doc: Dictionary, pictures: Array[Image]) -> void:
	document = doc
	images = pictures


# ---------------------------------------------------------------------------------------------------------------
# Reading

func find_node(id: String) -> Dictionary:
	for n: Dictionary in document.get("nodes", []):
		if n["id"] == id:
			return n
	return {}


func children_of(parent_id: String) -> Array:
	var out := []
	for n: Dictionary in document.get("nodes", []):
		if String(n.get("parent", "")) == parent_id:
			out.append(n)
	return out


func find_parameter(id: String) -> Dictionary:
	for p: Dictionary in document.get("parameters", []):
		if p["id"] == id:
			return p
	return {}


## The figure for a player (the Studio's view): the document and the pictures as textures. Textures are kept between calls
## so a rebuild after every edit does not upload the pictures again.
func make_figure_data() -> PuppeteerFigureData:
	var data := PuppeteerFigureData.new()
	data.document = document.duplicate(true)
	data.document["textures"] = _texture_names(images.size())
	data.source_path = path
	var live := {}
	for img in images:
		var key := img.get_instance_id()
		live[key] = true
		if not _textures.has(key):
			var copy := Image.new()
			copy.copy_from(img)
			copy.generate_mipmaps()
			_textures[key] = ImageTexture.create_from_image(copy)
		data.textures.append(_textures[key])
	for key in _textures.keys():
		if not live.has(key):
			_textures.erase(key)
	return data


## The problems of the document as a player would see them (empty = fine).
func validate() -> PackedStringArray:
	var doc := document.duplicate()
	doc["textures"] = _texture_names(images.size())
	return PuppeteerFigureData.validate(doc)


# ---------------------------------------------------------------------------------------------------------------
# Edits (each one undoable step)

func set_node_hidden(id: String, hidden: bool) -> void:
	apply("%s %s" % ["Hide" if hidden else "Show", id], _hide_node.bind(id, hidden))


func _hide_node(doc: Dictionary, id: String, hidden: bool) -> void:
	for n: Dictionary in doc["nodes"]:
		if n["id"] == id:
			if hidden:
				n["hidden"] = true
			else:
				n.erase("hidden")


## Hides a layer where other layers cover it ([param occluders] empty = remove it); [param amount] 0 to 1. One undoable step; false
## (nothing changed) if the edit is not allowed, see [PuppeteerOcclusionTools].
func set_occlusion(id: String, occluders: Array, amount := 1.0) -> bool:
	return _edit("Hide %s behind other layers" % id if not occluders.is_empty() else "Remove occlusion of %s" % id, "",
			func(doc: Dictionary) -> bool: return PuppeteerOcclusionTools.set_occluders(doc, id, occluders, amount))


## A layer that is not drawn itself but still masks or occludes other layers.
func set_mask_only(id: String, mask_only: bool) -> bool:
	return _edit("%s %s" % ["Stop drawing" if mask_only else "Draw", id], "",
			func(doc: Dictionary) -> bool: return PuppeteerOcclusionTools.set_mask_only(doc, id, mask_only))


func set_parameter_default(id: String, value: float) -> void:
	apply("Set default of %s" % id, _set_default.bind(id, value), "default:" + id)


func _set_default(doc: Dictionary, id: String, value: float) -> void:
	for p: Dictionary in doc["parameters"]:
		if p["id"] == id:
			p["default"] = clampf(value, float(p["min"]), float(p["max"]))


func add_parameter(id: String, display_name: String, group: String, min_value: float, max_value: float, default_value: float) -> bool:
	if id.strip_edges() == "" or not find_parameter(id).is_empty() or min_value >= max_value:
		return false
	var p := {"id": id, "name": display_name, "group": group, "min": min_value, "max": max_value, "default": clampf(default_value, min_value, max_value)}
	apply("Add parameter %s" % id, _append_parameter.bind(p))
	return true


func _append_parameter(doc: Dictionary, p: Dictionary) -> void:
	(doc["parameters"] as Array).append(p)


## Removes a parameter and the bindings that listen to it. (Physics and expressions that name it are not touched yet.)
func remove_parameter(id: String) -> void:
	apply("Remove parameter %s" % id, _remove_parameter.bind(id))


func _remove_parameter(doc: Dictionary, id: String) -> void:
	var params: Array = doc["parameters"]
	for i in range(params.size() - 1, -1, -1):
		if params[i]["id"] == id:
			params.remove_at(i)
	var bindings: Array = doc.get("bindings", [])
	for i in range(bindings.size() - 1, -1, -1):
		if (bindings[i]["params"] as Array).has(id):
			bindings.remove_at(i)
	# what refers to the slider in time-based data goes with it: motion curves, expression entries, springs, standard names
	for m: Dictionary in doc.get("motions", []):
		for i in range((m["curves"] as Array).size() - 1, -1, -1):
			if String(m["curves"][i]["param"]) == id:
				(m["curves"] as Array).remove_at(i)
	for e: Dictionary in doc.get("expressions", []):
		for i in range((e["entries"] as Array).size() - 1, -1, -1):
			if String(e["entries"][i]["param"]) == id:
				(e["entries"] as Array).remove_at(i)
	var springs: Array = doc.get("physics", [])
	for i in range(springs.size() - 1, -1, -1):
		var sp: Dictionary = springs[i]
		for j in range((sp["inputs"] as Array).size() - 1, -1, -1):
			if String(sp["inputs"][j]["param"]) == id:
				(sp["inputs"] as Array).remove_at(j)
		if String(sp["output"]["param"]) == id or (sp["inputs"] as Array).is_empty():
			springs.remove_at(i)
	var chains: Array = doc.get("chains", [])
	for i in range(chains.size() - 1, -1, -1):
		var ch: Dictionary = chains[i]
		for j in range((ch["inputs"] as Array).size() - 1, -1, -1):
			if String(ch["inputs"][j]["param"]) == id:
				(ch["inputs"] as Array).remove_at(j)
		var chain_outputs: Array = ch.get("outputs", [])
		for j in range(chain_outputs.size() - 1, -1, -1):
			if String(chain_outputs[j]["param"]) == id:
				chain_outputs.remove_at(j)
		if (ch["inputs"] as Array).is_empty() or (chain_outputs.is_empty() and not ch.has("bend")):
			chains.remove_at(i)
	var std: Dictionary = doc.get("standard", {})
	for key: String in std.keys():
		if String(std[key]) == id:
			std.erase(key)


# ---------------------------------------------------------------------------------------------------------------
# Key shapes (see PuppeteerKeyShapes for the format). Each call is one undoable step; the same [param merge_key] in a row
# (one drag with the mouse) makes one step.

func get_binding(node_id: String, property: String, params: Array) -> Dictionary:
	return PuppeteerKeyShapes.find_binding(document, node_id, property, params)


## Makes a key at the given parameter values (a new binding starts as "no effect"; existing shapes stay as they are).
func add_key(node_id: String, property: String, params: Array, at: Array) -> bool:
	return _edit("Add key to %s" % node_id, "", func(doc: Dictionary) -> bool: return not PuppeteerKeyShapes.ensure_key(doc, node_id, property, params, at).is_empty())


func set_key_value(node_id: String, property: String, params: Array, at: Array, value: Variant, merge_key := "") -> bool:
	return _edit("Set %s of %s" % [property, node_id], merge_key, func(doc: Dictionary) -> bool: return PuppeteerKeyShapes.set_value(doc, node_id, property, params, at, value))


## Moves vertices (or lattice points) of a mesh (or warp) at the key for the current parameter values. [param deltas] are in the
## space the points are stored in (see [method PuppeteerRuntime.get_local_points]).
func add_offsets(node_id: String, params: Array, at: Array, indices: PackedInt32Array, deltas: PackedVector2Array, merge_key := "") -> bool:
	return _edit("Move points of %s" % node_id, merge_key, func(doc: Dictionary) -> bool: return PuppeteerKeyShapes.add_offsets(doc, node_id, params, at, indices, deltas), "bindings")


func remove_key(node_id: String, property: String, params: Array, axis: int, at_value: float) -> bool:
	return _edit("Remove key of %s" % node_id, "", func(doc: Dictionary) -> bool: return PuppeteerKeyShapes.remove_key(doc, node_id, property, params, axis, at_value))


func remove_binding(node_id: String, property: String, params: Array) -> bool:
	return _edit("Remove key shape of %s" % node_id, "", func(doc: Dictionary) -> bool: return PuppeteerKeyShapes.remove_binding(doc, node_id, property, params))


## Puts the nodes [param ids] (which must share a parent) under a new lattice, curve or group; one undoable step. Return the new
## node's id, "" if it did not work.
func add_lattice(ids: Array, cols := 3, rows := 3) -> String:
	return _make("Add lattice", func(doc: Dictionary) -> String: return PuppeteerDeformers.add_lattice(doc, ids, cols, rows))


func add_curve(ids: Array, count := 5, vertical := false) -> String:
	return _make("Add curve", func(doc: Dictionary) -> String: return PuppeteerDeformers.add_curve(doc, ids, count, vertical))


func add_group(ids: Array, display_name := "Group", origin := Vector2.ZERO) -> String:
	return _make("Add group", func(doc: Dictionary) -> String: return PuppeteerDeformers.group(doc, ids, "group", display_name, origin))


## Fans layers out about a pivot on a slider, see [method PuppeteerDeformers.add_fan] (a wing, the ribs of a fan, a tail of ribbons). One
## undoable step. [param pivot] is in figure units (the middle of the canvas is 0, 0) or, with [param pivot_in_picture], in pixels of the
## picture the figure was made from (the point of the layers.json or PSD canvas). Returns the ids of the groups ([] if refused).
func add_fan(ids: Array, pivot: Vector2, param: String, deg_min: float, deg_max: float, spread := 0.0, display_name := "Fan", pivot_in_picture := false) -> Array:
	var made := []
	_edit("Add fan", "", func(doc: Dictionary) -> bool:
		var at := pivot
		if pivot_in_picture:
			var origin: Array = doc.get("source", {}).get("origin", [0, 0])
			at = pivot - Vector2(float(origin[0]), float(origin[1]))
		made.assign(PuppeteerDeformers.add_fan(doc, ids, at, param, deg_min, deg_max, spread, display_name))
		return not made.is_empty())
	return made


## Takes a lattice, curve or group out again; its children keep their place.
func remove_deformer(id: String) -> bool:
	return _edit("Remove %s" % id, "", func(doc: Dictionary) -> bool: return PuppeteerDeformers.remove_deformer(doc, id))


## Adds starting rigs from layers with role names (see [PuppeteerPresets]); [param kinds] empty = all. One undoable step, and none
## if nothing was added. Returns the report (applied, skipped, parameters, roles).
func apply_presets(kinds: Array = []) -> Dictionary:
	var report := [{}]
	_edit("Add presets", "", func(doc: Dictionary) -> bool:
		report[0] = PuppeteerPresets.apply(doc, kinds, images)
		return not (report[0]["applied"] as Array).is_empty())
	return report[0]


# ---------------------------------------------------------------------------------------------------------------
# Spring physics, expressions, motions (see PuppeteerAnimEdits; each call is one undoable step, a failed one changes nothing)

func add_spring(id: String, inputs: Array, output_param: String, scale: float, frequency := 3.0, damping_ratio := 0.35, kick := 0.0) -> bool:
	return _edit("Add spring", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.add_spring(doc, id, inputs, output_param, scale, frequency, damping_ratio, kick))


func set_spring_value(id: String, field: String, value: float, merge_key := "") -> bool:
	return _edit("Change spring", merge_key, func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.set_spring_value(doc, id, field, value))


func set_spring_input_weight(id: String, param: String, weight: float, merge_key := "") -> bool:
	return _edit("Change spring input", merge_key, func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.set_spring_input_weight(doc, id, param, weight))


## A chain of rods (hair, skirt, tail), see FORMAT.md. [param inputs] = Array of {param, weight, kind ("x" or "angle")}; [param outputs] =
## Array of {segment (0 = at the root, or "tip"), param, scale}; [param config] = {segments, length, stiffness or frequency, drag, wind,
## intensity, reach, tilt, bend (the id of a curve node the chain bends)}. Fails (and changes nothing) if an id or slider is wrong.
func add_chain(id: String, inputs: Array, outputs: Array, config: Dictionary) -> bool:
	return _edit("Add chain", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.add_chain(doc, id, inputs, outputs, config))


## Fields: "length", "frequency", "drag", "wind", "intensity", "reach", "tilt", "scale" (of all outputs).
func set_chain_value(id: String, field: String, value: float, merge_key := "") -> bool:
	return _edit("Change chain", merge_key, func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.set_chain_value(doc, id, field, value))


func set_chain_stiffness(id: String, stiffness: String) -> bool:
	return _edit("Change chain", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.set_chain_stiffness(doc, id, stiffness))


func add_chain_input(id: String, param: String, weight: float, kind: String) -> bool:
	return _edit("Add chain input", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.add_chain_input(doc, id, param, weight, kind))


func set_chain_input(id: String, param: String, weight: float, kind := "", merge_key := "") -> bool:
	return _edit("Change chain input", merge_key, func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.set_chain_input(doc, id, param, weight, kind))


func remove_chain_input(id: String, param: String) -> bool:
	return _edit("Remove chain input", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.remove_chain_input(doc, id, param))


func remove_chain(id: String) -> bool:
	return _edit("Remove chain", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.remove_chain(doc, id))


func remove_spring(id: String) -> bool:
	return _edit("Remove spring", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.remove_spring(doc, id))


func add_expression(id: String, fade := 0.3) -> bool:
	return _edit("Add expression", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.add_expression(doc, id, fade))


func set_expression_fade(id: String, fade: float, merge_key := "") -> bool:
	return _edit("Change expression", merge_key, func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.set_expression_fade(doc, id, fade))


func set_expression_entry(id: String, param: String, blend: String, value: float, merge_key := "") -> bool:
	return _edit("Change expression", merge_key, func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.set_expression_entry(doc, id, param, blend, value))


func remove_expression_entry(id: String, param: String) -> bool:
	return _edit("Remove expression entry", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.remove_expression_entry(doc, id, param))


func remove_expression(id: String) -> bool:
	return _edit("Remove expression", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.remove_expression(doc, id))


func capture_expression(id: String, values: Dictionary) -> bool:
	return _edit("Set expression from sliders", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.capture_expression(doc, id, values))


func add_motion(id: String, duration := 2.0, loop := false) -> bool:
	return _edit("Add motion", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.add_motion(doc, id, duration, loop))


func set_motion_value(id: String, field: String, value: float, merge_key := "") -> bool:
	return _edit("Change motion", merge_key, func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.set_motion_value(doc, id, field, value))


func set_motion_key(id: String, param: String, time: float, value: float, merge_key := "") -> bool:
	return _edit("Key motion", merge_key, func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.set_motion_key(doc, id, param, time, value))


func remove_motion_key(id: String, param: String, index: int) -> bool:
	return _edit("Remove motion key", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.remove_motion_key(doc, id, param, index))


func set_curve_interp(id: String, param: String, interp: String) -> bool:
	return _edit("Change motion curve", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.set_curve_interp(doc, id, param, interp))


func remove_motion_curve(id: String, param: String) -> bool:
	return _edit("Remove motion curve", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.remove_motion_curve(doc, id, param))


func remove_motion(id: String) -> bool:
	return _edit("Remove motion", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.remove_motion(doc, id))


func capture_motion_keys(id: String, time: float, values: Dictionary) -> bool:
	return _edit("Key motion from sliders", "", func(doc: Dictionary) -> bool: return PuppeteerAnimEdits.capture_motion_keys(doc, id, time, values))


## The motion as a Godot animation for an AnimationPlayer (see [method PuppeteerAnimEdits.to_animation]); null if there is no such motion.
func motion_animation(id: String, figure_path := NodePath(".")) -> Animation:
	for m: Dictionary in document.get("motions", []):
		if String(m["id"]) == id:
			return PuppeteerAnimEdits.to_animation(m, figure_path)
	return null


# ---------------------------------------------------------------------------------------------------------------
# Pinned notes (see PuppeteerNotes)

## Returns the id of the new note, "" if it was refused.
func add_note(text: String, point: Vector2, node_id: String, pose: Dictionary, motion := {}) -> String:
	return _make("Pin note", func(doc: Dictionary) -> String: return PuppeteerNotes.add_note(doc, text, point, node_id, pose, motion))


func set_note_text(id: String, text: String, merge_key := "") -> bool:
	return _edit("Change note", merge_key, func(doc: Dictionary) -> bool: return PuppeteerNotes.set_text(doc, id, text))


func set_note_done(id: String, done: bool) -> bool:
	return _edit("Mark note done" if done else "Reopen note", "", func(doc: Dictionary) -> bool: return PuppeteerNotes.set_done(doc, id, done))


## The end of the stretch of its motion a note covers (seconds; at or before the note's time = one moment again).
func set_note_until(id: String, until: float, merge_key := "") -> bool:
	return _edit("Change note time", merge_key, func(doc: Dictionary) -> bool: return PuppeteerNotes.set_until(doc, id, until))


## The place a note's arrow ends at (Vector2.INF takes the arrow away).
func set_note_arrow(id: String, to: Vector2) -> bool:
	return _edit("Change note arrow" if to != Vector2.INF else "Remove note arrow", "", func(doc: Dictionary) -> bool: return PuppeteerNotes.set_arrow(doc, id, to))


func move_note(id: String, point: Vector2, node_id: String) -> bool:
	return _edit("Move note", "", func(doc: Dictionary) -> bool: return PuppeteerNotes.move_note(doc, id, point, node_id))


func remove_note(id: String) -> bool:
	return _edit("Remove note", "", func(doc: Dictionary) -> bool: return PuppeteerNotes.remove_note(doc, id))


# ---------------------------------------------------------------------------------------------------------------
# Results of a helper (see PuppeteerCommission and PuppeteerTakeCheck)

## Replaces the figure with the figure of a take, as one undoable step, after the strict check passed. What the take cannot
## carry stays: the PSD link ("source") and the pinned notes. Returns {ok, errors}; nothing changes if it is not ok.
func accept_take(take_dir: String) -> Dictionary:
	var result := PuppeteerTakeCheck.check_take(take_dir)
	if not result["ok"]:
		return {"ok": false, "errors": result["errors"]}
	var errors := []
	var taken := PuppeteerDocument.load_file(result["figure"], errors)
	if taken == null:
		return {"ok": false, "errors": PackedStringArray(errors)}
	var next := taken.document
	if document.has("source"):
		next["source"] = document["source"].duplicate(true)
	if document.has("notes"):
		next["notes"] = document["notes"].duplicate(true)
	var old_sources := {}
	for n: Dictionary in document.get("nodes", []):
		if n.has("source"):
			old_sources[String(n["id"])] = n["source"]
	for n: Dictionary in next.get("nodes", []):
		if old_sources.has(String(n["id"])):
			n["source"] = (old_sources[String(n["id"])] as Dictionary).duplicate(true)
	set_state("Accept helper result", next, taken.images)
	return {"ok": true, "errors": PackedStringArray()}


func _make(action: String, make: Callable) -> String:
	var made := [""]
	var ok := _edit(action, "", func(doc: Dictionary) -> bool:
		made[0] = make.call(doc)
		return made[0] != "")
	return made[0] if ok else ""


## Runs [param edit] on a copy of the document; if it returns true the result is one undoable step.
func _edit(action: String, merge_key: String, edit: Callable, kind := "edit") -> bool:
	var next := document.duplicate(true)
	if not edit.call(next):
		return false
	set_state(action, next, images, merge_key, kind)
	return true


# ---------------------------------------------------------------------------------------------------------------
# Files

## Writes the figure and its pictures. The pictures go next to the figure as "<name>_atlas.png" (or "_atlas_2.png", ...).
func save(to := "") -> Error:
	if to != "":
		path = to
	if path == "":
		return ERR_UNCONFIGURED
	var out := document.duplicate(true)
	var names := _texture_names(images.size())
	for i in images.size():
		var err := images[i].save_png(path.get_base_dir().path_join(names[i]))
		if err != OK:
			return err
	out["textures"] = names
	for n: Dictionary in out.get("nodes", []):
		if n.has("indices"): # keep triangle lists integers, see PuppeteerRigBuilder
			var ints := []
			for i in n["indices"]:
				ints.append(int(i))
			n["indices"] = ints
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		return FileAccess.get_open_error()
	f.store_string(JSON.stringify(out, "\t", false))
	f.close()
	_saved_version = _undo.get_version()
	never_saved = false
	saved.emit()
	return OK


func _texture_names(count: int) -> Array:
	var names: Array = []
	var base := path.get_file().get_basename() if path != "" else "figure"
	for i in count:
		names.append("%s_atlas%s.png" % [base, "" if i == 0 else "_%d" % (i + 1)])
	return names


## The PSD the figure was made from, as a path the file system can open ("" if it was not made from one).
func get_psd_path() -> String:
	var rel := String(document.get("source", {}).get("psd", ""))
	if rel == "":
		return ""
	if rel.is_relative_path() and path != "":
		return path.get_base_dir().path_join(rel)
	return rel


## Reads the PSD again and merges it into the figure as one undoable step; sliders, key shapes and everything else the rig
## author made, unsaved changes included, stay (see [PuppeteerRigBuilder]). Nothing is written to disk. Returns the report
## ({ok, error, added, removed, resized, moved, ...}).
func update_from_psd(options := {}) -> Dictionary:
	var report := PuppeteerRigBuilder._new_report()
	var psd_path := get_psd_path()
	if psd_path == "" or not FileAccess.file_exists(psd_path):
		report["error"] = "The PSD of this figure was not found (%s)." % psd_path
		return report
	var psd := PuppeteerRigBuilder.read_source(psd_path)
	if psd["error"] != "":
		report["error"] = psd["error"]
		return report
	var built := PuppeteerRigBuilder.build_document(psd, document, options, path, psd_path)
	if built["error"] != "":
		report["error"] = built["error"]
		return report
	var rep: Dictionary = built["report"]
	rep["ok"] = true
	rep["created"] = false
	rep["warnings"].append_array(psd["warnings"])
	var pictures: Array[Image] = []
	for img: Image in built["atlases"]:
		pictures.append(img)
	var next: Dictionary = built["document"]
	next["textures"] = _texture_names(pictures.size())
	set_state("Update from PSD", next, pictures)
	return rep
