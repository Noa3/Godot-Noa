extends Node3D
## Demo of the tyre tracks: a car drives an S-curve over bumpy ground and brakes in the second half.
## --tracks=ribbon (default) leaves one ribbon per wheel, --tracks=decals leaves the single decal pieces of
## DecalTrail3D (the old way, for comparison).
## Command line (after --): --shot=out.png --tracks=ribbon|decals --ground=rubber|dirt|snow --wet=0.8 --snow=1
## --view=top|low|close|detail|skid|player_a|player_b (the last two from about 3 m, as a player sees it) --nosky. Without --shot the car keeps driving in circles of the curve.

const GroundTextures := preload("res://addons/decal_kit/demo/ground_textures.gd")
const SPEED := 5.0
const WHEELBASE := 2.4
const DURATION := 6.0

var manager: DecalManager
var camera: Camera3D
var car: Node3D
var ribbons: Array[DecalRibbon3D] = []
var trails: Array[DecalTrail3D] = []
var shot_path := ""
var mode := "ribbon"
var ground_surface := &"rubber"
var view := "top"
var no_sky := false
var time := 0.0
var frame := 0
var wet := 0.0
var snow := 0.0
var done_sim := false
var force_slip := -1.0


func _ready() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shot="):
			shot_path = arg.get_slice("=", 1)
		elif arg.begins_with("--tracks="):
			mode = arg.get_slice("=", 1)
		elif arg.begins_with("--ground="):
			ground_surface = StringName(arg.get_slice("=", 1))
		elif arg.begins_with("--view="):
			view = arg.get_slice("=", 1)
		elif arg.begins_with("--wet="):
			wet = float(arg.get_slice("=", 1))
		elif arg.begins_with("--snow="):
			snow = float(arg.get_slice("=", 1))
		elif arg.begins_with("--slip="):
			force_slip = float(arg.get_slice("=", 1))
		elif arg == "--nosky":
			no_sky = true
	if ground_surface == &"snow":
		snow = 1.0
	manager = DecalManager.new()
	manager.library = DecalExamples.library()
	manager.follow_surface_weather = false
	manager.wetness = wet
	manager.snow = snow
	add_child(manager)
	_build_world()
	_build_car()
	_place_car(0.0)


func _height(x: float, z: float) -> float:
	return 0.11 * sin(x * 0.9 + 0.5) * cos(z * 0.65) + 0.06 * sin(x * 2.3 + z * 1.7) + 0.0025 * z


func _build_world() -> void:
	var environment := Environment.new()
	if no_sky:
		environment.background_mode = Environment.BG_COLOR
		environment.background_color = Color(0.55, 0.65, 0.78)
		environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
		environment.ambient_light_color = Color(0.62, 0.66, 0.74)
	else:
		var sky := Sky.new()
		sky.sky_material = ProceduralSkyMaterial.new()
		environment.background_mode = Environment.BG_SKY
		environment.sky = sky
		environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
		environment.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	environment.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var world_environment := WorldEnvironment.new()
	world_environment.environment = environment
	add_child(world_environment)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-42, 35, 0)
	sun.shadow_enabled = true
	add_child(sun)

	# Bumpy ground: a grid with a height function.
	var cells := 96
	var extent := 48.0
	var vertices := PackedVector3Array()
	var uvs := PackedVector2Array()
	var indices := PackedInt32Array()
	for iz in range(cells + 1):
		for ix in range(cells + 1):
			var x := (float(ix) / cells - 0.5) * extent
			var z := (float(iz) / cells - 0.5) * extent
			vertices.append(Vector3(x, _height(x, z), z))
			uvs.append(Vector2(x, z) / GroundTextures.TILE_METERS)
	for iz in range(cells):
		for ix in range(cells):
			var a := iz * (cells + 1) + ix
			var b := a + 1
			var c := a + cells + 1
			var d := c + 1
			indices.append_array(PackedInt32Array([a, b, d, a, d, c]))
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	var smooth := SurfaceTool.new()
	smooth.create_from_arrays(arrays)
	smooth.generate_normals()
	var normal_mesh := smooth.commit()
	var kind := &"asphalt"
	if ground_surface == &"dirt":
		kind = &"mud"
	elif ground_surface == &"snow":
		kind = &"snow"
	var material := GroundTextures.material(kind)
	var body := StaticBody3D.new()
	body.set_meta("decal_surface", &"dirt" if ground_surface == &"dirt" else &"")
	var instance := MeshInstance3D.new()
	instance.mesh = normal_mesh
	instance.material_override = material
	body.add_child(instance)
	var shape := CollisionShape3D.new()
	shape.shape = normal_mesh.create_trimesh_shape()
	body.add_child(shape)
	add_child(body)

	camera = Camera3D.new()
	camera.current = true
	add_child(camera)
	match view:
		"low":
			camera.look_at_from_position(Vector3(-3.5, 2.2, 6.0), Vector3(0.0, 0.0, -2.0), Vector3.UP)
			camera.fov = 60.0
		"close":
			camera.look_at_from_position(Vector3(2.6, 1.4, -2.0), Vector3(0.0, 0.0, -9.0), Vector3.UP)
			camera.fov = 60.0
		"player_a", "player_b":
			var at := _path(2.3 if view == "player_a" else 4.2)
			at.y = _height(at.x, at.z)
			camera.look_at_from_position(at + Vector3(1.7, 1.5, 2.2), at + Vector3(-0.3, 0.0, -0.8), Vector3.UP)
			camera.fov = 60.0
		"detail", "skid":
			var at := _path(1.4 if view == "detail" else 3.9)
			at.y = _height(at.x, at.z)
			camera.look_at_from_position(at + Vector3(1.4, 0.8, 1.6), at + Vector3(0.0, 0.0, -1.2), Vector3.UP)
			camera.fov = 55.0
		_:
			camera.look_at_from_position(Vector3(5.5, 17.0, 12.0), Vector3(0.0, 0.0, -2.0), Vector3.UP)
			camera.fov = 50.0

	var label := Label.new()
	label.text = "Tyre tracks: %s on %s" % [mode, ground_surface]
	label.add_theme_color_override("font_color", Color.WHITE)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 6)
	label.position = Vector2(12, 8)
	var layer := CanvasLayer.new()
	layer.add_child(label)
	add_child(layer)


func _build_car() -> void:
	car = Node3D.new()
	var body := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = Vector3(1.5, 0.5, 3.2)
	body.mesh = box
	body.position = Vector3(0.0, 0.55, -WHEELBASE * 0.5)
	car.add_child(body)
	for corner in [Vector3(-0.8, 0.0, -WHEELBASE), Vector3(0.8, 0.0, -WHEELBASE), Vector3(-0.8, 0.0, 0.0), Vector3(0.8, 0.0, 0.0)]:
		var wheel := Node3D.new()
		wheel.position = corner
		car.add_child(wheel)
		if mode == "decals":
			var trail := DecalTrail3D.new()
			trail.kind = &"tyre"
			trail.mode = DecalTrail3D.Mode.STRIP
			trail.spacing = 1.2
			trail.size_scale = 1.0
			wheel.add_child(trail)
			trails.append(trail)
		else:
			var ribbon := DecalRibbon3D.new()
			wheel.add_child(ribbon)
			ribbons.append(ribbon)
	add_child(car)


# The car drives along z (towards -z) and swings from side to side.
func _path(t: float) -> Vector3:
	var s := t * SPEED
	return Vector3(3.0 * sin(s * 0.34), 0.0, 13.0 - s)


func _place_car(t: float) -> void:
	var here := _path(t)
	# The rear axle follows the path; the car points to where the path is one wheelbase ahead (so the front wheels run outside the rear ones, as in a real car).
	var ahead := _path(t + WHEELBASE / SPEED)
	var heading := ahead - here
	here.y = _height(here.x, here.z)
	car.position = here
	car.rotation.y = atan2(-heading.x, -heading.z)


func _slip_at(t: float) -> float:
	# The brake: from 55 % of the way, slip rises to 1 and falls again.
	var u := t / DURATION
	return smoothstep(0.55, 0.62, u) * (1.0 - smoothstep(0.78, 0.86, u))


func _step(delta: float) -> void:
	time += delta
	_place_car(time)
	for ribbon in ribbons:
		ribbon.slip = _slip_at(time) if force_slip < 0.0 else force_slip
		ribbon.wheel_load = 1.0 + 0.15 * sin(time * 2.0)
		ribbon._physics_process(delta)
	for trail in trails:
		trail._physics_process(delta)


func _physics_process(delta: float) -> void:
	frame += 1
	if shot_path == "":
		if frame > 2:
			_step(delta)
			if time > DURATION:
				time = 0.0
				_place_car(0.0)
				for ribbon in ribbons:
					ribbon.reset()
		return
	for ribbon in ribbons:
		ribbon.set_physics_process(false)
	for trail in trails:
		trail.set_physics_process(false)
	# Screenshots: simulate the whole drive at once when the physics space is ready, then wait for the picture.
	if frame == 4 and not done_sim:
		done_sim = true
		var steps := int(DURATION / (1.0 / 60.0))
		for i in range(steps):
			_step(1.0 / 60.0)
		for ribbon in ribbons:
			ribbon.end_strand()
		var sections := 0
		for ribbon in ribbons:
			sections += ribbon.get_section_count()
		print("simulated, ribbons: %d sections: %d decals: %d" % [ribbons.size(), sections, manager.count])
	if frame == 12:
		get_viewport().get_texture().get_image().save_png(shot_path)
		print("shot saved")
		get_tree().quit()
