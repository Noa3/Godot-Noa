@tool
class_name LevelEditSession
extends RefCounted
## The state of editing one block: which block, what is selected, and the handle drag in progress. The
## operations live here so they can be run (and tested) without the editor's windows.

signal changed ## the selection or the mesh changed: redraw

var block: LevelBlock3D
var selection := LevelSelection.new()
var object_mode := true ## true: the block is edited as a node, not as a mesh
var snap_step := 0.0 ## meters, 0 turns snapping off
## Called with (action name, before snapshot, after snapshot) after every change so the plugin can make an undo step.
var record: Callable

var _drag := {}


func sub_object_mode() -> bool:
	return not object_mode and block != null and block.level_mesh != null


func mesh() -> LevelMesh:
	return block.level_mesh if block != null else null


func set_mode(mode: int) -> void:
	var m := mesh()
	if mode < 0:
		object_mode = true
		selection.clear()
	else:
		object_mode = false
		if m != null:
			selection.switch_mode(mode as LevelSelection.Mode, m)
		else:
			selection.mode = mode as LevelSelection.Mode
	changed.emit()


# ---- selecting ----

## Selects what is under a click. Returns true when something was hit.
func click(camera: Camera3D, pos: Vector2, add: bool, toggle: bool) -> bool:
	var m := mesh()
	if m == null:
		return false
	var xform := block.global_transform
	var hit := false
	match selection.mode:
		LevelSelection.Mode.VERTEX:
			var v := LevelPick.vertex(m, camera, xform, pos)
			if v >= 0:
				selection.set_element(v, add, toggle)
				hit = true
		LevelSelection.Mode.EDGE:
			var e := LevelPick.edge(m, camera, xform, pos)
			if e.x >= 0:
				selection.set_element(LevelMesh.edge_key(e.x, e.y), add, toggle)
				hit = true
		LevelSelection.Mode.FACE:
			var f := LevelPick.face(m, camera, xform, pos)
			if f >= 0:
				selection.set_element(f, add, toggle)
				hit = true
	if not hit and not add and not toggle:
		selection.clear()
	changed.emit()
	return hit


func box_select(camera: Camera3D, rect: Rect2, add: bool) -> void:
	var m := mesh()
	if m == null:
		return
	if not add:
		selection.clear()
	for id: int in LevelPick.in_rect(m, camera, block.global_transform, rect, selection.mode):
		match selection.mode:
			LevelSelection.Mode.VERTEX:
				selection.vertices[id] = true
			LevelSelection.Mode.EDGE:
				selection.edges[id] = true
			LevelSelection.Mode.FACE:
				selection.faces[id] = true
				selection.active_face = id
	changed.emit()


# ---- moving with the handles ----

func begin_drag(m: LevelMesh) -> void:
	var ids := selection.moving_vertices(m)
	var start := {}
	for v in ids:
		start[v] = m.positions[v]
	_drag = {"before": m.snapshot(), "ids": ids, "start": start, "pivot": selection.pivot(m), "t0": NAN}


## Moves the selection along axis (in the block's space) so it follows the mouse ray (origin, direction in
## the block's space).
func drag_to(m: LevelMesh, axis: Vector3, origin: Vector3, direction: Vector3) -> void:
	if _drag.is_empty():
		return
	var t := closest_on_axis(_drag["pivot"], axis, origin, direction)
	if is_nan(t):
		return
	if is_nan(_drag["t0"]):
		_drag["t0"] = t
	var amount: float = t - _drag["t0"]
	if snap_step > 0.0:
		amount = snappedf(amount, snap_step)
	var delta := axis * amount
	var start: Dictionary = _drag["start"]
	for v: int in _drag["ids"]:
		m.positions[v] = start[v] + delta
	m.emit_changed()


func end_drag(target: LevelBlock3D, cancel: bool) -> void:
	if _drag.is_empty():
		return
	var m := target.level_mesh
	var before: Dictionary = _drag["before"]
	_drag = {}
	if cancel:
		m.restore(before)
		return
	var after := m.snapshot()
	if after["positions"] != before["positions"] and record.is_valid():
		record.call("Move Level Mesh Elements", before, after)


## The parameter t of the point pivot + t * axis that is closest to the line origin + s * direction.
## NAN when the lines are parallel.
static func closest_on_axis(pivot: Vector3, axis: Vector3, origin: Vector3, direction: Vector3) -> float:
	var w0 := pivot - origin
	var b := axis.dot(direction)
	var c := direction.dot(direction)
	var d := axis.dot(w0)
	var e := direction.dot(w0)
	var denominator := axis.dot(axis) * c - b * b
	if absf(denominator) < 1e-8:
		return NAN
	return (b * e - c * d) / denominator


# ---- operations ----

## Runs fn on the mesh and records the change for undo. fn may return the new selection as
## {"faces": [...], "edges": [Vector2i...]} or null to keep it.
func run(label: String, fn: Callable) -> bool:
	var m := mesh()
	if m == null:
		return false
	var before := m.snapshot()
	var result: Variant = fn.call(m)
	if result is Dictionary:
		var keep_mode := selection.mode
		selection.clear()
		selection.mode = keep_mode
		for f: int in result.get("faces", []):
			selection.faces[f] = true
			selection.active_face = f
		for e: Vector2i in result.get("edges", []):
			selection.edges[LevelMesh.edge_key(e.x, e.y)] = true
	selection.sanitize(m)
	var after := m.snapshot()
	if record.is_valid():
		record.call(label, before, after)
	changed.emit()
	return true


func extrude(amount: float, individually: bool) -> bool:
	if selection.faces.is_empty():
		return false
	return run("Extrude Faces", func(m: LevelMesh) -> Variant:
		var faces := selection.face_list()
		if individually:
			for f: int in faces:
				LevelOps.extrude(m, [f], m.face_normal(f) * amount)
		else:
			LevelOps.extrude(m, faces, selection.average_normal(m) * amount)
		return null)


func inset(amount: float) -> bool:
	if selection.faces.is_empty():
		return false
	return run("Inset Faces", func(m: LevelMesh) -> Variant:
		LevelOps.inset(m, selection.face_list(), amount)
		return null)


func bevel(width: float) -> bool:
	if selection.edges.is_empty():
		return false
	return run("Bevel Edges", func(m: LevelMesh) -> Variant:
		LevelOps.bevel_edges(m, selection.edge_list(), width)
		return {})


func loop_cut(fraction: float) -> bool:
	if selection.edges.is_empty():
		return false
	return run("Loop Cut", func(m: LevelMesh) -> Variant:
		var e: Vector2i = selection.edge_list()[0]
		return {"edges": LevelOps.loop_cut(m, e.x, e.y, fraction)})


func subdivide() -> bool:
	if selection.faces.is_empty():
		return false
	return run("Subdivide Faces", func(m: LevelMesh) -> Variant:
		return {"faces": LevelOps.subdivide(m, selection.face_list())})


func delete_selected() -> bool:
	var targets := _faces_of_selection()
	if targets.is_empty():
		return false
	return run("Delete Faces", func(m: LevelMesh) -> Variant:
		LevelOps.delete_faces(m, targets)
		return {})


func flip() -> bool:
	var targets := _faces_of_selection()
	if targets.is_empty():
		return false
	return run("Flip Faces", func(m: LevelMesh) -> Variant:
		LevelOps.flip_faces(m, targets)
		return null)


func weld(distance: float) -> bool:
	return run("Weld Vertices", func(m: LevelMesh) -> Variant:
		LevelOps.weld(m, distance)
		return {})


func move_by(delta: Vector3) -> bool:
	if selection.is_empty():
		return false
	return run("Move Level Mesh Elements", func(m: LevelMesh) -> Variant:
		LevelOps.translate_vertices(m, selection.moving_vertices(m), delta)
		return null)


## The faces the selection stands for: the selected faces, or the faces that use the selected vertices or
## edges (every corner of the face selected).
func _faces_of_selection() -> Array:
	var m := mesh()
	if m == null:
		return []
	if selection.mode == LevelSelection.Mode.FACE:
		return selection.face_list()
	var out: Array = []
	for f in m.faces.size():
		var loop: PackedInt32Array = m.faces[f]
		var all := true
		for i in loop.size():
			if selection.mode == LevelSelection.Mode.VERTEX:
				all = all and selection.vertices.has(loop[i])
			else:
				all = all and selection.edges.has(LevelMesh.edge_key(loop[i], loop[(i + 1) % loop.size()]))
		if all:
			out.append(f)
	return out


# ---- surface ----

func set_material_slot(slot: int) -> bool:
	if selection.faces.is_empty():
		return false
	return run("Set Face Material", func(m: LevelMesh) -> Variant:
		for f: int in selection.faces:
			m.face_material[f] = slot
		return null)


## Sets texture placement on the selected faces. Only the keys present in `values` change:
## "offset" (Vector2), "scale" (Vector2), "rotation" (degrees), "mode" (LevelMesh.UV_*), "smooth" (int).
func set_surface(values: Dictionary) -> bool:
	if selection.faces.is_empty():
		return false
	return run("Set Face Texture", func(m: LevelMesh) -> Variant:
		for f: int in selection.faces:
			if values.has("offset"):
				m.face_uv_offset[f] = values["offset"]
			if values.has("scale"):
				m.face_uv_scale[f] = values["scale"]
			if values.has("rotation"):
				m.face_uv_rotation[f] = values["rotation"]
			if values.has("mode"):
				m.face_uv_mode[f] = values["mode"]
			if values.has("smooth"):
				m.face_smooth[f] = values["smooth"]
		return null)


func fit_texture() -> bool:
	if selection.faces.is_empty():
		return false
	return run("Fit Texture to Face", func(m: LevelMesh) -> Variant:
		for f: int in selection.faces:
			LevelUV.fit(m, f)
		return null)


func reset_texture() -> bool:
	if selection.faces.is_empty():
		return false
	return run("Reset Face Texture", func(m: LevelMesh) -> Variant:
		for f: int in selection.faces:
			LevelUV.reset(m, f)
		return null)


## Copies material and texture placement of the active face to the other selected faces.
func copy_from_active() -> bool:
	if selection.faces.size() < 2 or selection.active_face < 0:
		return false
	return run("Copy Face Texture", func(m: LevelMesh) -> Variant:
		for f: int in selection.faces:
			if f != selection.active_face:
				LevelUV.copy_placement(m, selection.active_face, f)
				m.face_material[f] = m.face_material[selection.active_face]
		return null)
