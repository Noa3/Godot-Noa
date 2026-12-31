@tool
class_name DecalMeshBuilder
extends RefCounted
## Cuts a decal out of the geometry: every triangle of the surface that lies inside the decal's box is
## clipped to the box and copied into a small mesh with projected UVs. The result is an ordinary mesh,
## so it works in every renderer, costs no decal slot and can be drawn in large numbers. It follows the
## surface as it was when it was cut and does not follow animated or bent meshes (use a projected decal
## bound to the skeleton for those).
##
## Box of the decal in its own space: x from -width/2 to width/2, z from -length/2 to length/2 and
## y (the surface normal) from -depth/2 to depth/2. UVs run from 0 to 1 over x and z, exactly like the
## engine's [Decal], so both techniques show the same picture.

## Meshes with more triangles than this are cut without a grid only if they are small (see below).
const GRID_MIN_TRIANGLES := 600
const GRID_TARGET_PER_CELL := 24

## Turn the grid off to compare it with a brute-force search (used by the tests).
static var use_grid := true

# mesh instance id -> cache entry {count, positions, normals, indices, grid, cell, origin, size}
static var _cache := {}


## Cut a mesh decal. [param box_to_world] is the transform of the decal (y = normal), [param size] is
## (width, depth, length). Returns null when no triangle was hit.
static func build(meshes: Array, box_to_world: Transform3D, size: Vector3, params: Dictionary = {}) -> ArrayMesh:
	var max_angle: float = params.get("max_angle", 75.0)
	var offset: float = params.get("offset", 0.002)
	var tint: Color = params.get("tint", Color.WHITE)
	var upper_fade: float = params.get("upper_fade", 0.3)
	var lower_fade: float = params.get("lower_fade", 0.3)
	var normal_fade: float = params.get("normal_fade", 0.3)
	var triangle_limit: int = params.get("triangle_limit", 60000)
	var world_to_box := box_to_world.affine_inverse()
	var half := size * 0.5
	var min_cos := cos(deg_to_rad(max_angle))
	var out_pos := PackedVector3Array()
	var out_nrm := PackedVector3Array()
	var out_uv := PackedVector2Array()
	var out_col := PackedColorArray()
	var out_idx := PackedInt32Array()
	for entry in meshes:
		var instance := entry as MeshInstance3D
		if instance == null or instance.mesh == null or not instance.is_inside_tree():
			continue
		var data := _data_for(instance.mesh, triangle_limit)
		if data.is_empty():
			continue
		var mesh_to_box: Transform3D = world_to_box * instance.global_transform
		var box_to_mesh := mesh_to_box.affine_inverse()
		var normal_basis := mesh_to_box.basis.inverse().transposed()
		var triangles := _candidates(data, box_to_mesh, half)
		var positions: PackedVector3Array = data.positions
		var normals: PackedVector3Array = data.normals
		var indices: PackedInt32Array = data.indices
		for tri in triangles:
			var i0 := indices[tri * 3]
			var i1 := indices[tri * 3 + 1]
			var i2 := indices[tri * 3 + 2]
			var p0 := mesh_to_box * positions[i0]
			var p1 := mesh_to_box * positions[i1]
			var p2 := mesh_to_box * positions[i2]
			# Triangles wholly beyond one side of the box are the common case: drop them first.
			if (p0.x > half.x and p1.x > half.x and p2.x > half.x) or (p0.x < -half.x and p1.x < -half.x and p2.x < -half.x):
				continue
			if (p0.z > half.z and p1.z > half.z and p2.z > half.z) or (p0.z < -half.z and p1.z < -half.z and p2.z < -half.z):
				continue
			if (p0.y > half.y and p1.y > half.y and p2.y > half.y) or (p0.y < -half.y and p1.y < -half.y and p2.y < -half.y):
				continue
			# Godot's front faces run clockwise, so this vector points out of the surface.
			var face := (p2 - p0).cross(p1 - p0)
			if face.length_squared() < 1e-14:
				continue
			face = face.normalized()
			# Surfaces turned away from the projection, or steeper than allowed, get nothing.
			if face.y < min_cos:
				continue
			var p: Array[Vector3] = [p0, p1, p2]
			var n: Array[Vector3] = [(normal_basis * normals[i0]).normalized(), (normal_basis * normals[i1]).normalized(), (normal_basis * normals[i2]).normalized()]
			var polygon := _clip(p, n, half)
			if polygon.size() < 3:
				continue
			var base := out_pos.size()
			for vertex in polygon:
				var vp: Vector3 = vertex[0]
				var vn: Vector3 = vertex[1]
				if vn.length_squared() < 1e-8:
					vn = face
				vn = vn.normalized()
				out_pos.append(vp + vn * offset)
				out_nrm.append(vn)
				out_uv.append(Vector2(vp.x / size.x + 0.5, vp.z / size.z + 0.5))
				var edge := _edge_fade(vp.y / size.y + 0.5, upper_fade, lower_fade)
				edge *= _angle_fade(vn.y, normal_fade)
				out_col.append(Color(tint.r, tint.g, tint.b, tint.a * edge))
			for k in range(1, polygon.size() - 1):
				out_idx.append(base)
				out_idx.append(base + k)
				out_idx.append(base + k + 1)
	if out_idx.is_empty():
		return null
	var tangents := PackedFloat32Array()
	tangents.resize(out_pos.size() * 4)
	for i in range(out_pos.size()):
		# Tangent along the texture's u axis (box x), flattened into the surface.
		var normal := out_nrm[i]
		var tangent := (Vector3.RIGHT - normal * normal.x)
		if tangent.length_squared() < 1e-8:
			tangent = Vector3.FORWARD
		tangent = tangent.normalized()
		tangents[i * 4] = tangent.x
		tangents[i * 4 + 1] = tangent.y
		tangents[i * 4 + 2] = tangent.z
		var bitangent := normal.cross(tangent)
		tangents[i * 4 + 3] = 1.0 if bitangent.z <= 0.0 else -1.0
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = out_pos
	arrays[Mesh.ARRAY_NORMAL] = out_nrm
	arrays[Mesh.ARRAY_TANGENT] = tangents
	arrays[Mesh.ARRAY_COLOR] = out_col
	arrays[Mesh.ARRAY_TEX_UV] = out_uv
	arrays[Mesh.ARRAY_INDEX] = out_idx
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh


## Reads the geometry of a mesh into the cache (and builds its grid) ahead of time, for example in a
## loading screen, so the first shot at it does not stutter. Returns false when the mesh is too big or has no data.
static func prepare(mesh: Mesh, triangle_limit: int = 60000) -> bool:
	return not _data_for(mesh, triangle_limit).is_empty()


static func clear_cache() -> void:
	_cache.clear()


static func _data_for(mesh: Mesh, triangle_limit: int) -> Dictionary:
	var key := mesh.get_instance_id()
	if _cache.has(key):
		var cached: Dictionary = _cache[key]
		if cached.has("skipped_at"):
			# Refused earlier because it was too big: only try again for a higher limit.
			if triangle_limit <= int(cached["skipped_at"]):
				return {}
			_cache.erase(key)
		else:
			return {} if int(cached["count"]) > triangle_limit else cached
	var positions := PackedVector3Array()
	var normals := PackedVector3Array()
	var indices := PackedInt32Array()
	for surface in range(mesh.get_surface_count()):
		if mesh is ArrayMesh and (mesh as ArrayMesh).surface_get_primitive_type(surface) != Mesh.PRIMITIVE_TRIANGLES:
			continue
		var arrays := mesh.surface_get_arrays(surface)
		if arrays.is_empty() or arrays[Mesh.ARRAY_VERTEX] == null:
			continue
		var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		var base := positions.size()
		positions.append_array(verts)
		var nrm = arrays[Mesh.ARRAY_NORMAL]
		if nrm != null and (nrm as PackedVector3Array).size() == verts.size():
			normals.append_array(nrm)
		else:
			normals.resize(positions.size())
		var idx = arrays[Mesh.ARRAY_INDEX]
		if idx != null and (idx as PackedInt32Array).size() > 0:
			for value in (idx as PackedInt32Array):
				indices.append(value + base)
		else:
			for i in range(verts.size()):
				indices.append(base + i)
	var count := indices.size() / 3
	if count == 0:
		_cache[key] = {"skipped_at": 1 << 30}
		return {}
	if count > triangle_limit:
		_cache[key] = {"skipped_at": triangle_limit}
		return {}
	var data := {"positions": positions, "normals": normals, "indices": indices, "count": count, "grid": null}
	if count >= GRID_MIN_TRIANGLES:
		_build_grid(data)
	_cache[key] = data
	return data


static func _build_grid(data: Dictionary) -> void:
	var positions: PackedVector3Array = data.positions
	var indices: PackedInt32Array = data.indices
	var count: int = data.count
	var low := positions[0]
	var high := positions[0]
	for p in positions:
		low = low.min(p)
		high = high.max(p)
	var extent := high - low
	# Triangles lie on surfaces, not in the volume: the cell size follows the surface area, so that a cell
	# on the surface holds about GRID_TARGET_PER_CELL triangles.
	var area := 0.0
	for tri in range(count):
		var a := positions[indices[tri * 3]]
		area += (positions[indices[tri * 3 + 1]] - a).cross(positions[indices[tri * 3 + 2]] - a).length() * 0.5
	var longest := maxf(extent.x, maxf(extent.y, extent.z))
	var cell := sqrt(maxf(area, 1e-9) * GRID_TARGET_PER_CELL / count)
	cell = clampf(cell, maxf(longest / 512.0, 1e-4), maxf(longest / 4.0, 1e-3))
	var grid := {}
	for tri in range(count):
		var a := positions[indices[tri * 3]]
		var b := positions[indices[tri * 3 + 1]]
		var c := positions[indices[tri * 3 + 2]]
		var lo := a.min(b).min(c)
		var hi := a.max(b).max(c)
		var c0 := Vector3i(((lo - low) / cell).floor())
		var c1 := Vector3i(((hi - low) / cell).floor())
		for x in range(c0.x, c1.x + 1):
			for y in range(c0.y, c1.y + 1):
				for z in range(c0.z, c1.z + 1):
					var key := Vector3i(x, y, z)
					if grid.has(key):
						# Packed arrays are copied when cast, so take it out, change it, put it back.
						var cell_list: PackedInt32Array = grid[key]
						cell_list.append(tri)
						grid[key] = cell_list
					else:
						grid[key] = PackedInt32Array([tri])
	data["grid"] = grid
	data["cell"] = cell
	data["origin"] = low


# Triangles that may touch the box (in mesh space). Without a grid: all of them.
static func _candidates(data: Dictionary, box_to_mesh: Transform3D, half: Vector3) -> PackedInt32Array:
	var count: int = data.count
	var grid = data.grid
	if grid == null or not use_grid:
		var all := PackedInt32Array()
		all.resize(count)
		for i in range(count):
			all[i] = i
		return all
	var low := Vector3(INF, INF, INF)
	var high := Vector3(-INF, -INF, -INF)
	for sx in [-1.0, 1.0]:
		for sy in [-1.0, 1.0]:
			for sz in [-1.0, 1.0]:
				var corner: Vector3 = box_to_mesh * Vector3(half.x * sx, half.y * sy, half.z * sz)
				low = low.min(corner)
				high = high.max(corner)
	var cell: float = data.cell
	var origin: Vector3 = data.origin
	var c0 := Vector3i(((low - origin) / cell).floor())
	var c1 := Vector3i(((high - origin) / cell).floor())
	var seen := {}
	var found := PackedInt32Array()
	for x in range(c0.x, c1.x + 1):
		for y in range(c0.y, c1.y + 1):
			for z in range(c0.z, c1.z + 1):
				var list = grid.get(Vector3i(x, y, z))
				if list == null:
					continue
				for tri in (list as PackedInt32Array):
					if not seen.has(tri):
						seen[tri] = true
						found.append(tri)
	return found


# Sutherland-Hodgman against the six planes of the box. Vertices are [position, normal].
static func _clip(p: Array[Vector3], n: Array[Vector3], half: Vector3) -> Array:
	var polygon: Array = [[p[0], n[0]], [p[1], n[1]], [p[2], n[2]]]
	for axis in range(3):
		for sign_value in [1.0, -1.0]:
			polygon = _clip_plane(polygon, axis, sign_value, half[axis])
			if polygon.size() < 3:
				return []
	return polygon


static func _clip_plane(polygon: Array, axis: int, sign_value: float, limit: float) -> Array:
	var result: Array = []
	var count := polygon.size()
	for i in range(count):
		var current: Array = polygon[i]
		var next: Array = polygon[(i + 1) % count]
		var d_cur: float = limit - sign_value * (current[0] as Vector3)[axis]
		var d_next: float = limit - sign_value * (next[0] as Vector3)[axis]
		if d_cur >= 0.0:
			result.append(current)
		if (d_cur >= 0.0) != (d_next >= 0.0):
			var t := d_cur / (d_cur - d_next)
			var pos: Vector3 = (current[0] as Vector3).lerp(next[0], t)
			# Snap onto the plane so that neighboring cuts agree exactly.
			pos[axis] = sign_value * limit
			result.append([pos, (current[1] as Vector3).lerp(next[1], t)])
	return result


# 1 inside, falling to 0 over the outer fraction [param fade] of the box height (0 = no fade).
static func _edge_fade(height01: float, upper: float, lower: float) -> float:
	var f := 1.0
	if upper > 0.0:
		f = minf(f, clampf((1.0 - height01) / upper, 0.0, 1.0))
	if lower > 0.0:
		f = minf(f, clampf(height01 / lower, 0.0, 1.0))
	return f


static func _angle_fade(cos_angle: float, fade: float) -> float:
	if fade <= 0.0:
		return 1.0
	return clampf(cos_angle / maxf(fade, 1e-3), 0.0, 1.0)
