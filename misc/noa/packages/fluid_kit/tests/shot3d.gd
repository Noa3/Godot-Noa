extends SceneTree
## Renders a FluidVolume3D scene to a PNG: godot --path . -s tests/shot3d.gd -- out.png [frames] [look] [preset]

func _initialize() -> void:
	Engine.max_physics_steps_per_frame = 1
	var args := OS.get_cmdline_user_args()
	var out := args[0] if args.size() > 0 else "/tmp/fl/shot.png"
	var frames := int(args[1]) if args.size() > 1 else 90
	var look := args[2] if args.size() > 2 else "surface"
	var preset := args[3] if args.size() > 3 else "water"
	var scene := Node3D.new()
	root.add_child(scene)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.55, 0.65, 0.78)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.7, 0.75, 0.85)
	env.ambient_light_energy = 0.8
	var we := WorldEnvironment.new()
	we.environment = env
	scene.add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	scene.add_child(sun)
	var cam := Camera3D.new()
	scene.add_child(cam)
	cam.fov = 45.0
	cam.look_at_from_position(Vector3(0.65, 0.45, 0.85), Vector3(0, 0.15, 0))
	# A checkerboard floor and a colored block, so that refraction and depth are visible.
	var floor_mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(4, 4)
	floor_mesh.mesh = plane
	var checker := StandardMaterial3D.new()
	var img := Image.create(8, 8, false, Image.FORMAT_RGB8)
	for y in 8:
		for x in 8:
			img.set_pixel(x, y, Color(0.9, 0.9, 0.9) if (x + y) % 2 == 0 else Color(0.25, 0.3, 0.35))
	checker.albedo_texture = ImageTexture.create_from_image(img)
	checker.uv1_scale = Vector3(8, 8, 1)
	checker.texture_filter = BaseMaterial3D.TEXTURE_FILTER_NEAREST
	floor_mesh.material_override = checker
	scene.add_child(floor_mesh)
	var vol := FluidVolume3D.new()
	match preset:
		"slime": vol.settings = FluidSettings.slime()
		"lava": vol.settings = FluidSettings.lava()
		"blood": vol.settings = FluidSettings.blood()
		_: vol.settings = FluidSettings.water()
	vol.size = Vector3(0.6, 0.6, 0.6)
	vol.position = Vector3(0, 0.3, 0)
	vol.look = FluidVolume3D.Look.SURFACE if look == "surface" else FluidVolume3D.Look.PARTICLES
	vol.max_particles = 40000
	vol.backend = FluidVolume3D.Backend.CPU if args.size() > 4 and args[4] == "cpu" else FluidVolume3D.Backend.GPU
	scene.add_child(vol)
	var tank := FluidCollider3D.new()
	tank.shape = FluidCollider3D.Shape.PLANE
	tank.position = Vector3(0, -0.3, 0)
	vol.add_child(tank)
	await process_frame
	if args.size() > 4 and args[4] == "cpu":
		vol.settings.particle_spacing = 0.04
		vol.rebuild()
		vol.fill_box(AABB(Vector3(-0.28, 0.01, -0.28), Vector3(0.2, 0.2, 0.2)))
	else:
		vol.fill_box(AABB(Vector3(-0.28, 0.01, -0.28), Vector3(0.3, 0.4, 0.4)))
	for f in frames:
		await physics_frame
	await process_frame
	await process_frame
	var ps := vol.solver.read_positions()
	var ymin := 1e9
	var ymax := -1e9
	for q in ps:
		ymin = minf(ymin, q.y)
		ymax = maxf(ymax, q.y)
	print("particles ", ps.size(), " y ", ymin, " .. ", ymax)
	var image := root.get_viewport().get_texture().get_image()
	image.save_png(out)
	print("saved ", out, " ", image.get_size(), " status=", vol.status)
	vol.queue_free()
	await process_frame
	quit(0)
