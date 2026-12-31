extends Node3D
## Demo of Terrain Layers: a mountain landscape of 3 km made from noise, painted by the rules of the shader (meadow and
## forest in the valley, scree and rock on the slopes, alpine turf, snow above 1000 m, gravel on the shore) with the
## procedural layers, or with the photo layers if they have been built (see the README).
##
## Keys: W/S/A/D move, Q/E down/up, Shift faster, arrow keys turn, R switches between the rules and a painted control map
## (a path), Escape quits.
## After --: --shot=out.png (saves an image and quits), --cam=x,y,z --look=x,y,z, --layer=N (only layer N, for tests),
## --photo=res://terrain_layers/ (uses terrain_albedo_h12.png and terrain_normal_r12.png from there),
## --sun=elevation_degrees, --control (starts with the control map on), --snow=metres, --far=metres.

const SIZE := 3000.0
const GRID := 321

var camera: Camera3D
var material: ShaderMaterial
var terrain_mesh: MeshInstance3D
var noise: FastNoiseLite
var label: Label
var shot_path := ""
var frames := 0
var control_on := false
var control_textures: Array[ImageTexture] = []


func _ready() -> void:
	var cam_position := Vector3(-250.0, 0.0, 900.0)
	var look_at_point := Vector3(150.0, 250.0, -300.0)
	var layer := -1
	var photo := ""
	var sun_elevation := 38.0
	var snow := -1.0
	var far := -1.0
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shot="):
			shot_path = arg.get_slice("=", 1)
		elif arg.begins_with("--cam="):
			var v := arg.get_slice("=", 1).split_floats(",")
			cam_position = Vector3(v[0], v[1], v[2])
		elif arg.begins_with("--look="):
			var v := arg.get_slice("=", 1).split_floats(",")
			look_at_point = Vector3(v[0], v[1], v[2])
		elif arg.begins_with("--layer="):
			layer = int(arg.get_slice("=", 1))
		elif arg.begins_with("--photo="):
			photo = arg.get_slice("=", 1)
		elif arg.begins_with("--sun="):
			sun_elevation = float(arg.get_slice("=", 1))
		elif arg.begins_with("--snow="):
			snow = float(arg.get_slice("=", 1))
		elif arg.begins_with("--far="):
			far = float(arg.get_slice("=", 1))
		elif arg == "--control":
			control_on = true

	var layers: TerrainLayerSet = null
	if photo != "":
		layers = TerrainLayerSet.from_folder(photo)
	if layers == null:
		layers = ProceduralLayers.make(256)
	material = layers.make_material({"water_level": 70.0, "debug_layer": layer, "snow_line": 1000.0, "alpine_from": 700.0, "conifer_from": 550.0,
			"limestone_from": 650.0, "scree_from": 420.0, "forest_band": Vector2(120.0, 800.0), "height_noise": 40.0})
	if snow > 0.0:
		material.set_shader_parameter("snow_line", snow)
	if far > 0.0:
		material.set_shader_parameter("detail_far", far)

	noise = FastNoiseLite.new()
	noise.seed = 1506
	noise.frequency = 1.0 / 1100.0
	noise.fractal_type = FastNoiseLite.FRACTAL_FBM
	noise.fractal_octaves = 6
	terrain_mesh = MeshInstance3D.new()
	terrain_mesh.mesh = _build_mesh()
	terrain_mesh.material_override = material
	add_child(terrain_mesh)
	_make_control_maps()
	material.set_shader_parameter("control_rect", Vector4(-SIZE * 0.5, -SIZE * 0.5, SIZE * 0.5, SIZE * 0.5))
	_apply_control()

	_environment(sun_elevation)
	camera = Camera3D.new()
	camera.far = 12000.0
	camera.fov = 70.0
	add_child(camera)
	cam_position.y = maxf(cam_position.y, _height(cam_position.x, cam_position.z) + 4.0)
	camera.position = cam_position
	camera.look_at(look_at_point)
	label = Label.new()
	label.position = Vector2(14.0, 10.0)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 6)
	var canvas := CanvasLayer.new()
	canvas.add_child(label)
	add_child(canvas)


func _height(x: float, z: float) -> float:
	var n := noise.get_noise_2d(x, z) * 0.5 + 0.5
	var ridge := 1.0 - absf(noise.get_noise_2d(x * 0.6 + 500.0, z * 0.6 - 300.0))
	var h := pow(clampf(n * 1.2 - 0.2, 0.0, 1.0), 1.4) * 1250.0 + pow(ridge, 6.0) * 160.0 * n
	# a valley with a river bed along x = 0 .. 600
	var valley := smoothstep(0.0, 500.0, absf(x - 100.0 + 160.0 * sin(z * 0.004)))
	return lerpf(30.0 + h * 0.06, h, valley)


func _build_mesh() -> ArrayMesh:
	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var indices := PackedInt32Array()
	var step := SIZE / (GRID - 1)
	var heights := PackedFloat32Array()
	heights.resize(GRID * GRID)
	for j in GRID:
		for i in GRID:
			heights[j * GRID + i] = _height(-SIZE * 0.5 + i * step, -SIZE * 0.5 + j * step)
	for j in GRID:
		for i in GRID:
			vertices.append(Vector3(-SIZE * 0.5 + i * step, heights[j * GRID + i], -SIZE * 0.5 + j * step))
			var hl := heights[j * GRID + maxi(i - 1, 0)]
			var hr := heights[j * GRID + mini(i + 1, GRID - 1)]
			var hd := heights[maxi(j - 1, 0) * GRID + i]
			var hu := heights[mini(j + 1, GRID - 1) * GRID + i]
			normals.append(Vector3(hl - hr, 2.0 * step, hd - hu).normalized())
	for j in GRID - 1:
		for i in GRID - 1:
			var a := j * GRID + i
			indices.append_array([a, a + 1, a + GRID, a + 1, a + GRID + 1, a + GRID])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh


## Three control maps (512 px over the whole terrain): a winding path (layer 2) with trodden edges (layer 7) in the valley.
func _make_control_maps() -> void:
	var size := 512
	var a := Image.create(size, size, false, Image.FORMAT_RGBA8)
	var b := Image.create(size, size, false, Image.FORMAT_RGBA8)
	var c := Image.create(size, size, false, Image.FORMAT_RGBA8)
	a.fill(Color(0, 0, 0, 0))
	b.fill(Color(0, 0, 0, 0))
	c.fill(Color(0, 0, 0, 0))
	for j in size:
		var z := -SIZE * 0.5 + (j + 0.5) / size * SIZE
		var centre := 380.0 + 90.0 * sin(z * 0.011) + 40.0 * sin(z * 0.033)
		for i in size:
			var x := -SIZE * 0.5 + (i + 0.5) / size * SIZE
			var d := absf(x - centre)
			var path := 1.0 - smoothstep(5.0, 8.0, d)
			var trodden := (1.0 - smoothstep(8.0, 14.0, d)) - path
			a.set_pixel(i, j, Color(0, 0, path, 0))
			b.set_pixel(i, j, Color(0, 0, 0, maxf(trodden, 0.0)))
	control_textures = [ImageTexture.create_from_image(a), ImageTexture.create_from_image(b), ImageTexture.create_from_image(c)]


func _apply_control() -> void:
	material.set_shader_parameter("control_a", control_textures[0])
	material.set_shader_parameter("control_b", control_textures[1])
	material.set_shader_parameter("control_c", control_textures[2])
	material.set_shader_parameter("use_control", control_on)


func _environment(sun_elevation: float) -> void:
	var sky_material := ProceduralSkyMaterial.new()
	sky_material.sky_top_color = Color(0.25, 0.43, 0.78)
	sky_material.sky_horizon_color = Color(0.72, 0.8, 0.88)
	sky_material.ground_horizon_color = Color(0.62, 0.66, 0.64)
	var sky := Sky.new()
	sky.sky_material = sky_material
	var environment := Environment.new()
	environment.background_mode = Environment.BG_SKY
	environment.sky = sky
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	environment.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	environment.fog_enabled = true
	environment.fog_light_color = Color(0.72, 0.8, 0.88)
	environment.fog_density = 0.00018
	var world_environment := WorldEnvironment.new()
	world_environment.environment = environment
	add_child(world_environment)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-sun_elevation, -40.0, 0.0)
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 1500.0
	add_child(sun)
	var water := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(SIZE, SIZE)
	var water_material := StandardMaterial3D.new()
	water_material.albedo_color = Color(0.1, 0.3, 0.4, 0.8)
	water_material.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	water_material.roughness = 0.05
	plane.material = water_material
	water.mesh = plane
	water.position.y = 70.0
	add_child(water)


func _process(delta: float) -> void:
	frames += 1
	var move := Vector3.ZERO
	if Input.is_key_pressed(KEY_W):
		move.z -= 1.0
	if Input.is_key_pressed(KEY_S):
		move.z += 1.0
	if Input.is_key_pressed(KEY_A):
		move.x -= 1.0
	if Input.is_key_pressed(KEY_D):
		move.x += 1.0
	if Input.is_key_pressed(KEY_E):
		move.y += 1.0
	if Input.is_key_pressed(KEY_Q):
		move.y -= 1.0
	var speed := 120.0 * (5.0 if Input.is_key_pressed(KEY_SHIFT) else 1.0)
	camera.position += camera.global_transform.basis * move * speed * delta
	if Input.is_key_pressed(KEY_LEFT):
		camera.rotate_y(deg_to_rad(50.0) * delta)
	if Input.is_key_pressed(KEY_RIGHT):
		camera.rotate_y(-deg_to_rad(50.0) * delta)
	label.text = "Terrain Layers demo   %d fps   control map %s\nW/S/A/D/Q/E move, Shift faster, arrows turn, R rules / painted path" % [
			Engine.get_frames_per_second(), "on" if control_on else "off"]
	if shot_path != "" and frames == 20:
		get_viewport().get_texture().get_image().save_png(shot_path)
		get_tree().quit()


func _unhandled_key_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed:
		if event.keycode == KEY_R:
			control_on = not control_on
			material.set_shader_parameter("use_control", control_on)
		elif event.keycode == KEY_ESCAPE:
			get_tree().quit()
