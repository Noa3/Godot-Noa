class_name ZoomDemoMeshes
extends RefCounted
## Small neutral meshes for trying the zoom materials: a cloth swatch with a few soft folds and a skin patch
## (a cap of a sphere). Both have UV 0..1 over [param size] metres, normals and tangents.


## A square patch, [param size] metres wide, facing +Z. [param height] maps (x, y) in metres to the height of the surface.
static func patch(size: float, cells: int, height: Callable) -> ArrayMesh:
	var verts := PackedVector3Array()
	var uvs := PackedVector2Array()
	var normals := PackedVector3Array()
	var tangents := PackedFloat32Array()
	var indices := PackedInt32Array()
	var step := size / cells
	var eps := size / (cells * 8.0)
	for j in cells + 1:
		for i in cells + 1:
			var x := -size * 0.5 + i * step
			var y := -size * 0.5 + j * step
			var z: float = height.call(x, y)
			verts.append(Vector3(x, y, z))
			uvs.append(Vector2(i / float(cells), j / float(cells)))
			var dzdx: float = (height.call(x + eps, y) - height.call(x - eps, y)) / (2.0 * eps)
			var dzdy: float = (height.call(x, y + eps) - height.call(x, y - eps)) / (2.0 * eps)
			var n := Vector3(-dzdx, -dzdy, 1.0).normalized()
			normals.append(n)
			var t := Vector3(1.0, 0.0, dzdx)
			t = (t - n * n.dot(t)).normalized()
			tangents.append_array(PackedFloat32Array([t.x, t.y, t.z, 1.0]))
	for j in cells:
		for i in cells:
			var a := j * (cells + 1) + i
			var b := a + 1
			var c := a + cells + 1
			var d := c + 1
			indices.append_array(PackedInt32Array([a, c, b, b, c, d])) # Godot: clockwise is the front
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TANGENT] = tangents
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh


## A piece of cloth, 0.4 m wide, with three soft folds.
static func cloth(size := 0.4, cells := 48) -> ArrayMesh:
	var h := func(x: float, y: float) -> float:
		return 0.012 * sin(x / size * 9.0 + 0.6) * cos(y / size * 5.0) + 0.006 * sin(y / size * 13.0)
	return patch(size, cells, h)


## A skin patch: a cap of a sphere with the given radius of curvature (default 0.25 m, like a cheek).
static func skin(size := 0.3, radius := 0.25, cells := 48) -> ArrayMesh:
	var h := func(x: float, y: float) -> float:
		var r2 := x * x + y * y
		return sqrt(maxf(radius * radius - r2, 0.0)) - radius
	return patch(size, cells, h)
