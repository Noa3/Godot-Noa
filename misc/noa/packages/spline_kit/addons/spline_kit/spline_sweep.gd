class_name SplineSweep
extends RefCounted
## Sweeps a [SplineProfile] along a list of frames and returns the mesh arrays, one per surface number.
## Used by [SplineMesh3D]; it works on plain data, so it can be tested and used without a node.


## The vertices of one surface number (material slot).
class Surface:
	extends RefCounted
	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var tangents := PackedFloat32Array()
	var uvs := PackedVector2Array()
	var indices := PackedInt32Array()

	## The arrays for [method ArrayMesh.add_surface_from_arrays].
	func to_arrays() -> Array:
		var arrays := []
		arrays.resize(Mesh.ARRAY_MAX)
		arrays[Mesh.ARRAY_VERTEX] = vertices
		arrays[Mesh.ARRAY_NORMAL] = normals
		arrays[Mesh.ARRAY_TANGENT] = tangents
		arrays[Mesh.ARRAY_TEX_UV] = uvs
		arrays[Mesh.ARRAY_INDEX] = indices
		return arrays

	## Two triangles. The winding is chosen so that they face the side the vertex normals point to
	## (Godot's front faces are clockwise).
	func quad(a0: int, b0: int, b1: int, a1: int) -> void:
		triangle(a0, b0, b1)
		triangle(a0, b1, a1)

	func triangle(a: int, b: int, c: int) -> void:
		var face := (vertices[b] - vertices[a]).cross(vertices[c] - vertices[a])
		if face.length_squared() < 1e-14:
			return
		if face.dot(normals[a] + normals[b] + normals[c]) > 0.0:
			indices.append_array(PackedInt32Array([a, c, b]))
		else:
			indices.append_array(PackedInt32Array([a, b, c]))


## [param frames]: one Transform3D per ring (x right, y up, -z forward, as [method Curve3D.sample_baked_with_rotation] gives them).
## [param distances]: the distance of every ring along the curve, in meters.
## [param width_scale] and [param height_scale]: one factor per ring for the profile's x and y (empty means 1).
## [param settings] keys: closed_loop (bool, the last ring joins the first), uv_scale (Vector2: meters per texture repeat
## along the curve in x, repeats across the profile in y), offset (Vector2: shift of the profile), ground
## (a [SplineGround]) and to_world (the Transform3D from the frames' space to world space) for profile points that
## are draped onto the ground.
## Returns an Array with one [Surface] per surface number of the profile (empty surfaces have no indices),
## or an empty Array when there is nothing to build.
static func sweep(profile: SplineProfile, frames: Array[Transform3D], distances: PackedFloat32Array, width_scale: PackedFloat32Array, height_scale: PackedFloat32Array, settings: Dictionary) -> Array:
	var rings := frames.size()
	var edges := profile.get_edge_count()
	if rings < 2 or edges == 0:
		return []
	var surfaces: Array = []
	for i in profile.get_surface_count():
		surfaces.push_back(Surface.new())
	var closed_loop: bool = settings.get("closed_loop", false)
	var uv_scale: Vector2 = settings.get("uv_scale", Vector2.ONE)
	var offset: Vector2 = settings.get("offset", Vector2.ZERO)
	var ground: SplineGround = settings.get("ground", null)
	var to_world: Transform3D = settings.get("to_world", Transform3D.IDENTITY)
	var from_world := to_world.affine_inverse()
	var drape := ground != null and ground.is_active() and profile.has_conform()
	var pts := profile.points
	var count := pts.size()

	# 2D normal and the v range of every edge. v restarts at 0 whenever the surface number changes.
	var edge_normal := PackedVector2Array()
	var edge_v0 := PackedFloat32Array()
	var edge_v1 := PackedFloat32Array()
	var run_of := PackedInt32Array()
	var run_lengths := PackedFloat32Array()
	var cumulative := 0.0
	var run := 0
	for e in edges:
		var d := pts[(e + 1) % count] - pts[e]
		var length := d.length()
		edge_normal.push_back(Vector2(-d.y, d.x) / length if length > 1e-9 else Vector2.UP)
		if e > 0 and profile.get_edge_surface(e) != profile.get_edge_surface(e - 1):
			run_lengths.push_back(cumulative)
			run += 1
			cumulative = 0.0
		edge_v0.push_back(cumulative)
		cumulative += length
		edge_v1.push_back(cumulative)
		run_of.push_back(run)
	run_lengths.push_back(cumulative)

	# Vertices of every surface per ring: 2 per edge of that surface, in edge order.
	var slot := PackedInt32Array()
	var per_ring := PackedInt32Array()
	per_ring.resize(surfaces.size())
	for e in edges:
		var s := profile.get_edge_surface(e)
		slot.push_back(per_ring[s])
		per_ring[s] += 2

	var ring_count := rings + (1 if closed_loop else 0)
	var wrap_distance := 0.0
	if closed_loop:
		wrap_distance = distances[rings - 1] + frames[rings - 1].origin.distance_to(frames[0].origin)
	for r in ring_count:
		var index := r % rings
		var frame := frames[index]
		var ws := width_scale[index] if width_scale.size() > index else 1.0
		var hs := height_scale[index] if height_scale.size() > index else 1.0
		var right := frame.basis.x.normalized()
		var up := frame.basis.y.normalized()
		var forward := -frame.basis.z.normalized()
		var u := (wrap_distance if r == rings else distances[index]) / maxf(uv_scale.x, 0.0001)
		for e in edges:
			var surface: Surface = surfaces[profile.get_edge_surface(e)]
			var edge_dir := pts[(e + 1) % count] - pts[e]
			var d3 := right * edge_dir.x + up * edge_dir.y
			for end in 2:
				var p := pts[(e + end) % count]
				var n2 := edge_normal[e]
				if profile.smooth:
					var other := -1
					if end == 0 and (profile.closed or e > 0):
						other = (e - 1 + edges) % edges
					elif end == 1 and (profile.closed or e < edges - 1):
						other = (e + 1) % edges
					if other >= 0:
						n2 = (n2 + edge_normal[other]).normalized()
				var normal := (right * n2.x + up * n2.y).normalized()
				var w := -1.0 if normal.cross(forward).dot(d3) < 0.0 else 1.0
				var v := (edge_v0[e] if end == 0 else edge_v1[e]) / maxf(run_lengths[run_of[e]], 0.0001)
				var position := frame.origin + right * ((p.x + offset.x) * ws) + up * ((p.y + offset.y) * hs)
				if drape and profile.is_conform((e + end) % count):
					var world := to_world * position
					var h := ground.height_at(world)
					if not is_nan(h):
						world.y = h + profile.conform_offset
						position = from_world * world
				surface.vertices.push_back(position)
				surface.normals.push_back(normal)
				surface.tangents.append_array(PackedFloat32Array([forward.x, forward.y, forward.z, w]))
				surface.uvs.push_back(Vector2(u, v * uv_scale.y))
	if drape:
		_normals_from_geometry(profile, surfaces, ring_count, edges, per_ring, slot, closed_loop)
	for r in range(1, ring_count):
		for e in edges:
			var s := profile.get_edge_surface(e)
			var a := (r - 1) * per_ring[s] + slot[e]
			var b := r * per_ring[s] + slot[e]
			(surfaces[s] as Surface).quad(a, a + 1, b + 1, b)

	# End caps of a closed profile on an open curve.
	if profile.closed and profile.cap_ends and not closed_loop:
		var cap_surface: Surface = surfaces[profile.cap_surface]
		_cap(profile, cap_surface, frames[0], width_scale[0] if width_scale.size() > 0 else 1.0, height_scale[0] if height_scale.size() > 0 else 1.0, false, offset)
		var last := rings - 1
		_cap(profile, cap_surface, frames[last], width_scale[last] if width_scale.size() > last else 1.0, height_scale[last] if height_scale.size() > last else 1.0, true, offset)
	return surfaces


# Edges with a draped point have a shape the profile does not know: take their normals from the real vertices
# (edge direction across, ring to ring direction along). The normal points to the left of the walking direction.
static func _normals_from_geometry(profile: SplineProfile, surfaces: Array, ring_count: int, edges: int, per_ring: PackedInt32Array, slot: PackedInt32Array, closed_loop: bool) -> void:
	var count := profile.points.size()
	for e in edges:
		if not (profile.is_conform(e) or profile.is_conform((e + 1) % count)):
			continue
		var s := profile.get_edge_surface(e)
		var surface: Surface = surfaces[s]
		for end in 2:
			for r in ring_count:
				var prev_ring := (r - 1 + ring_count) % ring_count if closed_loop else maxi(r - 1, 0)
				var next_ring := (r + 1) % ring_count if closed_loop else mini(r + 1, ring_count - 1)
				var i := r * per_ring[s] + slot[e] + end
				var along := surface.vertices[next_ring * per_ring[s] + slot[e] + end] - surface.vertices[prev_ring * per_ring[s] + slot[e] + end]
				var across := surface.vertices[r * per_ring[s] + slot[e] + 1] - surface.vertices[r * per_ring[s] + slot[e]]
				var n := across.cross(along)
				if n.length_squared() > 1e-12:
					surface.normals[i] = n.normalized()


static func _cap(profile: SplineProfile, surface: Surface, frame: Transform3D, ws: float, hs: float, at_end: bool, offset: Vector2) -> void:
	var triangles := Geometry2D.triangulate_polygon(profile.points)
	if triangles.is_empty():
		return
	var right := frame.basis.x.normalized()
	var up := frame.basis.y.normalized()
	var forward := -frame.basis.z.normalized()
	var normal := forward if at_end else -forward
	var base := surface.vertices.size()
	for p in profile.points:
		surface.vertices.push_back(frame.origin + right * ((p.x + offset.x) * ws) + up * ((p.y + offset.y) * hs))
		surface.normals.push_back(normal)
		surface.tangents.append_array(PackedFloat32Array([right.x, right.y, right.z, 1.0]))
		surface.uvs.push_back(Vector2(p.x, -p.y))
	for t in range(0, triangles.size(), 3):
		surface.triangle(base + triangles[t], base + triangles[t + 1], base + triangles[t + 2])
