extends Node3D
## Glimmers: little golden motes on the sand that make a worm longer. Stored in
## flat arrays with a coarse grid so eating and AI look-ups stay cheap.

const Terrain = preload("res://terrain.gd")

const CAP := 2600
const CELL := 16.0
const GRID_N := 80

var mm: MultiMesh
var mmi: MultiMeshInstance3D
var pos := PackedVector3Array()
var val := PackedFloat32Array()
var alive := PackedByteArray()
var free_list: Array[int] = []
var count := 0
var cells := {}
var rng := RandomNumberGenerator.new()

const COLORS := [
	Color(1.0, 0.78, 0.3), Color(1.0, 0.62, 0.22), Color(1.0, 0.9, 0.62), Color(1.0, 0.7, 0.35),
	Color(0.55, 0.92, 1.0),
]


func setup() -> void:
	rng.randomize()
	pos.resize(CAP)
	val.resize(CAP)
	alive.resize(CAP)
	for i in range(CAP - 1, -1, -1):
		free_list.append(i)
	var quad := QuadMesh.new()
	quad.size = Vector2(1.6, 1.6)
	mm = MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_colors = true
	mm.use_custom_data = true
	mm.mesh = quad
	mm.instance_count = CAP
	mm.visible_instance_count = CAP
	var zero := Transform3D(Basis.from_scale(Vector3.ZERO), Vector3(0, -1000, 0))
	for i in CAP:
		mm.set_instance_transform(i, zero)
	mmi = MultiMeshInstance3D.new()
	mmi.multimesh = mm
	var mat := ShaderMaterial.new()
	mat.shader = load("res://shaders/food.gdshader")
	mmi.material_override = mat
	mmi.custom_aabb = AABB(Vector3(-800, -50, -800), Vector3(1600, 300, 1600))
	mmi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(mmi)


func _key(x: float, z: float) -> int:
	var cx := clampi(int(floorf(x / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	var cz := clampi(int(floorf(z / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	return cx * GRID_N + cz


func spawn(p: Vector3, value: float, size: float = 1.0, col_idx: int = -1) -> int:
	if free_list.is_empty():
		return -1
	var i: int = free_list.pop_back()
	var g := Terrain.height(p.x, p.z) + 0.9
	pos[i] = Vector3(p.x, g, p.z)
	val[i] = value
	alive[i] = 1
	count += 1
	var k := _key(p.x, p.z)
	if cells.has(k):
		cells[k].append(i)
	else:
		cells[k] = [i]
	if col_idx < 0:
		col_idx = 4 if rng.randf() < 0.05 else rng.randi() % 4
	mm.set_instance_transform(i, Transform3D(Basis(), pos[i]))
	mm.set_instance_color(i, COLORS[col_idx])
	mm.set_instance_custom_data(i, Color(rng.randf() * 20.0, size, 0.0, 0.0))
	return i


func spawn_random(arena_r: float) -> void:
	var a := rng.randf() * TAU
	var r := sqrt(rng.randf()) * (arena_r - 20.0)
	spawn(Vector3(cos(a) * r, 0, sin(a) * r), 1.0, rng.randf_range(0.8, 1.2))


func spawn_cluster(center: Vector3, n: int, radius: float) -> void:
	for j in n:
		var a := rng.randf() * TAU
		var r := sqrt(rng.randf()) * radius
		spawn(center + Vector3(cos(a) * r, 0, sin(a) * r), 1.0, rng.randf_range(0.9, 1.4))


func _remove(i: int) -> void:
	alive[i] = 0
	count -= 1
	free_list.append(i)
	mm.set_instance_transform(i, Transform3D(Basis.from_scale(Vector3.ZERO), Vector3(0, -1000, 0)))


## Removes every mote within `radius` of p (xz distance) and returns their summed value.
func take_near(p: Vector3, radius: float) -> float:
	var total := 0.0
	var r2 := radius * radius
	var c0x := clampi(int(floorf((p.x - radius) / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	var c1x := clampi(int(floorf((p.x + radius) / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	var c0z := clampi(int(floorf((p.z - radius) / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	var c1z := clampi(int(floorf((p.z + radius) / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	for cx in range(c0x, c1x + 1):
		for cz in range(c0z, c1z + 1):
			var arr: Array = cells.get(cx * GRID_N + cz, [])
			var n := arr.size()
			var j := n - 1
			while j >= 0:
				var i: int = arr[j]
				if alive[i] == 0:
					arr[j] = arr[arr.size() - 1]
					arr.pop_back()
				else:
					var q := pos[i]
					var dx := q.x - p.x
					var dz := q.z - p.z
					if dx * dx + dz * dz < r2:
						total += val[i]
						_remove(i)
						arr[j] = arr[arr.size() - 1]
						arr.pop_back()
				j -= 1
	return total


## Best mote to chase near p: returns its position, or Vector3.INF when none.
func best_near(p: Vector3, radius: float, fwd: Vector3) -> Vector3:
	var best := Vector3.INF
	var best_score := -1.0e9
	var c0x := clampi(int(floorf((p.x - radius) / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	var c1x := clampi(int(floorf((p.x + radius) / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	var c0z := clampi(int(floorf((p.z - radius) / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	var c1z := clampi(int(floorf((p.z + radius) / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	for cx in range(c0x, c1x + 1):
		for cz in range(c0z, c1z + 1):
			var arr: Array = cells.get(cx * GRID_N + cz, [])
			for i: int in arr:
				if alive[i] == 0:
					continue
				var q := pos[i]
				var dx := q.x - p.x
				var dz := q.z - p.z
				var d := sqrt(dx * dx + dz * dz)
				if d > radius:
					continue
				var ahead := (dx * fwd.x + dz * fwd.z) / maxf(d, 0.01)
				var score := val[i] * 6.0 - d + ahead * 14.0
				if score > best_score:
					best_score = score
					best = q
	return best
