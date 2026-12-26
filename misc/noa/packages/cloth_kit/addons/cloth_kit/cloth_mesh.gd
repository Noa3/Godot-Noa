class_name ClothMesh
extends RefCounted
## Builds the mesh of a cloth: a regular grid of points with shared vertices, which is what
## SoftBody3D needs. Point (column, row) has the index row * columns + column.
##
## All shapes hang in the XY plane and face +Z. The origin is at the top middle, except for the
## flag, whose origin is in the middle of the edge at the pole (the flag points to +X).

enum Shape { FLAG, CAPE, CURTAIN, SHEET }

## What [method build] returns besides the mesh.
class Result extends RefCounted:
	var mesh: ArrayMesh
	var columns := 0
	var rows := 0
	var spacing := 0.0


## Builds a grid of [param size] metres. [param spacing] is the wanted distance of two points; it
## grows when the grid would have more than [param max_points] points.
## [param curve_degrees] bends a cape around the vertical axis (the sides swing to -Z, the
## direction the character looks to); [param bottom_width] is the width at the bottom relative to
## the top (1 = straight, 0.6 = a cape that narrows). [param wrinkle] bends the flat cloth by that
## many metres out of its plane: a perfectly flat cloth has nothing that makes it fold and stays
## as stiff as a plate when its own weight pulls along it.
static func build(shape: Shape, size: Vector2, spacing: float, max_points: int, curve_degrees := 0.0, bottom_width := 1.0, wrinkle := 0.015) -> Result:
	size = size.max(Vector2(0.05, 0.05))
	spacing = maxf(spacing, 0.01)
	var columns := clampi(roundi(size.x / spacing) + 1, 2, 400)
	var rows := clampi(roundi(size.y / spacing) + 1, 2, 400)
	while columns * rows > max_points and (columns > 2 or rows > 2):
		spacing *= 1.08
		columns = clampi(roundi(size.x / spacing) + 1, 2, 400)
		rows = clampi(roundi(size.y / spacing) + 1, 2, 400)

	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var uvs := PackedVector2Array()
	vertices.resize(columns * rows)
	normals.resize(columns * rows)
	uvs.resize(columns * rows)
	var curve := deg_to_rad(clampf(curve_degrees, 0.0, 300.0))
	for row in rows:
		var v := float(row) / float(rows - 1)
		for column in columns:
			var u := float(column) / float(columns - 1)
			var index := row * columns + column
			uvs[index] = Vector2(u, v)
			normals[index] = Vector3.BACK
			match shape:
				Shape.FLAG:
					vertices[index] = Vector3(u * size.x, (0.5 - v) * size.y, _ripple(u, v) * wrinkle)
				Shape.SHEET:
					normals[index] = Vector3.UP
					vertices[index] = Vector3((u - 0.5) * size.x, 0.0, (v - 0.5) * size.y)
				_:
					var width := size.x * lerpf(1.0, clampf(bottom_width, 0.1, 2.0), v)
					var x := (u - 0.5) * width
					var z := 0.0
					if curve > 0.001 and shape == Shape.CAPE:
						# Lay the row on a circle arc: the arc's length is the row's width.
						var radius := width / curve
						var angle := (u - 0.5) * curve
						x = sin(angle) * radius
						# The middle stays at z = 0, the sides swing round to -Z, towards the wearer.
						z = (cos(angle) - 1.0) * radius
					vertices[index] = Vector3(x, -v * size.y, z + _ripple(u, v) * wrinkle)

	var indices := PackedInt32Array()
	indices.resize((columns - 1) * (rows - 1) * 6)
	var cursor := 0
	for row in rows - 1:
		for column in columns - 1:
			var a := row * columns + column
			var b := a + 1
			var d := a + columns
			var e := d + 1
			# Godot draws clockwise triangles as front faces. SHEET looks up (+Y), the others to +Z.
			if shape == Shape.SHEET:
				indices[cursor] = a
				indices[cursor + 1] = d
				indices[cursor + 2] = e
				indices[cursor + 3] = a
				indices[cursor + 4] = e
				indices[cursor + 5] = b
			else:
				indices[cursor] = a
				indices[cursor + 1] = b
				indices[cursor + 2] = e
				indices[cursor + 3] = a
				indices[cursor + 4] = e
				indices[cursor + 5] = d
			cursor += 6

	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	var result := Result.new()
	result.mesh = mesh
	result.columns = columns
	result.rows = rows
	result.spacing = spacing
	return result


## The point indices of one edge of a grid with [param columns] x [param rows] points.
static func edge_indices(columns: int, rows: int, edge: String) -> PackedInt32Array:
	var out := PackedInt32Array()
	match edge:
		"top":
			for c in columns:
				out.append(c)
		"bottom":
			for c in columns:
				out.append((rows - 1) * columns + c)
		"left":
			for r in rows:
				out.append(r * columns)
		"right":
			for r in rows:
				out.append(r * columns + columns - 1)
		"top_corners":
			out.append(0)
			out.append(columns - 1)
	return out


## A smooth wavy pattern between -1 and 1 that is zero along the top and left edges.
static func _ripple(u: float, v: float) -> float:
	return sin(u * 9.3 + v * 5.1) * sin(u * 3.7 - v * 6.9 + 1.0) * minf(1.0, v * 4.0) * minf(1.0, u * 4.0)
