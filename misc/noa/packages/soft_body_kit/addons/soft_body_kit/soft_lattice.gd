class_name SoftLattice
extends RefCounted
## The simulation lattice of one soft region: a regular grid of particles in the rest pose that
## covers the painted part of the mesh, cut into tetrahedra. It is built once from the painted
## weights and the skin of the mesh and does not know about nodes.
##
## Every particle remembers how the skeleton carries it ([member skin_bones], [member skin_weights]),
## so that the solver can ask "where would the skeleton put this particle now". The mesh vertices
## are not particles: each vertex is placed between the eight corners of its cell and follows the
## particles' displacement through a 3D texture on the graphics card.

## Corners whose softness is below this are held by the skeleton (they do not move).
const FREE_THRESHOLD := 0.06
## The six tetrahedra of a cell, as the order of the axes on the way from corner (0,0,0) to (1,1,1).
const NEIGHBOURS: Array[Vector3i] = [Vector3i(1, 0, 0), Vector3i(-1, 0, 0), Vector3i(0, 1, 0), Vector3i(0, -1, 0), Vector3i(0, 0, 1), Vector3i(0, 0, -1)]
const AXIS_ORDERS := [[0, 1, 2], [0, 2, 1], [1, 0, 2], [1, 2, 0], [2, 0, 1], [2, 1, 0]]

## Edge length of a grid cell in metres.
var cell := 0.04
## Rest position (mesh space) of grid corner (0, 0, 0).
var origin := Vector3.ZERO
## Number of grid corners in each direction.
var dims := Vector3i.ZERO
## Rest position of every particle (mesh space).
var rest := PackedVector3Array()
## 0 = held by the skeleton, 1 = fully free. Smoothed from the painted weights.
var softness := PackedFloat32Array()
## Four skin bones per particle (bind indices of the skin, -1 = none) and their weights.
var skin_bones := PackedInt32Array()
var skin_weights := PackedFloat32Array()
## Pairs of particle indices, and their rest lengths.
var edges := PackedInt32Array()
var edge_rest := PackedFloat32Array()
## Four particle indices per tetrahedron, and its rest volume (positive).
var tets := PackedInt32Array()
var tet_rest := PackedFloat32Array()
## Grid corner (x + dims.x * (y + dims.y * z)) -> particle index or -1.
var grid_to_particle := PackedInt32Array()
## How many painted vertices (weight above the minimum) the lattice was built from.
var active_vertex_count := 0


func is_valid() -> bool:
	return rest.size() >= 4 and tets.size() >= 4


func particle_count() -> int:
	return rest.size()


## Position in grid units (cell = 1) of a mesh-space point.
func to_grid(point: Vector3) -> Vector3:
	return (point - origin) / cell


## Builds the lattice. [param positions] are all vertices of the mesh (mesh space), [param weights]
## the painted softness for each vertex (0..1), [param bones] and [param bone_weights] the skin
## (bones_per_vertex entries per vertex, may be empty for an unskinned mesh).
## The lattice has at most [param max_particles] particles: when the cell size would give more, the
## cells grow until it fits ([member cell] then differs from [param cell_size]).
static func build(positions: PackedVector3Array, weights: PackedFloat32Array, bones: PackedInt32Array,
		bone_weights: PackedFloat32Array, bones_per_vertex: int, cell_size: float,
		min_weight := 0.02, max_particles := 500, depth := 0) -> SoftLattice:
	var lattice := SoftLattice.new()
	var count := positions.size()
	if count == 0 or weights.size() != count:
		return lattice
	# Box round the painted vertices.
	var lo := Vector3(INF, INF, INF)
	var hi := Vector3(-INF, -INF, -INF)
	var active := 0
	for i in count:
		if weights[i] >= min_weight:
			lo = lo.min(positions[i])
			hi = hi.max(positions[i])
			active += 1
	lattice.active_vertex_count = active
	if active == 0:
		return lattice
	var size := maxf(cell_size, 0.003)
	# Grow the cells until the particle budget holds (a quick estimate first, then the real count).
	for _attempt in 12:
		if _estimate_particles(positions, weights, lo, size, min_weight) <= max_particles:
			break
		size *= 1.2
	for _attempt in 10:
		lattice = SoftLattice.new()
		lattice.active_vertex_count = active
		lattice.cell = size
		lattice._fill(positions, weights, bones, bone_weights, bones_per_vertex, lo, hi, min_weight, depth)
		if lattice.particle_count() <= max_particles:
			break
		size *= 1.12
	return lattice


static func _estimate_particles(positions: PackedVector3Array, weights: PackedFloat32Array, lo: Vector3, size: float, min_weight: float) -> int:
	var seen := {}
	for i in positions.size():
		if weights[i] >= min_weight:
			var g := ((positions[i] - lo) / size).floor()
			seen[Vector3i(g)] = true
	# Dilation by a cell on every side roughly doubles the shell; corners are about one per cell.
	return int(seen.size() * 1.6) + 8


func _fill(positions: PackedVector3Array, weights: PackedFloat32Array, bones: PackedInt32Array,
		bone_weights: PackedFloat32Array, bones_per_vertex: int, lo: Vector3, hi: Vector3, min_weight: float, depth := 0) -> void:
	origin = lo - Vector3.ONE * cell * 2.0
	var cells := Vector3i(((hi - lo) / cell).ceil()) + Vector3i(5, 5, 5)
	dims = cells + Vector3i.ONE
	var cell_count := cells.x * cells.y * cells.z
	var occupied := PackedByteArray()
	occupied.resize(cell_count)
	# Bucket the vertices near the painted box by grid cell.
	var buckets := {}
	var margin := cell * 2.0
	var lo_m := lo - Vector3.ONE * margin
	var hi_m := hi + Vector3.ONE * margin
	for i in positions.size():
		var p := positions[i]
		if p.x < lo_m.x or p.y < lo_m.y or p.z < lo_m.z or p.x > hi_m.x or p.y > hi_m.y or p.z > hi_m.z:
			continue
		var g := Vector3i(((p - origin) / cell).floor())
		if g.x < 0 or g.y < 0 or g.z < 0 or g.x >= cells.x or g.y >= cells.y or g.z >= cells.z:
			continue
		var key := g.x + cells.x * (g.y + cells.y * g.z)
		if buckets.has(key):
			(buckets[key] as PackedInt32Array).append(i)
		else:
			buckets[key] = PackedInt32Array([i])
		if weights[i] >= min_weight:
			occupied[key] = 1
	# Layers behind and in front of the painted surface (depth > 0): dilate by one cell per layer.
	var dilated := occupied.duplicate()
	for _layer in depth:
		var source := dilated.duplicate()
		for z in cells.z:
			for y in cells.y:
				for x in cells.x:
					if source[x + cells.x * (y + cells.y * z)] == 0:
						continue
					for d: Vector3i in NEIGHBOURS:
						var n: Vector3i = Vector3i(x, y, z) + d
						if n.x >= 0 and n.y >= 0 and n.z >= 0 and n.x < cells.x and n.y < cells.y and n.z < cells.z:
							dilated[n.x + cells.x * (n.y + cells.y * n.z)] = 1
	# Corners of occupied cells become particles.
	grid_to_particle.resize(dims.x * dims.y * dims.z)
	grid_to_particle.fill(-1)
	var corner_cells: Array = []
	for z in dims.z:
		for y in dims.y:
			for x in dims.x:
				var used := false
				for dz in 2:
					for dy in 2:
						for dx in 2:
							var cx := x - dx
							var cy := y - dy
							var cz := z - dz
							if cx >= 0 and cy >= 0 and cz >= 0 and cx < cells.x and cy < cells.y and cz < cells.z and dilated[cx + cells.x * (cy + cells.y * cz)] != 0:
								used = true
				if used:
					grid_to_particle[x + dims.x * (y + dims.y * z)] = rest.size()
					rest.append(origin + Vector3(x, y, z) * cell)
					corner_cells.append(Vector3i(x, y, z))
	var n_particles := rest.size()
	softness.resize(n_particles)
	skin_bones.resize(n_particles * 4)
	skin_bones.fill(-1)
	skin_weights.resize(n_particles * 4)
	skin_weights.fill(0.0)
	var have_skin := PackedByteArray()
	have_skin.resize(n_particles)
	var soft_radius := cell * 1.5
	var skin_radius := cell * 1.6
	for k in n_particles:
		var corner: Vector3i = corner_cells[k]
		var center := rest[k]
		var soft_sum := 0.0
		var soft_norm := 0.0
		var by_bone := {}
		var skin_norm := 0.0
		for dz in 2:
			for dy in 2:
				for dx in 2:
					var cx := corner.x - dx
					var cy := corner.y - dy
					var cz := corner.z - dz
					if cx < 0 or cy < 0 or cz < 0 or cx >= cells.x or cy >= cells.y or cz >= cells.z:
						continue
					var key := cx + cells.x * (cy + cells.y * cz)
					if not buckets.has(key):
						continue
					for vi: int in (buckets[key] as PackedInt32Array):
						var d := positions[vi].distance_to(center)
						var ws := maxf(0.0, 1.0 - d / soft_radius)
						soft_sum += ws * weights[vi]
						soft_norm += ws
						if bones_per_vertex > 0 and d < skin_radius:
							var wk := 1.0 - d / skin_radius + 0.02
							for b in mini(4, bones_per_vertex):
								var bw := bone_weights[vi * bones_per_vertex + b]
								if bw > 0.0:
									var bi := bones[vi * bones_per_vertex + b]
									by_bone[bi] = by_bone.get(bi, 0.0) + bw * wk
							skin_norm += wk
		# Vertices missing around a corner count as "not painted": softness fades towards the outside.
		softness[k] = soft_sum / maxf(soft_norm, 0.35) if soft_norm > 0.0 else 0.0
		if not by_bone.is_empty():
			_store_skin(k, by_bone)
			have_skin[k] = 1
	_spread_skin(have_skin, corner_cells)
	_build_tets()


func _store_skin(k: int, by_bone: Dictionary) -> void:
	var keys := by_bone.keys()
	keys.sort_custom(func(a: int, b: int) -> bool: return by_bone[a] > by_bone[b])
	var total := 0.0
	for i in mini(4, keys.size()):
		total += by_bone[keys[i]]
	if total <= 0.0:
		return
	for i in mini(4, keys.size()):
		skin_bones[k * 4 + i] = keys[i]
		skin_weights[k * 4 + i] = by_bone[keys[i]] / total


## Particles without nearby vertices (deep inside) take the skin of a neighbour.
func _spread_skin(have_skin: PackedByteArray, corner_cells: Array) -> void:
	for _pass in 6:
		var changed := false
		for k in rest.size():
			if have_skin[k] != 0:
				continue
			var c: Vector3i = corner_cells[k]
			for d: Vector3i in NEIGHBOURS:
				var n: Vector3i = c + d
				if n.x < 0 or n.y < 0 or n.z < 0 or n.x >= dims.x or n.y >= dims.y or n.z >= dims.z:
					continue
				var j := grid_to_particle[n.x + dims.x * (n.y + dims.y * n.z)]
				if j >= 0 and have_skin[j] != 0:
					for i in 4:
						skin_bones[k * 4 + i] = skin_bones[j * 4 + i]
						skin_weights[k * 4 + i] = skin_weights[j * 4 + i]
					have_skin[k] = 1
					changed = true
					break
		if not changed:
			break


func _build_tets() -> void:
	var cells := dims - Vector3i.ONE
	var edge_keys := {}
	var n := rest.size()
	for z in cells.z:
		for y in cells.y:
			for x in cells.x:
				var corner := PackedInt32Array()
				corner.resize(8)
				var complete := true
				for i in 8:
					var gx := x + (i & 1)
					var gy := y + ((i >> 1) & 1)
					var gz := z + ((i >> 2) & 1)
					corner[i] = grid_to_particle[gx + dims.x * (gy + dims.y * gz)]
					if corner[i] < 0:
						complete = false
				if not complete:
					continue
				for order: Array in AXIS_ORDERS:
					var a: int = 1 << order[0]
					var b: int = a | (1 << order[1])
					var t0 := corner[0]
					var t1 := corner[a]
					var t2 := corner[b]
					var t3 := corner[7]
					var volume := _signed_volume(rest[t0], rest[t1], rest[t2], rest[t3])
					if volume < 0.0:
						var swap := t1
						t1 = t2
						t2 = swap
						volume = -volume
					if volume < 1e-12:
						continue
					tets.append_array(PackedInt32Array([t0, t1, t2, t3]))
					tet_rest.append(volume)
					for pair in [[t0, t1], [t0, t2], [t0, t3], [t1, t2], [t1, t3], [t2, t3]]:
						var lo_i: int = mini(pair[0], pair[1])
						var hi_i: int = maxi(pair[0], pair[1])
						var key := lo_i * n + hi_i
						if not edge_keys.has(key):
							edge_keys[key] = true
							edges.append(lo_i)
							edges.append(hi_i)
							edge_rest.append(rest[lo_i].distance_to(rest[hi_i]))


static func _signed_volume(p0: Vector3, p1: Vector3, p2: Vector3, p3: Vector3) -> float:
	return (p1 - p0).dot((p2 - p0).cross(p3 - p0)) / 6.0
