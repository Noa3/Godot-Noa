class_name FractureTool
extends RefCounted
## Cuts a closed mesh into pieces, once, in the editor (or at load time for generated shapes).
##
## The pieces are the cells of a 3D Voronoi diagram: scatter points ("sites") inside the mesh, and
## each piece is the part of the mesh that is nearer to its site than to any other site. That gives
## the irregular, convex-ish shards of broken stone, glass and wood. The cut faces are closed with
## new triangles (the "inside" of each piece).
##
## Works for closed meshes (every edge shared by two triangles) without tunnels through them.
## Pieces of a concave mesh can be concave; their collision shape is the convex hull then.

enum Pattern {
	## Pieces about the same size everywhere.
	EVEN,
	## Small pieces near [param focus], large ones far from it: a wall that shatters where it is hit.
	CLUSTERED,
}

const EPSILON := 1e-5
const MERGE := 1e-4

## Warnings of the last [method fracture] call (open mesh, a cut face that could not be closed).
static var last_warnings: PackedStringArray = PackedStringArray()


## Cuts [param source] into about [param piece_count] pieces.
static func fracture(source: Mesh, piece_count: int, rng_seed := 0, pattern := Pattern.EVEN, focus := Vector3.ZERO, focus_strength := 0.7) -> FractureData:
	last_warnings = PackedStringArray()
	var soup := _read_triangles(source)
	if soup.positions.is_empty():
		last_warnings.append("The mesh has no triangles.")
		return null
	piece_count = clampi(piece_count, 2, 400)
	var rng := RandomNumberGenerator.new()
	rng.seed = rng_seed
	var sites := _make_sites(soup, piece_count, rng, pattern, focus, focus_strength)
	if sites.size() < 2:
		last_warnings.append("Could not place sites inside the mesh. Is it closed?")
		return null

	var data := FractureData.new()
	data.bounds = soup.bounds
	for s in source.get_surface_count():
		data.outer_materials.append(source.surface_get_material(s))
	var cells: Array[Cell] = []
	var planes: Array = []  # per site: [normals, offsets, other sites]
	for i in sites.size():
		var cell_planes := _cell_planes(sites, i)
		planes.append(cell_planes)
		cells.append(_cut_outside(soup, cell_planes))
	_close_cut_faces(soup, sites, planes, cells)
	# The pieces, and which site each came from (to map the bonds).
	var piece_of_site := {}
	for i in cells.size():
		if cells[i].is_empty():
			continue
		piece_of_site[i] = data.piece_origins.size()
		_add_piece(data, cells[i])
	var best := {}
	for i in cells.size():
		if not piece_of_site.has(i):
			continue
		for other in cells[i].cap_areas:
			if piece_of_site.has(other) and i < other:
				best[Vector2i(piece_of_site[i], piece_of_site[other])] = cells[i].cap_areas[other]
	for key in best:
		data.bond_a.append(key.x)
		data.bond_b.append(key.y)
		data.bond_areas.append(best[key])
	return data


class Soup extends RefCounted:
	var positions := PackedVector3Array()   # 3 per triangle
	var normals := PackedVector3Array()
	var uvs := PackedVector2Array()
	var surfaces := PackedInt32Array()      # one per triangle
	var bounds := AABB()


class Cell extends RefCounted:
	var outer_vertices: Array[PackedVector3Array] = []  # per source surface: 3 per triangle
	var outer_normals: Array[PackedVector3Array] = []
	var outer_uvs: Array[PackedVector2Array] = []
	var inner_vertices := PackedVector3Array()
	var inner_normals := PackedVector3Array()
	var inner_uvs := PackedVector2Array()
	var cap_areas := {}  # site index of the neighbour -> area of the shared face

	func is_empty() -> bool:
		if not inner_vertices.is_empty():
			return false
		for list in outer_vertices:
			if not list.is_empty():
				return false
		return true


# ---- reading the mesh ----------------------------------------------------------------------------

static func _read_triangles(source: Mesh) -> Soup:
	var soup := Soup.new()
	var have_bounds := false
	for s in source.get_surface_count():
		if source is ArrayMesh and (source as ArrayMesh).surface_get_primitive_type(s) != Mesh.PRIMITIVE_TRIANGLES:
			continue
		var arrays := source.surface_get_arrays(s)
		var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		if vertices.is_empty():
			continue
		var normals = arrays[Mesh.ARRAY_NORMAL]
		var uvs = arrays[Mesh.ARRAY_TEX_UV]
		var indices = arrays[Mesh.ARRAY_INDEX]
		var corner_count: int = vertices.size() if indices == null or indices.is_empty() else indices.size()
		for c in range(0, corner_count - 2, 3):
			var ids := [c, c + 1, c + 2]
			if indices != null and not indices.is_empty():
				ids = [indices[c], indices[c + 1], indices[c + 2]]
			var a: Vector3 = vertices[ids[0]]
			var b: Vector3 = vertices[ids[1]]
			var d: Vector3 = vertices[ids[2]]
			# Godot's front faces are clockwise, so the outward normal is (d - a) x (b - a).
			var face_normal := (d - a).cross(b - a)
			if face_normal.length_squared() < 1e-14:
				continue
			face_normal = face_normal.normalized()
			for k in 3:
				var id: int = ids[k]
				soup.positions.append(vertices[id])
				soup.normals.append(normals[id] if normals != null and not normals.is_empty() else face_normal)
				soup.uvs.append(uvs[id] if uvs != null and not uvs.is_empty() else Vector2.ZERO)
			soup.surfaces.append(s)
			for p in [a, b, d]:
				if not have_bounds:
					soup.bounds = AABB(p, Vector3.ZERO)
					have_bounds = true
				else:
					soup.bounds = soup.bounds.expand(p)
	return soup


# ---- sites -----------------------------------------------------------------------------------------

static func _make_sites(soup: Soup, count: int, rng: RandomNumberGenerator, pattern: Pattern, focus: Vector3, focus_strength: float) -> PackedVector3Array:
	var box := soup.bounds
	var sites := PackedVector3Array()
	var spacing := pow(maxf(box.get_volume(), 1e-9) / count, 1.0 / 3.0)
	# Thin things (a wall) have a tiny box volume per piece; do not let the spacing exceed the extents.
	spacing = minf(spacing, box.size.length() * 0.5)
	var min_distance := spacing * 0.6
	var reach := maxf(box.size.length() * 0.5, 1e-3)
	var failures := 0
	var attempts := 0
	while sites.size() < count and attempts < count * 400:
		attempts += 1
		var p := box.position + Vector3(rng.randf(), rng.randf(), rng.randf()) * box.size
		var distance_limit := min_distance
		if pattern == Pattern.CLUSTERED:
			var w := clampf(1.0 - p.distance_to(focus) / reach, 0.0, 1.0)
			# Near the focus the pieces get smaller, far away larger.
			distance_limit *= lerpf(1.0, lerpf(1.8, 0.45, w), focus_strength)
		if not _inside(soup, p):
			continue
		var too_close := false
		for q in sites:
			if q.distance_squared_to(p) < distance_limit * distance_limit:
				too_close = true
				break
		if too_close:
			failures += 1
			if failures > count * 12:
				min_distance *= 0.85
				failures = 0
			continue
		sites.append(p)
	return sites


## True when the point is inside the closed mesh (odd number of surface crossings along a ray).
static func _inside(soup: Soup, point: Vector3) -> bool:
	var direction := Vector3(0.5773, 0.3203, 0.7517).normalized()
	var hits := 0
	for t in range(0, soup.positions.size(), 3):
		if Geometry3D.ray_intersects_triangle(point, direction, soup.positions[t], soup.positions[t + 1], soup.positions[t + 2]) != null:
			hits += 1
	return hits % 2 == 1


# ---- cutting -----------------------------------------------------------------------------------------

## A convex polygon with an attribute per vertex.
class Polygon extends RefCounted:
	var p := PackedVector3Array()
	var n := PackedVector3Array()
	var uv := PackedVector2Array()

	func push(position: Vector3, normal: Vector3, coord: Vector2) -> void:
		p.append(position)
		n.append(normal)
		uv.append(coord)


## The planes of the cell of site [param index]: the points nearer to it than to every other site.
## Returns [normals, offsets, other sites], nearest site first.
static func _cell_planes(sites: PackedVector3Array, index: int) -> Array:
	var site := sites[index]
	var order: Array = []
	for j in sites.size():
		if j != index:
			order.append([site.distance_squared_to(sites[j]), j])
	order.sort_custom(func(a, b): return a[0] < b[0])
	var normals: Array[Vector3] = []
	var offsets: Array[float] = []
	var others: Array[int] = []
	for entry in order:
		var j: int = entry[1]
		var normal := (sites[j] - site).normalized()
		normals.append(normal)
		offsets.append(normal.dot((site + sites[j]) * 0.5))
		others.append(j)
	return [normals, offsets, others]


## The outside of the mesh that lies in one cell: every triangle cut by the cell's planes.
static func _cut_outside(soup: Soup, cell_planes: Array) -> Cell:
	var plane_normals: Array[Vector3] = cell_planes[0]
	var plane_offsets: Array[float] = cell_planes[1]
	var surface_count := 0
	for s in soup.surfaces:
		surface_count = maxi(surface_count, s + 1)
	var cell := Cell.new()
	for s in surface_count:
		cell.outer_vertices.append(PackedVector3Array())
		cell.outer_normals.append(PackedVector3Array())
		cell.outer_uvs.append(PackedVector2Array())
	for t in soup.surfaces.size():
		var polygon := Polygon.new()
		for k in 3:
			polygon.push(soup.positions[t * 3 + k], soup.normals[t * 3 + k], soup.uvs[t * 3 + k])
		for plane in plane_normals.size():
			polygon = _clip(polygon, plane_normals[plane], plane_offsets[plane])
			if polygon == null:
				break
		if polygon == null:
			continue
		var surface := soup.surfaces[t]
		for k in range(1, polygon.p.size() - 1):
			for corner in [0, k, k + 1]:
				cell.outer_vertices[surface].append(polygon.p[corner])
				cell.outer_normals[surface].append(polygon.n[corner])
				cell.outer_uvs[surface].append(polygon.uv[corner])
	return cell


## Keeps the part of [param polygon] with normal . p <= offset. Returns null when nothing is left.
static func _clip(polygon: Polygon, normal: Vector3, offset: float) -> Polygon:
	var count := polygon.p.size()
	var distances := PackedFloat32Array()
	distances.resize(count)
	var outside_count := 0
	var inside_count := 0
	for k in count:
		var d := normal.dot(polygon.p[k]) - offset
		distances[k] = d
		if d > EPSILON:
			outside_count += 1
		else:
			inside_count += 1
	if outside_count == 0:
		return polygon
	if inside_count == 0:
		return null
	var result := Polygon.new()
	for k in count:
		var next := (k + 1) % count
		var dc := distances[k]
		var dn := distances[next]
		var cur_in := dc <= EPSILON
		var next_in := dn <= EPSILON
		if cur_in:
			result.push(polygon.p[k], polygon.n[k], polygon.uv[k])
		if cur_in != next_in:
			# The edge crosses the plane; a vertex on the plane is its own crossing.
			if absf(dc) <= EPSILON or absf(dn) <= EPSILON:
				continue
			var t := dc / (dc - dn)
			result.push(polygon.p[k].lerp(polygon.p[next], t), polygon.n[k].lerp(polygon.n[next], t).normalized(), polygon.uv[k].lerp(polygon.uv[next], t))
	if result.p.size() < 3:
		return null
	return result


## Fills the cut faces: for every pair of cells that touch, the shared face (a convex polygon on the
## plane between the two sites) cut to the inside of the mesh. Both pieces get the triangles.
static func _close_cut_faces(soup: Soup, sites: PackedVector3Array, planes: Array, cells: Array[Cell]) -> void:
	var reach := soup.bounds.size.length() * 2.0 + 1.0
	for i in sites.size():
		var normals: Array[Vector3] = planes[i][0]
		var offsets: Array[float] = planes[i][1]
		var others: Array[int] = planes[i][2]
		for k in others.size():
			var j: int = others[k]
			if j < i:
				continue
			var normal := normals[k]
			var axis_u := _any_perpendicular(normal)
			var axis_v := normal.cross(axis_u)
			var centre := normal * offsets[k] + (sites[i] + sites[j]) * 0.5 - normal * normal.dot((sites[i] + sites[j]) * 0.5)
			# A big square on the plane, cut by the other planes of cell i.
			var face := Polygon.new()
			for corner in [Vector2(-1, -1), Vector2(-1, 1), Vector2(1, 1), Vector2(1, -1)]:
				face.push(centre + (axis_u * corner.x + axis_v * corner.y) * reach, normal, Vector2.ZERO)
			for m in others.size():
				if m == k:
					continue
				face = _clip(face, normals[m], offsets[m])
				if face == null:
					break
			if face == null:
				continue
			var face_2d := PackedVector2Array()
			for p in face.p:
				face_2d.append(Vector2(p.dot(axis_u), p.dot(axis_v)))
			var parts := _inside_mesh_part(soup, normal, offsets[k], axis_u, axis_v, face_2d)
			var area := 0.0
			for part in parts:
				area += _fill_part(cells[i], cells[j], part, normal, offsets[k], axis_u, axis_v)
			if area > 1e-8:
				cells[i].cap_areas[j] = area
				cells[j].cap_areas[i] = area


static func _any_perpendicular(normal: Vector3) -> Vector3:
	var reference := Vector3.UP if absf(normal.dot(Vector3.UP)) < 0.9 else Vector3.RIGHT
	return normal.cross(reference).normalized()


## The part of the 2D polygon [param face] that lies inside the mesh: the face is cut with the
## outline of the mesh's cross-section at the plane. Returns a list of polygons.
static func _inside_mesh_part(soup: Soup, normal: Vector3, offset: float, axis_u: Vector3, axis_v: Vector3, face: PackedVector2Array) -> Array:
	var segments: Array = []
	for t in range(0, soup.positions.size(), 3):
		var a := soup.positions[t]
		var b := soup.positions[t + 1]
		var c := soup.positions[t + 2]
		var da := normal.dot(a) - offset
		var db := normal.dot(b) - offset
		var dc := normal.dot(c) - offset
		var above := [da >= 0.0, db >= 0.0, dc >= 0.0]
		if above[0] == above[1] and above[1] == above[2]:
			continue
		var points: Array[Vector3] = []
		var verts := [a, b, c]
		var dist := [da, db, dc]
		for e in 3:
			var f := (e + 1) % 3
			if above[e] != above[f]:
				points.append(_edge_crossing(verts[e], dist[e], verts[f], dist[f]))
		if points.size() == 2 and points[0] != points[1]:
			segments.append([points[0], points[1]])
	var loops := _chain(segments)
	var result: Array = []
	var clean_face := face
	if Geometry2D.is_polygon_clockwise(clean_face):
		clean_face.reverse()
	for loop in loops:
		var flat := PackedVector2Array()
		for p in loop:
			flat.append(Vector2(p.dot(axis_u), p.dot(axis_v)))
		if Geometry2D.is_polygon_clockwise(flat):
			flat.reverse()
		for polygon in Geometry2D.intersect_polygons(clean_face, flat):
			if Geometry2D.is_polygon_clockwise(polygon):
				last_warnings.append("A cut face has a hole (a tunnel in the mesh); the hole is filled.")
				continue
			result.append(polygon)
	return result


## The point where an edge crosses the plane. The end points are put in a fixed order first, so that the
## two triangles that share the edge get exactly the same point.
static func _edge_crossing(p: Vector3, dp: float, q: Vector3, dq: float) -> Vector3:
	if p.x > q.x or (p.x == q.x and (p.y > q.y or (p.y == q.y and p.z > q.z))):
		return q.lerp(p, dq / (dq - dp))
	return p.lerp(q, dp / (dp - dq))


## Joins segments end to end into closed outlines. Open chains are dropped with a warning.
static func _chain(segments: Array) -> Array[PackedVector3Array]:
	var loops: Array[PackedVector3Array] = []
	# Every end point (exact position) -> the segments that end there.
	var at := {}
	for k in segments.size():
		for end in 2:
			var key: Vector3 = segments[k][end]
			if not at.has(key):
				at[key] = []
			at[key].append(k)
	var used := PackedByteArray()
	used.resize(segments.size())
	for start in segments.size():
		if used[start] == 1:
			continue
		used[start] = 1
		var loop := PackedVector3Array([segments[start][0]])
		var end: Vector3 = segments[start][1]
		var closed := false
		while true:
			if end == loop[0]:
				closed = true
				break
			loop.append(end)
			var next := -1
			for k in at.get(end, []):
				if used[k] == 0:
					next = k
					break
			if next < 0:
				break
			used[next] = 1
			end = segments[next][1] if segments[next][0] == end else segments[next][0]
		if closed and loop.size() >= 3:
			loops.append(loop)
		else:
			last_warnings.append("The mesh is not closed: a cross-section does not close.")
	return loops


## Triangulates one 2D part of a cut face and adds the triangles to both pieces (normal outward for
## [param first], reversed for [param second]). Returns the area.
static func _fill_part(first: Cell, second: Cell, part: PackedVector2Array, normal: Vector3, offset: float, axis_u: Vector3, axis_v: Vector3) -> float:
	var triangles := Geometry2D.triangulate_polygon(part)
	if triangles.is_empty():
		last_warnings.append("A cut face could not be triangulated.")
		return 0.0
	var area := 0.0
	for k in range(0, triangles.size(), 3):
		var corners: Array[Vector3] = []
		var coords: Array[Vector2] = []
		for m in 3:
			var q := part[triangles[k + m]]
			corners.append(axis_u * q.x + axis_v * q.y + normal * offset)
			coords.append(q)
		# Godot's front faces are clockwise: the outward normal is (c - a) x (b - a).
		if (corners[2] - corners[0]).cross(corners[1] - corners[0]).dot(normal) < 0.0:
			corners.reverse()
			coords.reverse()
		area += 0.5 * (corners[2] - corners[0]).cross(corners[1] - corners[0]).length()
		for m in 3:
			first.inner_vertices.append(corners[m])
			first.inner_normals.append(normal)
			first.inner_uvs.append(coords[m])
		# The neighbour sees the same face from the other side: opposite winding and normal.
		for m in [0, 2, 1]:
			second.inner_vertices.append(corners[m])
			second.inner_normals.append(-normal)
			second.inner_uvs.append(coords[m])
	return area


# ---- turning a cell into a piece -----------------------------------------------------------------

static func _add_piece(data: FractureData, cell: Cell) -> void:
	# Volume and centroid from tetrahedra against the origin.
	var volume := 0.0
	var weighted := Vector3.ZERO
	var all_vertices: Array[PackedVector3Array] = []
	for s in cell.outer_vertices.size():
		all_vertices.append(cell.outer_vertices[s])
	all_vertices.append(cell.inner_vertices)
	for list in all_vertices:
		for t in range(0, list.size(), 3):
			var a := list[t]
			var b := list[t + 1]
			var c := list[t + 2]
			var v := -a.dot(b.cross(c)) / 6.0  # clockwise triangles: the sign is flipped
			volume += v
			weighted += v * (a + b + c) * 0.25
	var origin := weighted / volume if absf(volume) > 1e-12 else Vector3.ZERO
	var mesh := ArrayMesh.new()
	var surface_sources := PackedInt32Array()
	var bounds := AABB()
	var have_bounds := false
	var hull_points := {}
	var parts: Array = []
	for s in cell.outer_vertices.size():
		if not cell.outer_vertices[s].is_empty():
			parts.append([s, cell.outer_vertices[s], cell.outer_normals[s], cell.outer_uvs[s]])
	if not cell.inner_vertices.is_empty():
		parts.append([-1, cell.inner_vertices, cell.inner_normals, cell.inner_uvs])
	for part in parts:
		var vertices := PackedVector3Array()
		for p: Vector3 in part[1]:
			var local := p - origin
			vertices.append(local)
			hull_points[Vector3i((local * 1000.0).round())] = local
			if not have_bounds:
				bounds = AABB(p, Vector3.ZERO)
				have_bounds = true
			else:
				bounds = bounds.expand(p)
		var arrays := []
		arrays.resize(Mesh.ARRAY_MAX)
		arrays[Mesh.ARRAY_VERTEX] = vertices
		arrays[Mesh.ARRAY_NORMAL] = part[2]
		arrays[Mesh.ARRAY_TEX_UV] = part[3]
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
		surface_sources.append(part[0])
	var shape := ConvexPolygonShape3D.new()
	shape.points = PackedVector3Array(hull_points.values())
	data.piece_origins.append(origin)
	data.piece_volumes.append(absf(volume))
	data.piece_bounds.append(bounds)
	data.piece_meshes.append(mesh)
	data.piece_surface_sources.append(surface_sources)
	data.piece_shapes.append(shape)
