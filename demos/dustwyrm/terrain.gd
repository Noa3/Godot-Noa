extends Node3D
## Endless dune terrain. The height is an analytic function (same maths in
## shaders/sand.gdshader), so no texture is needed and the game logic can ask
## for the ground height anywhere. Two grids follow the camera: a fine one near
## and a coarse one out to the haze.

var NEAR_CELLS := 150
var NEAR_CELL := 3.0
var FAR_CELLS := 120
var FAR_CELL := 16.0

var near_mi: MeshInstance3D
var far_mi: MeshInstance3D
var _sand_near: ShaderMaterial
var _sand_far: ShaderMaterial


static func height(x: float, z: float) -> float:
	var qx := x + sin(z * 0.011 + 1.3) * 26.0 + sin(z * 0.027 + x * 0.006) * 9.0
	var qz := z + sin(x * 0.009 + 4.1) * 22.0 + sin(x * 0.023 - z * 0.005) * 8.0
	var a := (qx * 0.9397 + qz * 0.3420) * (TAU / 100.0)
	a += 0.8 * sin((-qx * 0.3420 + qz * 0.9397) * 0.013)
	a += 0.75 * sin(a)
	var h1 := pow(1.0 - absf(sin(a * 0.5)), 1.3)
	var b := (qx * 0.3420 + qz * 0.9397) * (TAU / 46.0) + 1.7 * sin(qx * 0.008)
	var h2 := 1.0 - absf(sin(b * 0.5))
	var mask := 0.5 + 0.5 * sin(x * 0.0047 + z * 0.0031 + 1.0)
	return 15.0 * h1 + 5.0 * h2 * mask + 5.0 * sin(x * 0.0061 + 1.0) * sin(z * 0.0053 + 2.0)


static func normal_at(x: float, z: float) -> Vector3:
	var e := 1.5
	var dx := height(x - e, z) - height(x + e, z)
	var dz := height(x, z - e) - height(x, z + e)
	return Vector3(dx, 2.0 * e, dz).normalized()


static func _grid(cells: int, cell: float) -> ArrayMesh:
	var n := cells + 1
	var verts := PackedVector3Array()
	verts.resize(n * n)
	var half := cells * cell * 0.5
	for j in n:
		for i in n:
			verts[j * n + i] = Vector3(i * cell - half, 0.0, j * cell - half)
	var idx := PackedInt32Array()
	idx.resize(cells * cells * 6)
	var k := 0
	for j in cells:
		for i in cells:
			var a := j * n + i
			var b := a + 1
			var c := a + n
			var d := c + 1
			# Godot's front faces are clockwise: seen from above (x right, z down the
			# screen) a -> b -> c runs clockwise, so the top of the ground is the front.
			idx[k] = a
			idx[k + 1] = b
			idx[k + 2] = c
			idx[k + 3] = b
			idx[k + 4] = d
			idx[k + 5] = c
			k += 6
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_INDEX] = idx
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	m.custom_aabb = AABB(Vector3(-half, -5, -half), Vector3(half * 2, 60, half * 2))
	return m


func setup(sun_dir: Vector3) -> void:
	var shader: Shader = load("res://shaders/sand.gdshader")
	var grain := _make_grain()
	_sand_near = ShaderMaterial.new()
	_sand_near.shader = shader
	_sand_near.set_shader_parameter("sun_dir", sun_dir)
	_sand_near.set_shader_parameter("grain_tex", grain)
	_sand_near.set_shader_parameter("ring", Vector2(0.0, 222.0))
	_sand_far = ShaderMaterial.new()
	_sand_far.shader = shader
	_sand_far.set_shader_parameter("sun_dir", sun_dir)
	_sand_far.set_shader_parameter("grain_tex", grain)
	_sand_far.set_shader_parameter("ring", Vector2(218.0, 100000.0))
	near_mi = MeshInstance3D.new()
	near_mi.material_override = _sand_near
	near_mi.extra_cull_margin = 200.0
	near_mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(near_mi)
	far_mi = MeshInstance3D.new()
	far_mi.material_override = _sand_far
	far_mi.extra_cull_margin = 400.0
	far_mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(far_mi)
	set_lod(0)


## 0 = high, 1 = medium, 2 = low: fewer vertices on weaker GPUs.
func set_lod(level: int) -> void:
	match level:
		0:
			NEAR_CELLS = 150
			NEAR_CELL = 3.0
			FAR_CELLS = 120
			FAR_CELL = 16.0
		1:
			NEAR_CELLS = 112
			NEAR_CELL = 4.0
			FAR_CELLS = 84
			FAR_CELL = 24.0
		_:
			NEAR_CELLS = 80
			NEAR_CELL = 5.0
			FAR_CELLS = 64
			FAR_CELL = 32.0
	var near_r := NEAR_CELLS * NEAR_CELL * 0.5 - 8.0
	_sand_near.set_shader_parameter("ring", Vector2(0.0, near_r))
	_sand_far.set_shader_parameter("ring", Vector2(near_r - 4.0, 100000.0))
	near_mi.mesh = _grid(NEAR_CELLS, NEAR_CELL)
	far_mi.mesh = _grid(FAR_CELLS, FAR_CELL)


static func _make_grain() -> ImageTexture:
	# Tiling noise for sand grain: three independent channels.
	var chans: Array[Image] = []
	for i in 3:
		var fn := FastNoiseLite.new()
		fn.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
		fn.seed = 11 + i * 17
		fn.frequency = 0.06 if i < 2 else 0.03
		var im := fn.get_seamless_image(128, 128, false, false, 0.2)
		chans.append(im)
	var out := Image.create(128, 128, false, Image.FORMAT_RGB8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for y in 128:
		for x in 128:
			var rr: float = (chans[0].get_pixel(x, y).r - 0.5) * 1.6 + 0.5
			var bb: float = (chans[2].get_pixel(x, y).r - 0.5) * 1.6 + 0.5
			out.set_pixel(x, y, Color(clampf(rr, 0.0, 1.0), rng.randf(), clampf(bb, 0.0, 1.0)))
	out.generate_mipmaps()
	return ImageTexture.create_from_image(out)


func set_debug(on: bool) -> void:
	_sand_near.set_shader_parameter("debug_tint", 1.0 if on else 0.0)
	_sand_far.set_shader_parameter("debug_tint", 1.0 if on else 0.0)


func follow(p: Vector3) -> void:
	near_mi.position = Vector3(floorf(p.x / NEAR_CELL) * NEAR_CELL, 0.0, floorf(p.z / NEAR_CELL) * NEAR_CELL)
	# The coarse grid lies slightly lower so it never pokes through the fine one.
	far_mi.position = Vector3(floorf(p.x / FAR_CELL) * FAR_CELL, -0.5, floorf(p.z / FAR_CELL) * FAR_CELL)
	_sand_near.set_shader_parameter("cam_xz", Vector2(p.x, p.z))
	_sand_far.set_shader_parameter("cam_xz", Vector2(p.x, p.z))
