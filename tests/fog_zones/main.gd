extends Node3D

# A small valley with columns, a low sun and a FogZone3D, to look at the fog zone presets.
# User arguments (after "--"):
#   --preset=<0..4>       fog preset (default 1, 0 = no fog zone at all)
#   --shape=box|sphere    shape of the zone (default box)
#   --camera=front|inside|side   where the camera is (default front)
#   --sun=<0..1>          energy of the sun (default 1)
#   --density=<x>         override the density
#   --scale=<0.5..1>      render scale of the 3D view (default 1)
#   --time=<n>            print the frame time of n frames after the warm-up
#   --out=<file.png>      where to save the screenshot
#   --frames=<n>          frames to wait before the screenshot (default 20)

func _ready() -> void:
	var preset := 1
	var shape := "box"
	var camera_name := "front"
	var sun_energy := 1.0
	var density := -1.0
	var scale := 1.0
	var out := "user://shot.png"
	var frames := 20
	var timing := 0
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--preset="):
			preset = int(a.substr(9))
		elif a.begins_with("--shape="):
			shape = a.substr(8)
		elif a.begins_with("--camera="):
			camera_name = a.substr(9)
		elif a.begins_with("--sun="):
			sun_energy = float(a.substr(6))
		elif a.begins_with("--density="):
			density = float(a.substr(10))
		elif a.begins_with("--scale="):
			scale = float(a.substr(8))
		elif a.begins_with("--time="):
			timing = int(a.substr(7))
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))

	var sky_material := ProceduralSkyMaterial.new()
	sky_material.sky_top_color = Color(0.3, 0.5, 0.85)
	sky_material.sky_horizon_color = Color(0.8, 0.82, 0.85)
	var sky := Sky.new()
	sky.sky_material = sky_material
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.light_energy = sun_energy
	sun.light_color = Color(1.0, 0.9, 0.75)
	add_child(sun)
	var to_sun := Vector3(0.2, 0.28, -0.9).normalized()
	sun.global_transform = Transform3D(Basis.looking_at(-to_sun), Vector3.ZERO)

	var ground_material := StandardMaterial3D.new()
	ground_material.albedo_color = Color(0.3, 0.4, 0.25)
	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(200, 200)
	ground.mesh = plane
	ground.material_override = ground_material
	add_child(ground)

	var stone := StandardMaterial3D.new()
	stone.albedo_color = Color(0.35, 0.33, 0.3)
	for i in 12:
		var col := MeshInstance3D.new()
		var cm := CylinderMesh.new()
		cm.top_radius = 0.5
		cm.bottom_radius = 0.6
		cm.height = 8.0
		col.mesh = cm
		col.material_override = stone
		col.position = Vector3(-14.0 + (i % 6) * 5.5, 4.0, -8.0 - (i / 6) * 9.0)
		add_child(col)

	if preset > 0:
		var zone := FogZone3D.new()
		zone.shape = FogZone3D.SHAPE_ELLIPSOID if shape == "sphere" else FogZone3D.SHAPE_BOX
		zone.size = Vector3(40, 6, 40)
		zone.preset = preset
		if density >= 0.0:
			zone.density = density
		zone.position = Vector3(0, 2.8, -14)
		add_child(zone)

	var cam := Camera3D.new()
	cam.fov = 70.0
	match camera_name:
		"inside":
			cam.position = Vector3(0, 1.7, -8.0)
			cam.look_at_from_position(cam.position, Vector3(0, 2.0, -30.0))
		"side":
			cam.position = Vector3(-30, 3.0, -14.0)
			cam.look_at_from_position(cam.position, Vector3(0, 1.5, -14.0))
		_:
			cam.position = Vector3(0, 1.7, 8.0)
			cam.look_at_from_position(cam.position, Vector3(0, 2.0, -20.0))
	add_child(cam)
	cam.current = true
	get_viewport().scaling_3d_scale = scale

	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	if timing > 0:
		var t0 := Time.get_ticks_usec()
		for i in timing:
			await RenderingServer.frame_post_draw
		print("FRAME_MS ", float(Time.get_ticks_usec() - t0) / 1000.0 / timing)
	var image := get_viewport().get_texture().get_image()
	image.save_png(out)
	print("SAVED ", out)
	get_tree().quit()
