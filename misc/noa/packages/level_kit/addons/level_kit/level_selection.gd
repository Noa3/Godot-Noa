@tool
class_name LevelSelection
extends RefCounted
## What is selected on a LevelMesh while it is edited: vertices, edges or faces, depending on the mode.

enum Mode { VERTEX, EDGE, FACE }

var mode: Mode = Mode.FACE
var vertices := {} ## vertex number -> true
var edges := {} ## LevelMesh.edge_key -> true
var faces := {} ## face number -> true
## The face picked last; its texture settings are shown in the panel.
var active_face := -1


func clear() -> void:
	vertices.clear()
	edges.clear()
	faces.clear()
	active_face = -1


func is_empty() -> bool:
	return vertices.is_empty() and edges.is_empty() and faces.is_empty()


func count() -> int:
	match mode:
		Mode.VERTEX:
			return vertices.size()
		Mode.EDGE:
			return edges.size()
	return faces.size()


## Drops everything that does not exist (any more) in the mesh.
func sanitize(m: LevelMesh) -> void:
	for v: int in vertices.keys():
		if v >= m.positions.size():
			vertices.erase(v)
	for key: int in edges.keys():
		if (key >> 32) >= m.positions.size() or (key & 0xFFFFFFFF) >= m.positions.size():
			edges.erase(key)
	for f: int in faces.keys():
		if f >= m.faces.size():
			faces.erase(f)
	if active_face >= m.faces.size() or not faces.has(active_face):
		active_face = faces.keys()[0] if not faces.is_empty() else -1


func set_element(id: Variant, add: bool, toggle: bool) -> void:
	var store := _store()
	var key: int = id
	if toggle and store.has(key):
		store.erase(key)
		return
	if not add and not toggle:
		clear()
		store = _store()
	store[key] = true
	if mode == Mode.FACE:
		active_face = key


func _store() -> Dictionary:
	match mode:
		Mode.VERTEX:
			return vertices
		Mode.EDGE:
			return edges
	return faces


func face_list() -> Array:
	return faces.keys()


func edge_list() -> Array:
	var out: Array = []
	for key: int in edges:
		out.append(Vector2i(key >> 32, key & 0xFFFFFFFF))
	return out


## The vertices that move when the selection moves.
func moving_vertices(m: LevelMesh) -> PackedInt32Array:
	var seen := {}
	match mode:
		Mode.VERTEX:
			for v: int in vertices:
				seen[v] = true
		Mode.EDGE:
			for key: int in edges:
				seen[key >> 32] = true
				seen[key & 0xFFFFFFFF] = true
		Mode.FACE:
			for f: int in faces:
				if f < m.faces.size():
					for v in m.faces[f]:
						seen[v] = true
	var out := PackedInt32Array()
	for v: int in seen:
		out.append(v)
	return out


## The middle of the moving vertices.
func pivot(m: LevelMesh) -> Vector3:
	var ids := moving_vertices(m)
	if ids.is_empty():
		return Vector3.ZERO
	var sum := Vector3.ZERO
	for v in ids:
		sum += m.positions[v]
	return sum / ids.size()


## The average normal of the selected faces.
func average_normal(m: LevelMesh) -> Vector3:
	var n := Vector3.ZERO
	for f: int in faces:
		if f < m.faces.size():
			n += m.face_normal_vector(f)
	return n.normalized() if n.length_squared() > 1e-12 else Vector3.UP


func select_all(m: LevelMesh) -> void:
	clear()
	match mode:
		Mode.VERTEX:
			for v in m.positions.size():
				vertices[v] = true
		Mode.EDGE:
			for e: Vector2i in m.unique_edges():
				edges[LevelMesh.edge_key(e.x, e.y)] = true
		Mode.FACE:
			for f in m.faces.size():
				faces[f] = true
			active_face = 0 if m.faces.size() > 0 else -1


func invert(m: LevelMesh) -> void:
	var old_vertices := vertices.duplicate()
	var old_edges := edges.duplicate()
	var old_faces := faces.duplicate()
	clear()
	match mode:
		Mode.VERTEX:
			for v in m.positions.size():
				if not old_vertices.has(v):
					vertices[v] = true
		Mode.EDGE:
			for e: Vector2i in m.unique_edges():
				var key := LevelMesh.edge_key(e.x, e.y)
				if not old_edges.has(key):
					edges[key] = true
		Mode.FACE:
			for f in m.faces.size():
				if not old_faces.has(f):
					faces[f] = true
			active_face = faces.keys()[0] if not faces.is_empty() else -1


## Adds everything that touches the selection (faces sharing an edge, edges sharing a vertex, vertices on
## an edge).
func grow(m: LevelMesh) -> void:
	match mode:
		Mode.FACE:
			var edge_faces := m.edge_face_map()
			var add := {}
			for f: int in faces:
				var loop: PackedInt32Array = m.faces[f]
				for i in loop.size():
					for other: int in edge_faces[LevelMesh.edge_key(loop[i], loop[(i + 1) % loop.size()])]:
						add[other] = true
			for f: int in add:
				faces[f] = true
		Mode.EDGE:
			var touched := {}
			for key: int in edges:
				touched[key >> 32] = true
				touched[key & 0xFFFFFFFF] = true
			for e: Vector2i in m.unique_edges():
				if touched.has(e.x) or touched.has(e.y):
					edges[LevelMesh.edge_key(e.x, e.y)] = true
		Mode.VERTEX:
			var add := {}
			for e: Vector2i in m.unique_edges():
				if vertices.has(e.x) or vertices.has(e.y):
					add[e.x] = true
					add[e.y] = true
			for v: int in add:
				vertices[v] = true


## Changes the mode and carries the selection over: faces become their vertices or edges, vertices and
## edges become the faces and edges they completely surround.
func switch_mode(new_mode: Mode, m: LevelMesh) -> void:
	if new_mode == mode:
		return
	var verts := moving_vertices(m)
	var old_mode := mode
	var old_faces := faces.duplicate()
	var old_edges := edges.duplicate()
	var old_vertices := vertices.duplicate()
	clear()
	mode = new_mode
	match new_mode:
		Mode.VERTEX:
			for v in verts:
				vertices[v] = true
		Mode.EDGE:
			if old_mode == Mode.FACE:
				for f: int in old_faces:
					var loop: PackedInt32Array = m.faces[f]
					for i in loop.size():
						edges[LevelMesh.edge_key(loop[i], loop[(i + 1) % loop.size()])] = true
			else:
				for e: Vector2i in m.unique_edges():
					if old_vertices.has(e.x) and old_vertices.has(e.y):
						edges[LevelMesh.edge_key(e.x, e.y)] = true
		Mode.FACE:
			for f in m.faces.size():
				var loop: PackedInt32Array = m.faces[f]
				var all := true
				for i in loop.size():
					if old_mode == Mode.EDGE:
						all = all and old_edges.has(LevelMesh.edge_key(loop[i], loop[(i + 1) % loop.size()]))
					else:
						all = all and old_vertices.has(loop[i])
				if all and not (old_mode == Mode.EDGE and old_edges.is_empty()) and not (old_mode == Mode.VERTEX and old_vertices.is_empty()):
					faces[f] = true
			active_face = faces.keys()[0] if not faces.is_empty() else -1
