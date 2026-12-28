class_name SoftShapes
extends RefCounted
## Closed meshes for soft objects. Every vertex is shared by all the triangles that meet there, also
## across the seams, so that the physics engine sees one closed surface (the engine's own sphere and
## torus meshes repeat the seam vertices with tiny differences, which opens a hole for the pressure).
## Triangles are clockwise seen from outside, the way Godot wants them.


## A sphere with a pole at the top and at the bottom.
static func sphere(radius: float, rings: int, segments: int) -> ArrayMesh:
	rings = maxi(rings, 3)
	segments = maxi(segments, 3)
	var vertices := PackedVector3Array()
	var uvs := PackedVector2Array()
	vertices.append(Vector3(0.0, radius, 0.0))
	uvs.append(Vector2(0.5, 0.0))
	for r in range(1, rings):
		var polar := PI * float(r) / rings
		for s in segments:
			var azimuth := TAU * float(s) / segments
			vertices.append(Vector3(sin(polar) * cos(azimuth), cos(polar), sin(polar) * sin(azimuth)) * radius)
			uvs.append(Vector2(float(s) / segments, float(r) / rings))
	vertices.append(Vector3(0.0, -radius, 0.0))
	uvs.append(Vector2(0.5, 1.0))
	var bottom := vertices.size() - 1
	var indices := PackedInt32Array()
	for s in segments:
		_tri(indices, 0, 1 + (s + 1) % segments, 1 + s)
	for r in range(rings - 2):
		var a := 1 + r * segments
		var b := 1 + (r + 1) * segments
		for s in segments:
			var s2 := (s + 1) % segments
			_quad(indices, a + s, a + s2, b + s2, b + s)
	var last := 1 + (rings - 2) * segments
	for s in segments:
		_tri(indices, bottom, last + s, last + (s + 1) % segments)
	return _finish(vertices, uvs, indices)


## A torus: [param major] is the distance from the centre to the middle of the tube, [param minor] the
## radius of the tube.
static func torus(major: float, minor: float, rings: int, tube_segments: int) -> ArrayMesh:
	rings = maxi(rings, 3)
	tube_segments = maxi(tube_segments, 3)
	var vertices := PackedVector3Array()
	var uvs := PackedVector2Array()
	for r in rings:
		var a := TAU * float(r) / rings
		var center := Vector3(cos(a), 0.0, sin(a)) * major
		var outward := Vector3(cos(a), 0.0, sin(a))
		for t in tube_segments:
			var b := TAU * float(t) / tube_segments
			vertices.append(center + (outward * cos(b) + Vector3.UP * sin(b)) * minor)
			uvs.append(Vector2(float(r) / rings, float(t) / tube_segments))
	var indices := PackedInt32Array()
	for r in rings:
		var r2 := (r + 1) % rings
		for t in tube_segments:
			var t2 := (t + 1) % tube_segments
			_quad(indices, r * tube_segments + t, r2 * tube_segments + t, r2 * tube_segments + t2, r * tube_segments + t2)
	return _finish(vertices, uvs, indices)


## A box made of [param cells] cells along its longest side, with sharp edges. Vertices on edges and
## corners are shared between the faces.
static func box(size: Vector3, cells: int) -> ArrayMesh:
	var longest := maxf(size.x, maxf(size.y, size.z))
	var nx := maxi(1, int(round(cells * size.x / longest)))
	var ny := maxi(1, int(round(cells * size.y / longest)))
	var nz := maxi(1, int(round(cells * size.z / longest)))
	var vertices := PackedVector3Array()
	var uvs := PackedVector2Array()
	var lookup := {}
	var indices := PackedInt32Array()
	var half := size * 0.5
	# Face: origin corner, u axis, v axis, cell counts.
	var faces := [
		[Vector3(-half.x, -half.y, half.z), Vector3(size.x, 0, 0), Vector3(0, size.y, 0), nx, ny],
		[Vector3(half.x, -half.y, -half.z), Vector3(-size.x, 0, 0), Vector3(0, size.y, 0), nx, ny],
		[Vector3(half.x, -half.y, half.z), Vector3(0, 0, -size.z), Vector3(0, size.y, 0), nz, ny],
		[Vector3(-half.x, -half.y, -half.z), Vector3(0, 0, size.z), Vector3(0, size.y, 0), nz, ny],
		[Vector3(-half.x, half.y, half.z), Vector3(size.x, 0, 0), Vector3(0, 0, -size.z), nx, nz],
		[Vector3(-half.x, -half.y, -half.z), Vector3(size.x, 0, 0), Vector3(0, 0, size.z), nx, nz],
	]
	for face: Array in faces:
		var origin: Vector3 = face[0]
		var u_axis: Vector3 = face[1]
		var v_axis: Vector3 = face[2]
		var cu: int = face[3]
		var cv: int = face[4]
		var grid := PackedInt32Array()
		for j in cv + 1:
			for i in cu + 1:
				var p := origin + u_axis * (float(i) / cu) + v_axis * (float(j) / cv)
				var key := Vector3i((p * 100000.0).round())
				if not lookup.has(key):
					lookup[key] = vertices.size()
					vertices.append(p)
					uvs.append(Vector2(float(i) / cu, float(j) / cv))
				grid.append(lookup[key])
		for j in cv:
			for i in cu:
				var a := grid[j * (cu + 1) + i]
				var b := grid[j * (cu + 1) + i + 1]
				var c := grid[(j + 1) * (cu + 1) + i + 1]
				var d := grid[(j + 1) * (cu + 1) + i]
				_quad(indices, a, b, c, d)
	return _finish(vertices, uvs, indices)


static func _tri(indices: PackedInt32Array, a: int, b: int, c: int) -> void:
	indices.append(a)
	indices.append(b)
	indices.append(c)


static func _quad(indices: PackedInt32Array, a: int, b: int, c: int, d: int) -> void:
	_tri(indices, a, b, c)
	_tri(indices, a, c, d)


## Orients the triangles clockwise seen from outside (checked with the signed volume), computes smooth
## normals and returns the mesh.
static func _finish(vertices: PackedVector3Array, uvs: PackedVector2Array, indices: PackedInt32Array) -> ArrayMesh:
	var volume := 0.0
	for i in range(0, indices.size(), 3):
		volume += vertices[indices[i]].dot(vertices[indices[i + 1]].cross(vertices[indices[i + 2]]))
	# Counter-clockwise outward triangles give a positive volume; Godot wants the opposite.
	if volume > 0.0:
		for i in range(0, indices.size(), 3):
			var t := indices[i + 1]
			indices[i + 1] = indices[i + 2]
			indices[i + 2] = t
	var normals := PackedVector3Array()
	normals.resize(vertices.size())
	for i in range(0, indices.size(), 3):
		var a := vertices[indices[i]]
		var b := vertices[indices[i + 1]]
		var c := vertices[indices[i + 2]]
		# Clockwise from outside: the cross product of the edges points outward when taken as (c - a) x (b - a).
		var n := (c - a).cross(b - a)
		normals[indices[i]] += n
		normals[indices[i + 1]] += n
		normals[indices[i + 2]] += n
	for i in normals.size():
		normals[i] = normals[i].normalized()
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh


## Signed volume enclosed by a mesh of one surface (positive when the winding is outward in Godot's sense).
static func enclosed_volume(mesh: Mesh) -> float:
	var arrays := mesh.surface_get_arrays(0)
	var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var indices: PackedInt32Array = arrays[Mesh.ARRAY_INDEX]
	var volume := 0.0
	for i in range(0, indices.size(), 3):
		volume += vertices[indices[i]].dot(vertices[indices[i + 1]].cross(vertices[indices[i + 2]]))
	return -volume / 6.0
