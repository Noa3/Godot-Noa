class_name DemoTerrain
extends Node3D
## Rolling hills with a river valley, as a mesh. The demo's stand-in for a real terrain: it answers
## get_height_at() like BBTerrain does, so the Spline Kit can lie roads and fences on it without a collider.

const SIZE := 260.0
const CELLS := 200

var river_points := PackedVector2Array()
var _noise := FastNoiseLite.new()
var _detail := FastNoiseLite.new()


func _init() -> void:
	_noise.seed = 3
	_noise.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
	_noise.frequency = 0.0065
	_noise.fractal_octaves = 4
	_detail.seed = 9
	_detail.frequency = 0.05
	_detail.fractal_octaves = 3


func _distance_to_river(p: Vector2) -> float:
	var best := INF
	for i in river_points.size() - 1:
		var a := river_points[i]
		var b := river_points[i + 1]
		var ab := b - a
		var t := clampf((p - a).dot(ab) / ab.length_squared(), 0.0, 1.0)
		best = minf(best, p.distance_to(a + ab * t))
	return best


## Height of the ground at the world position (its x and z).
func get_height_at(world: Vector3) -> float:
	var x := world.x - global_position.x
	var z := world.z - global_position.z
	var base := 3.0 + _noise.get_noise_2d(x, z) * 9.0 + _detail.get_noise_2d(x, z) * 0.35
	if river_points.size() < 2:
		return base
	var d := _distance_to_river(Vector2(x, z))
	var t := smoothstep(2.5, 17.0, d)
	var floor_height := -1.45 + _detail.get_noise_2d(x * 2.0, z * 2.0) * 0.12
	return lerpf(floor_height, base, t)


func build(material: Material) -> void:
	_build_mesh(material, SIZE, CELLS, 0.0)
	# A coarse, lower copy far around, so that the hills go on to the horizon.
	_build_mesh(material, 1600.0, 130, -1.2)


func _build_mesh(material: Material, size: float, cells: int, drop: float) -> void:
	var count := cells + 1
	var step := size / cells
	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var uvs := PackedVector2Array()
	for j in count:
		for i in count:
			var x := -size * 0.5 + i * step
			var z := -size * 0.5 + j * step
			var y := get_height_at(Vector3(x, 0, z)) + drop
			vertices.push_back(Vector3(x, y, z))
			uvs.push_back(Vector2(x, z))
	for j in count:
		for i in count:
			var p := vertices[j * count + i]
			var hx0 := vertices[j * count + maxi(i - 1, 0)].y
			var hx1 := vertices[j * count + mini(i + 1, count - 1)].y
			var hz0 := vertices[maxi(j - 1, 0) * count + i].y
			var hz1 := vertices[mini(j + 1, count - 1) * count + i].y
			var dx := step * (2.0 if (i > 0 and i < count - 1) else 1.0)
			var dz := step * (2.0 if (j > 0 and j < count - 1) else 1.0)
			normals.push_back(Vector3(hx0 - hx1, 0.0, 0.0) / dx + Vector3(0, 1, 0) + Vector3(0.0, 0.0, hz0 - hz1) / dz)
	for k in normals.size():
		normals[k] = normals[k].normalized()
	var indices := PackedInt32Array()
	for j in cells:
		for i in cells:
			var a := j * count + i
			var b := a + 1
			var c := a + count
			var d := c + 1
			indices.append_array(PackedInt32Array([a, b, c, b, d, c]))
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	mesh.surface_set_material(0, material)
	var instance := MeshInstance3D.new()
	instance.mesh = mesh
	add_child(instance)
