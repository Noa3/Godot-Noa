@tool
class_name LevelOps
extends RefCounted
## Editing operations on a LevelMesh. Every function changes the mesh in place and keeps it closed
## (watertight) when it was closed before. Face and vertex numbers of faces that were not touched stay
## the same, new faces are appended at the end.


static func _unique(ids: Array) -> Array:
	var seen := {}
	var out: Array = []
	for id: int in ids:
		if not seen.has(id):
			seen[id] = true
			out.append(id)
	return out


static func translate_vertices(m: LevelMesh, vertices: PackedInt32Array, delta: Vector3) -> void:
	for v in vertices:
		m.positions[v] += delta
	m.emit_changed()


static func flip_faces(m: LevelMesh, selected: Array) -> void:
	for f: int in _unique(selected):
		var loop: PackedInt32Array = m.faces[f]
		var reversed := PackedInt32Array()
		for i in range(loop.size() - 1, -1, -1):
			reversed.append(loop[i])
		m.faces[f] = reversed
	m.emit_changed()


static func delete_faces(m: LevelMesh, selected: Array) -> void:
	m.remove_faces(selected)
	m.compact()
	m.emit_changed()


## Pushes the selected faces out by offset (a vector, usually the face normal times a distance) and
## closes the gap to the rest of the mesh with new side faces. Faces that touch each other move
## together as one block. Returns the moved faces (their numbers do not change).
static func extrude(m: LevelMesh, selected: Array, offset: Vector3) -> Array:
	var faces := _unique(selected)
	if faces.is_empty():
		return faces
	var in_selection := {}
	for f: int in faces:
		var loop: PackedInt32Array = m.faces[f]
		for i in loop.size():
			in_selection[LevelMesh.dkey(loop[i], loop[(i + 1) % loop.size()])] = true
	var borders: Array = []
	for f: int in faces:
		var loop: PackedInt32Array = m.faces[f]
		for i in loop.size():
			var a := loop[i]
			var b := loop[(i + 1) % loop.size()]
			if not in_selection.has(LevelMesh.dkey(b, a)):
				borders.append([a, b, f])
	var moved := {}
	for f: int in faces:
		for v in m.faces[f]:
			if not moved.has(v):
				moved[v] = m.add_vertex(m.positions[v] + offset)
	for f: int in faces:
		var out := PackedInt32Array()
		for v in m.faces[f]:
			out.append(moved[v])
		m.faces[f] = out
	for border in borders:
		var side := m.add_face(PackedInt32Array([border[0], border[1], moved[border[1]], moved[border[0]]]), 0, border[2])
		m.face_smooth[side] = 0
	m.emit_changed()
	return faces


## Shrinks every selected face towards its middle by amount (in meters, measured along the surface)
## and fills the ring between the old and the new outline with faces. Returns the inner faces
## (their numbers do not change).
static func inset(m: LevelMesh, selected: Array, amount: float) -> Array:
	var faces := _unique(selected)
	for f: int in faces:
		var loop: PackedInt32Array = m.faces[f]
		var count := loop.size()
		var n := m.face_normal(f)
		var centre := m.face_center(f)
		var limit := INF
		for i in count:
			var a := m.positions[loop[i]]
			var b := m.positions[loop[(i + 1) % count]]
			var edge := (b - a).normalized()
			var inward := n.cross(edge)
			limit = minf(limit, (centre - a).dot(inward))
		var width := clampf(amount, 0.0, maxf(0.0, limit * 0.95))
		var inner := PackedInt32Array()
		for i in count:
			var prev := m.positions[loop[(i + count - 1) % count]]
			var p := m.positions[loop[i]]
			var next := m.positions[loop[(i + 1) % count]]
			var in0 := n.cross((p - prev).normalized())
			var in1 := n.cross((next - p).normalized())
			var miter := (in0 + in1) / maxf(0.2, 1.0 + in0.dot(in1))
			inner.append(m.add_vertex(p + miter * width))
		for i in count:
			var j := (i + 1) % count
			var ring := m.add_face(PackedInt32Array([loop[i], loop[j], inner[j], inner[i]]), 0, f)
			m.face_smooth[ring] = 0
		m.faces[f] = inner
	m.emit_changed()
	return faces


## Splits each selected face into one quad per corner (a corner, the middle of both edges and the middle
## of the face). Neighbours get the new edge points so no gaps appear. Returns the new faces.
static func subdivide(m: LevelMesh, selected: Array) -> Array:
	var faces := _unique(selected)
	var mids := {}
	for f: int in faces:
		var loop: PackedInt32Array = m.faces[f]
		for i in loop.size():
			var a := loop[i]
			var b := loop[(i + 1) % loop.size()]
			var key := LevelMesh.edge_key(a, b)
			if not mids.has(key):
				mids[key] = m.add_vertex((m.positions[a] + m.positions[b]) * 0.5)
	var chosen := {}
	for f: int in faces:
		chosen[f] = true
	var result: Array = []
	var original_count := m.faces.size()
	for f in original_count:
		var loop: PackedInt32Array = m.faces[f]
		var count := loop.size()
		if chosen.has(f):
			var centre := m.add_vertex(m.face_center(f))
			var edge_mid := PackedInt32Array()
			for i in count:
				edge_mid.append(mids[LevelMesh.edge_key(loop[i], loop[(i + 1) % count])])
			for i in count:
				var quad := PackedInt32Array([loop[i], edge_mid[i], centre, edge_mid[(i + count - 1) % count]])
				if i == 0:
					m.faces[f] = quad
					result.append(f)
				else:
					result.append(m.add_face(quad, 0, f))
		else:
			var out := PackedInt32Array()
			var touched := false
			for i in count:
				out.append(loop[i])
				var key := LevelMesh.edge_key(loop[i], loop[(i + 1) % count])
				if mids.has(key):
					out.append(mids[key])
					touched = true
			if touched:
				m.faces[f] = out
	m.emit_changed()
	return result


## Cuts a ring around quads: starts at the edge a-b, follows the opposite edges through every quad
## and adds a new vertex on each of them at the fraction t (from the first corner of the ring).
## Neighbours that are not quads get the new vertex, too. Returns the new edges as Vector2i pairs,
## empty when the edge is not part of a quad.
static func loop_cut(m: LevelMesh, a: int, b: int, t := 0.5) -> Array:
	var edge_faces := m.edge_face_map()
	if not edge_faces.has(LevelMesh.edge_key(a, b)):
		return []
	var oriented := {} # edge key -> [from, to]
	var ring := {} # face -> [from1, to1, from2, to2, case_b]
	var stack: Array = [[a, b]]
	while not stack.is_empty():
		var edge: Array = stack.pop_back()
		var key := LevelMesh.edge_key(edge[0], edge[1])
		if oriented.has(key):
			continue
		oriented[key] = edge
		for f: int in edge_faces[key]:
			var loop: PackedInt32Array = m.faces[f]
			if ring.has(f) or loop.size() != 4:
				continue
			for i in 4:
				var u := loop[i]
				var w := loop[(i + 1) % 4]
				var behind := loop[(i + 3) % 4]
				var ahead := loop[(i + 2) % 4]
				var forward: bool = u == edge[0] and w == edge[1]
				var backward: bool = u == edge[1] and w == edge[0]
				if not forward and not backward:
					continue
				var opposite: Array = [behind, ahead] if forward else [ahead, behind]
				ring[f] = [edge[0], edge[1], opposite[0], opposite[1], backward]
				stack.append(opposite)
				break
	if ring.is_empty():
		return []
	var mid := {}
	for key: int in oriented:
		var edge: Array = oriented[key]
		mid[key] = m.add_vertex(m.positions[edge[0]].lerp(m.positions[edge[1]], t))
	var cuts: Array = []
	for f in m.faces.size():
		if ring.has(f):
			continue
		var loop: PackedInt32Array = m.faces[f]
		var out := PackedInt32Array()
		var touched := false
		for i in loop.size():
			out.append(loop[i])
			var key := LevelMesh.edge_key(loop[i], loop[(i + 1) % loop.size()])
			if mid.has(key):
				out.append(mid[key])
				touched = true
		if touched:
			m.faces[f] = out
	for f: int in ring:
		var info: Array = ring[f]
		var m1: int = mid[LevelMesh.edge_key(info[0], info[1])]
		var m2: int = mid[LevelMesh.edge_key(info[2], info[3])]
		var q1: PackedInt32Array
		var q2: PackedInt32Array
		if not info[4]:
			q1 = PackedInt32Array([info[0], m1, m2, info[2]])
			q2 = PackedInt32Array([m1, info[1], info[3], m2])
		else:
			q1 = PackedInt32Array([info[0], info[2], m2, m1])
			q2 = PackedInt32Array([m1, m2, info[3], info[1]])
		m.faces[f] = q1
		m.add_face(q2, 0, f)
		cuts.append(Vector2i(m1, m2))
	m.emit_changed()
	return cuts


## Replaces the first corner v of a face with the given corners.
static func _replace(m: LevelMesh, f: int, v: int, with: Array) -> void:
	var loop: PackedInt32Array = m.faces[f]
	var out := PackedInt32Array()
	var done := false
	for c in loop:
		if c == v and not done:
			done = true
			for w: int in with:
				out.append(w)
		else:
			out.append(c)
	m.faces[f] = out


static func _next_of(m: LevelMesh, f: int, v: int) -> int:
	var loop: PackedInt32Array = m.faces[f]
	return loop[(loop.find(v) + 1) % loop.size()]


static func _prev_of(m: LevelMesh, f: int, v: int) -> int:
	var loop: PackedInt32Array = m.faces[f]
	return loop[(loop.find(v) + loop.size() - 1) % loop.size()]


## The faces around vertex corner, in order, from the one across the edge to start on one side up to the one
## that touches `stop` on the other. Returns an empty array when the mesh is open or not a manifold there.
static func _fan(m: LevelMesh, dmap: Dictionary, v: int, first_face: int, stop: int, forward: bool) -> Array:
	var chain: Array = [first_face]
	var current := first_face
	for guard in 64:
		var q := _prev_of(m, current, v) if forward else _next_of(m, current, v)
		if q == stop:
			return chain
		var key := LevelMesh.dkey(v, q) if forward else LevelMesh.dkey(q, v)
		if not dmap.has(key):
			return []
		current = dmap[key]
		if chain.has(current):
			return []
		chain.append(current)
	return []


## Cuts the sharp edge a-b off with a flat strip. width is measured along the edges that leave a and b
## (for a box edge that is the width of the strip on each side). Works on closed edges between two faces.
## Returns the strip's face number, or -1 when the edge cannot be bevelled.
static func bevel_edge(m: LevelMesh, a: int, b: int, width: float) -> int:
	var dmap := m.directed_edge_map()
	var f1: int = dmap.get(LevelMesh.dkey(a, b), -1) # has a -> b
	var f2: int = dmap.get(LevelMesh.dkey(b, a), -1) # has b -> a
	if f1 < 0 or f2 < 0 or f1 == f2 or width <= 0.0:
		return -1
	var pa1 := _prev_of(m, f1, a)
	var pb1 := _next_of(m, f1, b)
	var pa2 := _next_of(m, f2, a)
	var pb2 := _prev_of(m, f2, b)
	var fan_a := _fan(m, dmap, a, dmap.get(LevelMesh.dkey(a, pa1), -1), pa2, true)
	var fan_b := _fan(m, dmap, b, dmap.get(LevelMesh.dkey(pb1, b), -1), pb2, false)
	if fan_a.is_empty() or fan_b.is_empty() or fan_a.has(f1) or fan_a.has(f2) or fan_b.has(f1) or fan_b.has(f2):
		return -1
	var pos := m.positions
	var limit := minf(minf((pos[pa1] - pos[a]).length(), (pos[pa2] - pos[a]).length()),
			minf((pos[pb1] - pos[b]).length(), (pos[pb2] - pos[b]).length())) * 0.49
	var w := minf(width, limit)
	if w <= 1e-6:
		return -1
	var a1 := m.add_vertex(pos[a] + (pos[pa1] - pos[a]).normalized() * w)
	var a2 := m.add_vertex(pos[a] + (pos[pa2] - pos[a]).normalized() * w)
	var b1 := m.add_vertex(pos[b] + (pos[pb1] - pos[b]).normalized() * w)
	var b2 := m.add_vertex(pos[b] + (pos[pb2] - pos[b]).normalized() * w)
	_replace(m, f1, a, [a1])
	_replace(m, f1, b, [b1])
	_replace(m, f2, a, [a2])
	_replace(m, f2, b, [b2])
	if fan_a.size() == 1:
		_replace(m, fan_a[0], a, [a2, a1])
	else:
		_replace(m, fan_a[0], a, [a, a1])
		_replace(m, fan_a[fan_a.size() - 1], a, [a2, a])
		m.add_face(PackedInt32Array([a1, a, a2]), 0, fan_a[0])
	if fan_b.size() == 1:
		_replace(m, fan_b[0], b, [b1, b2])
	else:
		_replace(m, fan_b[0], b, [b1, b])
		_replace(m, fan_b[fan_b.size() - 1], b, [b, b2])
		m.add_face(PackedInt32Array([b, b1, b2]), 0, fan_b[0])
	var strip := m.add_face(PackedInt32Array([b1, a1, a2, b2]), 0, f1)
	m.face_smooth[strip] = 0
	return strip


## Bevels several edges one after the other (edges are Vector2i pairs of vertex numbers). An edge that
## was used up by an earlier bevel is skipped. Returns the new strip faces.
static func bevel_edges(m: LevelMesh, edges: Array, width: float) -> Array:
	var strips: Array = []
	for edge: Vector2i in edges:
		var dmap := m.directed_edge_map()
		if not (dmap.has(LevelMesh.dkey(edge.x, edge.y)) and dmap.has(LevelMesh.dkey(edge.y, edge.x))):
			continue
		var strip := bevel_edge(m, edge.x, edge.y, width)
		if strip >= 0:
			strips.append(strip)
	m.emit_changed()
	return strips


## Joins vertices closer than distance and removes faces that collapsed. Returns the number of vertices
## that were merged.
static func weld(m: LevelMesh, distance: float) -> int:
	var cell := maxf(distance, 1e-6)
	var grid := {}
	var rep := PackedInt32Array()
	rep.resize(m.positions.size())
	var merged := 0
	for i in m.positions.size():
		var p := m.positions[i]
		var c := Vector3i((p / cell).floor())
		var found := -1
		for dx in range(-1, 2):
			for dy in range(-1, 2):
				for dz in range(-1, 2):
					var key := Vector3i(c.x + dx, c.y + dy, c.z + dz)
					if grid.has(key):
						for j: int in grid[key]:
							if found < 0 and m.positions[j].distance_to(p) <= distance:
								found = j
		if found >= 0:
			rep[i] = found
			merged += 1
		else:
			rep[i] = i
			if grid.has(c):
				grid[c].append(i)
			else:
				grid[c] = [i]
	if merged == 0:
		return 0
	var dead: Array = []
	for f in m.faces.size():
		var out := PackedInt32Array()
		for v in m.faces[f]:
			var r := rep[v]
			if out.is_empty() or out[out.size() - 1] != r:
				out.append(r)
		while out.size() > 1 and out[0] == out[out.size() - 1]:
			out.remove_at(out.size() - 1)
		if out.size() < 3:
			dead.append(f)
		m.faces[f] = out
	m.remove_faces(dead)
	m.compact()
	m.emit_changed()
	return merged
