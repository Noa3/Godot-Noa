extends Node3D

# A dark hall with a spotlight (cone beam), a lamp (glow ball) and a column in the beam, to look at LightBeam3D.
# User arguments (after "--"):
#   --nobeam              do not add the LightBeam3D nodes (the plain scene)
#   --camera=<name>       front (default), side, inside (inside the cone), under (looking up the cone)
#   --dust=<0..1>         dust amount (default 0.3)
#   --strength=<x>        beam strength (default 1)
#   --steps=<n>           ray-march steps (default 20)
#   --shadows=0|1         the beam is cut by the shadow map of the light (default 1)
#   --plate               a plate inside the cone: with shadows it cuts a dark shaft out of the beam
#   --spotcolor=r,g,b     colour of the spotlight (default 1,0.9,0.75)
#   --off                 turn the spotlight off (the beam must go with it)
#   --scale=<0.5..1>      render scale of the 3D view (default 1)
#   --time=<n>            print the frame time of n frames after the warm-up
#   --out=<file.png>      where to save the screenshot
#   --frames=<n>          frames to wait before the screenshot (default 20)

func _ready() -> void:
	var beam := true
	var camera_name := "front"
	var dust := 0.3
	var strength := 1.0
	var steps := 20
	var off := false
	var shadows := true
	var plate := false
	var spot_color := Color(1.0, 0.9, 0.75)
	var scale := 1.0
	var out := "user://shot.png"
	var frames := 20
	var timing := 0
	for a in OS.get_cmdline_user_args():
		if a == "--nobeam":
			beam = false
		elif a.begins_with("--camera="):
			camera_name = a.substr(9)
		elif a.begins_with("--dust="):
			dust = float(a.substr(7))
		elif a.begins_with("--strength="):
			strength = float(a.substr(11))
		elif a.begins_with("--steps="):
			steps = int(a.substr(8))
		elif a.begins_with("--shadows="):
			shadows = int(a.substr(10)) != 0
		elif a.begins_with("--spotcolor="):
			var c := a.substr(12).split_floats(",")
			spot_color = Color(c[0], c[1], c[2])
		elif a == "--plate":
			plate = true
		elif a == "--off":
			off = true
		elif a.begins_with("--scale="):
			scale = float(a.substr(8))
		elif a.begins_with("--time="):
			timing = int(a.substr(7))
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.01, 0.012, 0.02)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.25, 0.28, 0.35)
	env.ambient_light_energy = 0.15
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var stone := StandardMaterial3D.new()
	stone.albedo_color = Color(0.45, 0.43, 0.4)
	var floor_mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(40, 40)
	floor_mesh.mesh = plane
	floor_mesh.material_override = stone
	add_child(floor_mesh)
	var back := MeshInstance3D.new()
	var back_mesh := BoxMesh.new()
	back_mesh.size = Vector3(40, 12, 1)
	back.mesh = back_mesh
	back.material_override = stone
	back.position = Vector3(0, 6, -12)
	add_child(back)
	var column := MeshInstance3D.new()
	var column_mesh := CylinderMesh.new()
	column_mesh.top_radius = 0.6
	column_mesh.bottom_radius = 0.6
	column_mesh.height = 5.0
	column.mesh = column_mesh
	column.material_override = stone
	column.position = Vector3(1.4, 2.5, -4.0)
	add_child(column)

	if plate:
		var plate_mesh := MeshInstance3D.new()
		var plate_box := BoxMesh.new()
		plate_box.size = Vector3(2.2, 0.15, 1.2)
		plate_mesh.mesh = plate_box
		plate_mesh.material_override = stone
		plate_mesh.position = Vector3(-2.3, 4.2, -3.3)
		add_child(plate_mesh)

	# The spotlight hangs high and points down and a little forward.
	var spot := SpotLight3D.new()
	spot.light_energy = 6.0
	spot.spot_range = 14.0
	spot.spot_angle = 24.0
	spot.light_color = spot_color
	spot.shadow_enabled = true
	spot.position = Vector3(-2.0, 8.0, -3.0)
	spot.rotation_degrees = Vector3(-75, 0, 0)
	spot.visible = not off
	add_child(spot)

	var lamp := OmniLight3D.new()
	lamp.light_energy = 2.0
	lamp.omni_range = 4.0
	lamp.light_color = Color(0.6, 0.8, 1.0)
	lamp.position = Vector3(5.0, 1.8, -6.0)
	add_child(lamp)
	var bulb := MeshInstance3D.new()
	var bulb_mesh := SphereMesh.new()
	bulb_mesh.radius = 0.12
	bulb_mesh.height = 0.24
	bulb.mesh = bulb_mesh
	var bulb_material := StandardMaterial3D.new()
	bulb_material.albedo_color = Color(0, 0, 0)
	bulb_material.emission_enabled = true
	bulb_material.emission = Color(0.6, 0.8, 1.0)
	bulb_material.emission_energy_multiplier = 8.0
	bulb.material_override = bulb_material
	lamp.add_child(bulb)

	if beam:
		var cone := LightBeam3D.new()
		cone.dust = dust
		cone.strength = strength
		cone.steps = steps
		cone.receive_shadows = shadows
		spot.add_child(cone)
		var halo := LightBeam3D.new()
		halo.strength = strength
		halo.steps = steps
		halo.receive_shadows = shadows
		lamp.add_child(halo)

	var cam := Camera3D.new()
	cam.fov = 70.0
	match camera_name:
		"side":
			cam.position = Vector3(-12, 3.0, -3.0)
			cam.look_at_from_position(cam.position, Vector3(-2, 3.0, -3.0))
		"inside":
			cam.position = Vector3(-2.0, 3.0, -2.0)
			cam.look_at_from_position(cam.position, Vector3(-1.5, 0.0, -4.0))
		"under":
			cam.position = Vector3(-2.0, 0.5, -3.0)
			cam.look_at_from_position(cam.position, Vector3(-2.0, 8.0, -3.1))
		_:
			cam.position = Vector3(0, 1.8, 6.0)
			cam.look_at_from_position(cam.position, Vector3(0, 2.0, -4.0))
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
