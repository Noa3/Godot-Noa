extends Node3D
## Demo of the Decal Kit: a wall, a pillar, a sphere and a floor to shoot at, a walker and a car that leave
## trails, puddles that grow with the rain.
##
## Mouse: left = bullet, right = blood. G = scorch mark at the cursor. T = technique (auto / projected / mesh).
## Up / Down = wetness. N = snow. Space = walker and car on / off. C = clear. B = burst of 40 bullets.
## Command line (after --): --shot=out.png --technique=mesh|projected|auto --wet=0.8 --snow=0.0 --view=close|feet|puddles
## (saves an image and quits).

const GroundTextures := preload("res://addons/decal_kit/demo/ground_textures.gd")

var manager: DecalManager
var camera: Camera3D
var wall: StaticBody3D
var walker: Node3D
var car: Node3D
var puddles: DecalPuddles3D
var label: Label
var technique := -1
var running := true
var angle := 0.0
var shot_path := ""
var frame := 0
var view_close := false
var view_feet := false
var view_puddles := false
var no_sky := false


func _ready() -> void:
	var wet := 0.0
	var snow := 0.0
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shot="):
			shot_path = arg.get_slice("=", 1)
		elif arg.begins_with("--technique="):
			match arg.get_slice("=", 1):
				"mesh": technique = DecalStyle.Mode.MESH
				"projected": technique = DecalStyle.Mode.PROJECTED
		elif arg == "--view=close":
			view_close = true
		elif arg == "--nosky":
			no_sky = true
		elif arg == "--view=feet":
			view_feet = true
		elif arg == "--view=puddles":
			view_puddles = true
		elif arg.begins_with("--wet="):
			wet = float(arg.get_slice("=", 1))
		elif arg.begins_with("--snow="):
			snow = float(arg.get_slice("=", 1))
	manager = DecalManager.new()
	manager.library = DecalExamples.library()
	manager.follow_surface_weather = false
	manager.wetness = wet
	manager.snow = snow
	add_child(manager)
	_build_world()
	_build_hud()


func _build_world() -> void:
	var environment := Environment.new()
	var sky := Sky.new()
	sky.sky_material = ProceduralSkyMaterial.new()
	if no_sky:
		environment.background_mode = Environment.BG_COLOR
		environment.background_color = Color(0.55, 0.65, 0.78)
		environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
		environment.ambient_light_color = Color(0.6, 0.65, 0.75)
	else:
		environment.background_mode = Environment.BG_SKY
		environment.sky = sky
		environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
		environment.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	environment.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var world_environment := WorldEnvironment.new()
	world_environment.environment = environment
	add_child(world_environment)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-38, 28, 0)
	sun.shadow_enabled = true
	add_child(sun)
	camera = Camera3D.new()
	camera.position = Vector3(0, 3.0, 9.5)
	camera.rotation_degrees = Vector3(-12, 0, 0)
	camera.current = true
	add_child(camera)
	if view_puddles:
		camera.look_at_from_position(Vector3(0.5, 1.5, 7.5), Vector3(0.0, 0.0, 3.2), Vector3.UP)
		camera.fov = 60.0
	if view_close:
		camera.position = Vector3(-0.5, 1.7, 0.4)
		camera.look_at_from_position(camera.position, Vector3(-1.0, 1.2, -4.0))

	# A ground with detail (mud, as the surface tag says), 3 m per tile.
	var floor_material := GroundTextures.material(&"mud")
	floor_material.uv1_scale = Vector3(20, 20, 1)
	var ground := _body(PlaneMesh.new(), floor_material, &"stone")
	(ground.get_child(0) as MeshInstance3D).mesh.size = Vector2(60, 60)
	var floor_shape := CollisionShape3D.new()
	var floor_box := BoxShape3D.new()
	floor_box.size = Vector3(60, 1, 60)
	floor_shape.shape = floor_box
	floor_shape.position.y = -0.5
	ground.add_child(floor_shape)
	ground.set_meta("decal_surface", &"dirt")

	var wood := StandardMaterial3D.new()
	wood.albedo_color = Color(0.5, 0.36, 0.22)
	wood.roughness = 0.8
	var wall_mesh := BoxMesh.new()
	wall_mesh.size = Vector3(8, 3.2, 0.3)
	wall = _body(wall_mesh, wood, &"wood")
	wall.position = Vector3(-1.0, 1.6, -4.0)
	_add_box_shape(wall, wall_mesh.size)

	var stone := StandardMaterial3D.new()
	stone.albedo_color = Color(0.62, 0.6, 0.57)
	stone.roughness = 0.95
	var pillar_mesh := CylinderMesh.new()
	pillar_mesh.top_radius = 0.7
	pillar_mesh.bottom_radius = 0.7
	pillar_mesh.height = 3.2
	var pillar := _body(pillar_mesh, stone, &"stone")
	pillar.position = Vector3(5.2, 1.6, -2.0)
	var pillar_shape := CollisionShape3D.new()
	var cylinder := CylinderShape3D.new()
	cylinder.radius = 0.7
	cylinder.height = 3.2
	pillar_shape.shape = cylinder
	pillar.add_child(pillar_shape)

	var metal := StandardMaterial3D.new()
	metal.albedo_color = Color(0.7, 0.72, 0.78)
	metal.metallic = 0.8
	metal.roughness = 0.35
	var ball_mesh := SphereMesh.new()
	ball_mesh.radius = 1.1
	ball_mesh.height = 2.2
	var ball := _body(ball_mesh, metal, &"metal")
	ball.position = Vector3(-6.0, 1.1, -1.5)
	var ball_shape := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = 1.1
	ball_shape.shape = sphere
	ball.add_child(ball_shape)

	walker = Node3D.new()
	var body_mesh := MeshInstance3D.new()
	var capsule := CapsuleMesh.new()
	capsule.radius = 0.25
	capsule.height = 1.7
	body_mesh.mesh = capsule
	body_mesh.position.y = 0.85
	walker.add_child(body_mesh)
	var steps := DecalTrail3D.new()
	steps.kind = &"footprint"
	steps.spacing = 0.55
	steps.side_offset = 0.13
	steps.size_scale = 1.0
	walker.add_child(steps)
	add_child(walker)

	car = Node3D.new()
	var car_mesh := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = Vector3(1.4, 0.5, 2.6)
	car_mesh.mesh = box
	car_mesh.position.y = 0.4
	car.add_child(car_mesh)
	var tracks := DecalTrail3D.new()
	tracks.kind = &"tyre"
	tracks.mode = DecalTrail3D.Mode.STRIP  # a ribbon per track, because the library has ribbon styles
	tracks.track_width = 1.2
	tracks.spacing = 1.2
	tracks.size_scale = 1.0
	car.add_child(tracks)
	add_child(car)

	puddles = DecalPuddles3D.new()
	puddles.extents = Vector2(14, 8)
	puddles.puddle_count = 30
	puddles.position = Vector3(1.0, 0, 3.0)
	puddles.follow_weather = true
	add_child(puddles)
	_move_walkers(0.0)


func _body(mesh: Mesh, material: Material, surface: StringName) -> StaticBody3D:
	var body := StaticBody3D.new()
	body.set_meta("decal_surface", surface)
	var instance := MeshInstance3D.new()
	instance.mesh = mesh
	instance.material_override = material
	body.add_child(instance)
	add_child(body)
	return body


func _add_box_shape(body: StaticBody3D, size: Vector3) -> void:
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = size
	shape.shape = box
	body.add_child(shape)


func _build_hud() -> void:
	var layer := CanvasLayer.new()
	add_child(layer)
	label = Label.new()
	label.position = Vector2(12, 8)
	label.add_theme_color_override("font_color", Color.WHITE)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 6)
	layer.add_child(label)


func _move_walkers(delta: float) -> void:
	angle += delta * 0.5
	walker.position = Vector3(cos(angle) * 4.0 - 2.0, 0, sin(angle) * 2.2 + 1.0)
	var heading := Vector3(-sin(angle) * 4.0, 0, cos(angle) * 2.2)
	walker.rotation.y = atan2(-heading.x, -heading.z)
	car.position = Vector3(-cos(angle * 0.7 + 1.0) * 6.0 + 2.0, 0, sin(angle * 0.7 + 1.0) * 2.0 + 4.5)
	var car_heading := Vector3(sin(angle * 0.7 + 1.0) * 6.0, 0, cos(angle * 0.7 + 1.0) * 2.0)
	car.rotation.y = atan2(-car_heading.x, -car_heading.z)


func _physics_process(delta: float) -> void:
	if running:
		_move_walkers(delta)
	frame += 1
	if shot_path != "":
		_scripted_shot()


func _process(_delta: float) -> void:
	var names := {-1: "auto", DecalStyle.Mode.PROJECTED: "projected", DecalStyle.Mode.MESH: "mesh"}
	label.text = "Decal Kit demo   decals %d (projected in view %d, budget %d)   technique %s   wetness %.1f   snow %.1f\nLeft click bullet, right click blood, G scorch, T technique, Up/Down wetness, N snow, Space trails on/off, B burst, C clear" % [
			manager.count, manager.visible_projected_count(), manager.projected_budget(), names.get(technique, "auto"), manager.wetness, manager.snow]


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed:
		if event.button_index == MOUSE_BUTTON_LEFT:
			_shoot(&"bullet", event.position)
		elif event.button_index == MOUSE_BUTTON_RIGHT:
			_shoot(&"blood", event.position)
	elif event is InputEventKey and event.pressed:
		match event.keycode:
			KEY_G: _shoot(&"scorch", get_viewport().get_mouse_position())
			KEY_T:
				technique = {-1: DecalStyle.Mode.PROJECTED, DecalStyle.Mode.PROJECTED: DecalStyle.Mode.MESH, DecalStyle.Mode.MESH: -1}[technique]
			KEY_UP: manager.wetness += 0.2
			KEY_DOWN: manager.wetness -= 0.2
			KEY_N: manager.snow = 0.0 if manager.snow > 0.5 else 1.0
			KEY_SPACE: running = not running
			KEY_C: manager.clear()
			KEY_B:
				for i in range(40):
					_shoot(&"bullet", Vector2(randf_range(200, 900), randf_range(150, 480)))


func _shoot(kind: StringName, screen: Vector2) -> void:
	var from := camera.project_ray_origin(screen)
	var to := from + camera.project_ray_normal(screen) * 100.0
	_shoot_ray(kind, from, to)


func _shoot_ray(kind: StringName, from: Vector3, to: Vector3) -> Node3D:
	# The ray goes on past the target point until it hits something.
	to = from + (to - from).normalized() * 100.0
	var query := PhysicsRayQueryParameters3D.create(from, to)
	var hit := get_world_3d().direct_space_state.intersect_ray(query)
	if hit.is_empty():
		return null
	var options := {}
	if technique >= 0:
		options["technique"] = technique
	if kind == &"scorch":
		options["scale"] = 1.0
	return manager.spawn_from_hit(kind, hit, options)


# A fixed picture for the screenshots: the same shots every time.
func _scripted_shot() -> void:
	if frame == 5:
		var rng := RandomNumberGenerator.new()
		rng.seed = 42
		for i in range(14):
			_shoot_ray(&"bullet", camera.position, Vector3(rng.randf_range(-3.5, 2.0), rng.randf_range(0.6, 2.8), -3.8))
		for i in range(5):
			_shoot_ray(&"bullet", camera.position, Vector3(rng.randf_range(4.7, 5.6), rng.randf_range(0.8, 2.6), -2.0 + 0.55))
		for i in range(5):
			_shoot_ray(&"bullet", camera.position, Vector3(rng.randf_range(-6.8, -5.2), rng.randf_range(0.5, 1.8), -0.4))
		for i in range(2):
			_shoot_ray(&"blood", camera.position, Vector3(rng.randf_range(-1.0, 1.5), 0.0, rng.randf_range(-3.0, -1.0)))
		_shoot_ray(&"scorch", camera.position, Vector3(2.0, 0.0, 0.5))
		_shoot_ray(&"blood", camera.position, Vector3(-1.2, 1.6, -3.8))
	if frame == 320 and view_feet:
		var behind := walker.global_transform.basis.z
		camera.look_at_from_position(walker.global_position + behind * 0.5 + Vector3(0.9, 1.5, 0.0) + behind * 0.3, walker.global_position + behind * 2.2, Vector3.UP)
		camera.fov = 55.0
	if frame == 330:
		var image := get_viewport().get_texture().get_image()
		image.save_png(shot_path)
		print("shot saved, decals: %d, projected in view: %d" % [manager.count, manager.visible_projected_count()])
		get_tree().quit()
