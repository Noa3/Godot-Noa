@tool
class_name RibbonBuilder
extends RefCounted
## Builds the mesh of a ribbon that lies on the ground: tyre tracks, skid marks, drag marks, a painted line.
## It has no dependency on the rest of the kit, only on Godot: you give it points, it gives you mesh arrays.
##
## What it does that a row of single decals cannot:
##   - The points are smoothed into a curve (Catmull-Rom), so a bend is round and not a chain of kinks.
##   - Neighboring pieces share their edge row, so there are no gaps and no overlaps.
##   - The texture runs by the travelled length (V = meters / tile length), so it never jumps.
##   - Every vertex is put on the ground through a callable you give it (usually a ray cast), so the ribbon
##     follows bumps and slopes. A small lift (done in the shader, growing with the distance) stops the flicker.
##   - Width, strength, skid and softness can change from point to point.
##
## Vertex colour of the mesh: R = skid (0..1), G = raised edge (0..1), A = strength. The material
## ([RibbonMaterial]) reads them.

## Rows of vertices that make a mesh: [member cross] + 1 vertices per row.
class Data:
	extends RefCounted
	var cross := 2
	var rows := 0
	## The vertices are stored relative to this point (the mesh sits there in the world), which keeps the numbers small
	## far from the world's center and saves a pass over all vertices when the mesh is built.
	var origin := Vector3.ZERO
	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var tangents := PackedFloat32Array()
	var uvs := PackedVector2Array()
	var colors := PackedColorArray()
	## Meters travelled at each row.
	var dists := PackedFloat32Array()

	func _init(cross_segments: int = 2) -> void:
		cross = maxi(cross_segments, 1)

	func clear() -> void:
		rows = 0
		vertices.clear()
		normals.clear()
		tangents.clear()
		uvs.clear()
		colors.clear()
		dists.clear()

	## Append the rows of [param other] (same [member cross]).
	func append(other: Data) -> void:
		rows += other.rows
		vertices.append_array(other.vertices)
		normals.append_array(other.normals)
		tangents.append_array(other.tangents)
		uvs.append_array(other.uvs)
		colors.append_array(other.colors)
		dists.append_array(other.dists)

	## Copy one row of [param other] to the end (same [member cross] and [member origin]).
	func append_row_from(other: Data, row: int) -> void:
		var stride := cross + 1
		var a := row * stride
		vertices.append_array(other.vertices.slice(a, a + stride))
		normals.append_array(other.normals.slice(a, a + stride))
		tangents.append_array(other.tangents.slice(a * 4, (a + stride) * 4))
		uvs.append_array(other.uvs.slice(a, a + stride))
		colors.append_array(other.colors.slice(a, a + stride))
		dists.append(other.dists[row])
		rows += 1

	static var _index_cache := {}

	## The indices of [param row_count] rows with [param cross_segments] quads across (cached).
	static func indices_for(row_count: int, cross_segments: int) -> PackedInt32Array:
		var key := row_count * 64 + cross_segments
		if _index_cache.has(key):
			return _index_cache[key]
		var indices := PackedInt32Array()
		var stride := cross_segments + 1
		indices.resize((row_count - 1) * cross_segments * 6)
		var k := 0
		for r in range(row_count - 1):
			for j in range(cross_segments):
				var a := r * stride + j
				var c := a + stride
				indices[k] = a
				indices[k + 1] = c
				indices[k + 2] = c + 1
				indices[k + 3] = a
				indices[k + 4] = c + 1
				indices[k + 5] = a + 1
				k += 6
		if _index_cache.size() > 256:
			_index_cache.clear()
		_index_cache[key] = indices
		return indices

	## Mesh arrays. The vertices are relative to [member origin]: put the mesh instance there.
	func to_arrays() -> Array:
		var arrays := []
		arrays.resize(Mesh.ARRAY_MAX)
		if rows < 2:
			return arrays
		arrays[Mesh.ARRAY_VERTEX] = vertices
		arrays[Mesh.ARRAY_NORMAL] = normals
		arrays[Mesh.ARRAY_TANGENT] = tangents
		arrays[Mesh.ARRAY_COLOR] = colors
		arrays[Mesh.ARRAY_TEX_UV] = uvs
		arrays[Mesh.ARRAY_INDEX] = indices_for(rows, cross)
		return arrays

	## Set the alpha of the rows by [param fade]: Callable(distance: float) -> float, multiplied into the strength.
	func fade_alpha(fade: Callable) -> void:
		var stride := cross + 1
		for r in range(rows):
			var f: float = fade.call(dists[r])
			for j in range(stride):
				var c := colors[r * stride + j]
				c.a *= f
				colors[r * stride + j] = c


# --- curve ------------------------------------------------------------------------------

## Point of the Catmull-Rom curve that runs through [param p1] (t = 0) and [param p2] (t = 1).
static func catmull(p0: Vector3, p1: Vector3, p2: Vector3, p3: Vector3, t: float) -> Vector3:
	var t2 := t * t
	var t3 := t2 * t
	return 0.5 * ((2.0 * p1) + (p2 - p0) * t + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2 + (3.0 * p1 - p0 - 3.0 * p2 + p3) * t3)


## Direction of that curve (not normalized).
static func catmull_tangent(p0: Vector3, p1: Vector3, p2: Vector3, p3: Vector3, t: float) -> Vector3:
	var t2 := t * t
	return 0.5 * ((p2 - p0) + 2.0 * (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t + 3.0 * (3.0 * p1 - p0 - 3.0 * p2 + p3) * t2)


## The points smoothed to a polyline that still runs through every one of them.
## [param subdivisions] new points between two points.
static func smooth(points: PackedVector3Array, subdivisions: int = 4) -> PackedVector3Array:
	var out := PackedVector3Array()
	var n := points.size()
	if n < 3 or subdivisions < 1:
		return points.duplicate()
	for s in range(n - 1):
		var p0 := points[s - 1] if s > 0 else 2.0 * points[0] - points[1]
		var p3 := points[s + 2] if s + 2 < n else 2.0 * points[n - 1] - points[n - 2]
		for k in range(subdivisions):
			out.append(catmull(p0, points[s], points[s + 1], p3, float(k) / subdivisions))
	out.append(points[n - 1])
	return out


## Turning of the path at [param p1] seen from above, in 1/meter (0 = straight).
static func curvature(p0: Vector3, p1: Vector3, p2: Vector3) -> float:
	var a := Vector2(p1.x - p0.x, p1.z - p0.z)
	var b := Vector2(p2.x - p1.x, p2.z - p1.z)
	var la := a.length()
	var lb := b.length()
	if la < 1e-4 or lb < 1e-4:
		return 0.0
	var chord := Vector2(p2.x - p0.x, p2.z - p0.z).length()
	# Menger curvature: 4 * area / (a * b * c).
	var area2 := absf(a.x * b.y - a.y * b.x)
	return 2.0 * area2 / (la * lb * maxf(chord, 1e-4))


# --- rows ---------------------------------------------------------------------------------

## Add one row of vertices to [param data]. The center is the point of the curve through [param p1] and [param p2]
## at [param t]; [param p0] and [param p3] are the neighbors. [param ground] is a Callable(point: Vector3) ->
## Dictionary with "position" and "normal" (empty = no ground there: the vertex stays where it is).
## [param half_width] is already limited to the curve's bend by the caller (see [method limit_width]).
static func add_row(data: Data, p0: Vector3, p1: Vector3, p2: Vector3, p3: Vector3, t: float, dist: float, half_width: float, tile_length: float, strength: float, skid: float, raised: float, ground: Callable, per_vertex_ground: bool = false) -> void:
	var center := catmull(p0, p1, p2, p3, t)
	var tangent := catmull_tangent(p0, p1, p2, p3, t)
	var hit: Dictionary = ground.call(center) if ground.is_valid() else {}
	var up := Vector3.UP
	if not hit.is_empty():
		up = hit["normal"]
	var along := tangent - up * tangent.dot(up)
	if along.length_squared() < 1e-10:
		along = p2 - p1 - up * (p2 - p1).dot(up)
	if along.length_squared() < 1e-10:
		along = Vector3.FORWARD
	along = along.normalized()
	var right := along.cross(up).normalized()
	var stride := data.cross + 1
	for j in range(stride):
		var u := float(j) / data.cross
		var offset := right * ((u * 2.0 - 1.0) * half_width)
		var flat := center + offset
		var position := flat
		var normal := up
		if per_vertex_ground and not (j == data.cross / 2 and data.cross % 2 == 0):
			var found: Dictionary = ground.call(flat) if ground.is_valid() else {}
			if not found.is_empty():
				position = found["position"]
				normal = found["normal"]
			elif not hit.is_empty():
				position = flat + up * (hit["position"] - center).dot(up)
		elif not hit.is_empty():
			# One ray per row: the sides lie in the plane of the ground at the middle (a track is narrow).
			var base: Vector3 = hit["position"]
			position = flat
			position.y = base.y - (offset.x * up.x + offset.z * up.z) / maxf(up.y, 0.2)
		data.vertices.append(position - data.origin)
		data.normals.append(normal)
		data.uvs.append(Vector2(u, dist / maxf(tile_length, 1e-3)))
		data.colors.append(Color(skid, raised, 0.0, strength))
		# The tangent of the normal map points to +U (across); the sign of the binormal puts +Y of the map against the travel.
		data.tangents.append_array(PackedFloat32Array([right.x, right.y, right.z, -1.0]))
	data.dists.append(dist)
	data.rows += 1


## The half width at a bend: the inner edge of a ribbon must not reach the center of the curve, or it folds over.
static func limit_width(half_width: float, curvature_value: float) -> float:
	if curvature_value < 1e-4:
		return half_width
	return minf(half_width, 0.85 / curvature_value)
