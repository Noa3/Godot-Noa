extends Node3D

# A small valley with columns, a low sun and a FogZone3D, to look at the fog zone presets.
# User arguments (after "--"):
#   --preset=<0..4>       fog preset (default 1, 0 = no fog zone at all)
#   --shape=box|sphere    shape of the zone (default box)
#   --camera=front|inside|side   where the camera is (default front)
#   --sun=<0..1>          energy of the sun (default 1)
#   --density=<x>         override the density
#   --light=0|1           the zone receives light (default 1)
#   --shadows=0|1         the zone receives shadows (default 1)
#   --lamp=<0|1|2>        a coloured lamp in the fog: 1 = omni, 2 = spot (default 0)
#   --shadow_steps=<n>    steps of the shadow rays (default 8)
#   --scene=valley|hall  the scene (default valley); hall = a room with windows, the sun outside
#   --maps=0|1            shadow maps instead of the picture (default 1; Compat always uses the picture)
#   --pillar=0|1          a pillar just behind the lamp (hall): its shadow shows in the fog
#   --yaw=<deg>           turn the camera by this angle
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
	var receive_light := true
	var receive_shadows := true
	var lamp := 0
	var shadow_steps := 12
	var scene_name := "valley"
	var maps := true
	var pillar := false
	var yaw := 0.0
	var shadow_thick := 3.0
	var shadow_dist := 30.0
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
		elif a.begins_with("--light="):
			receive_light = int(a.substr(8)) != 0
		elif a.begins_with("--shadows="):
			receive_shadows = int(a.substr(10)) != 0
		elif a.begins_with("--lamp="):
			lamp = int(a.substr(7))
		elif a.begins_with("--shadow_steps="):
			shadow_steps = int(a.substr(15))
		elif a.begins_with("--maps="):
			maps = int(a.substr(7)) != 0
		elif a.begins_with("--pillar="):
			pillar = int(a.substr(9)) != 0
		elif a.begins_with("--yaw="):
			yaw = float(a.substr(6))
		elif a.begins_with("--scene="):
			scene_name = a.substr(8)
		elif a.begins_with("--thick="):
			shadow_thick = float(a.substr(8))
		elif a.begins_with("--dist="):
			shadow_dist = float(a.substr(7))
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

	if scene_name == "hall":
		to_sun = Vector3(0.3, 0.14, -0.95).normalized()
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
	if scene_name == "hall":
		# A hall 16 m wide and 24 m long, the far wall has three tall windows. Seen from inside.
		var boxes := [
			[Vector3(0, -0.25, -12), Vector3(16, 0.5, 24)], # floor
			[Vector3(0, 8.25, -12), Vector3(16, 0.5, 24)], # ceiling
			[Vector3(-8.25, 4, -12), Vector3(0.5, 8, 24)], # left wall
			[Vector3(8.25, 4, -12), Vector3(0.5, 8, 24)], # right wall
			[Vector3(0, 4, 0.25), Vector3(16, 8, 0.5)], # back wall behind the camera
			[Vector3(-7, 4, -24.25), Vector3(2, 8, 0.5)], # far wall pieces between the windows
			[Vector3(-2.3, 4, -24.25), Vector3(2.4, 8, 0.5)],
			[Vector3(2.3, 4, -24.25), Vector3(2.4, 8, 0.5)],
			[Vector3(7, 4, -24.25), Vector3(2, 8, 0.5)],
			[Vector3(0, 0.9, -24.25), Vector3(16, 1.8, 0.5)], # window sills
			[Vector3(0, 7.4, -24.25), Vector3(16, 1.2, 0.5)], # above
		]
		var wall := StandardMaterial3D.new()
		wall.albedo_color = Color(0.6, 0.57, 0.52)
		for b in boxes:
			var mi := MeshInstance3D.new()
			var bm := BoxMesh.new()
			bm.size = b[1]
			mi.mesh = bm
			mi.material_override = wall
			mi.position = b[0]
			add_child(mi)
		ground.visible = false
	for i in (0 if scene_name == "hall" else 12):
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
		if scene_name == "hall":
			zone.size = Vector3(15.6, 7.6, 23.6)
		zone.preset = preset
		if density >= 0.0:
			zone.density = density
		zone.position = Vector3(0, 2.8, -14)
		if scene_name == "hall":
			zone.position = Vector3(0, 4, -12)
		zone.receive_light = receive_light
		zone.receive_shadows = receive_shadows
		zone.shadow_steps = shadow_steps
		zone.use_shadow_maps = maps
		zone.shadow_thickness = shadow_thick
		zone.shadow_distance = shadow_dist
		add_child(zone)

	if pillar and scene_name == "hall":
		var pm := MeshInstance3D.new()
		var pb := BoxMesh.new()
		pb.size = Vector3(1.2, 7.5, 1.2)
		pm.mesh = pb
		pm.material_override = stone
		pm.position = Vector3(3.5, 3.75, -11.5)
		add_child(pm)

	if lamp > 0:
		var l: Light3D
		if lamp == 2:
			l = SpotLight3D.new()
			l.spot_angle = 35.0
			l.spot_range = 22.0
			l.position = Vector3(-5.5, 6.0, -3.0)
			l.look_at_from_position(l.position, Vector3(-5.5, 0.0, -9.0))
		else:
			l = OmniLight3D.new()
			l.omni_range = 14.0
			l.position = Vector3(2.75, 3.0, -12.0)
			if scene_name == "hall":
				l.position = Vector3(3.5, 2.0, -9.0)
		l.light_color = Color(1.0, 0.25, 0.2)
		l.light_energy = 2.5
		l.shadow_enabled = true
		add_child(l)
		if lamp == 3:
			# Three lamps in different colours along the hall.
			l.position = Vector3(-4.0, 2.0, -6.0)
			var colors := [Color(0.3, 0.5, 1.0), Color(0.3, 1.0, 0.4)]
			for k in 2:
				var extra := OmniLight3D.new()
				extra.omni_range = 14.0
				extra.light_color = colors[k]
				extra.light_energy = 2.5
				extra.shadow_enabled = true
				extra.position = Vector3(3.5 - k * 7.0, 2.0, -12.0 - k * 4.0)
				add_child(extra)

	var cam := Camera3D.new()
	cam.fov = 70.0
	match camera_name:
		"inside":
			cam.position = Vector3(0, 1.7, -8.0)
			cam.look_at_from_position(cam.position, Vector3(0, 2.0, -30.0))
		"side":
			cam.position = Vector3(-30, 3.0, -14.0)
			cam.look_at_from_position(cam.position, Vector3(0, 1.5, -14.0))
		_ when scene_name == "hall":
			cam.position = Vector3(0, 2.2, -1.5)
			cam.look_at_from_position(cam.position, Vector3(0, 3.0, -24.0))
		_:
			cam.position = Vector3(0, 1.7, 8.0)
			cam.look_at_from_position(cam.position, Vector3(0, 2.0, -20.0))
	cam.rotate_y(deg_to_rad(-yaw))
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
