extends Node3D

# A small scene with fine detail (stripes, thin poles, a checker floor) and a slowly moving camera, to compare the
# temporal upscalers against native resolution. The camera pose only depends on the frame number, so every mode ends up
# at the same pose.
# User arguments (after "--"):
#   --mode=<none|bilinear|fsr1|fsr2|fsr3|plugin>   upscaler (default none)
#   --scale=<0.25..1>                       3D render scale (default 0.5)
#   --sharp=<0..2>                          fsr_sharpness (default 0.2)
#   --frames=<n>                            number of frames to run before the screenshot (default 40)
#   --static                                keep the camera still
#   --out=<file.png>                        where to save the screenshot

func _ready() -> void:
	var mode := "none"
	var scale := 0.5
	var sharp := 0.2
	var frames := 40
	var static_camera := false
	var out := "user://shot.png"
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--mode="):
			mode = a.substr(7)
		elif a.begins_with("--scale="):
			scale = float(a.substr(8))
		elif a.begins_with("--sharp="):
			sharp = float(a.substr(8))
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a == "--static":
			static_camera = true
		elif a.begins_with("--out="):
			out = a.substr(6)

	var vp := get_viewport()
	match mode:
		"none":
			vp.scaling_3d_scale = 1.0
		"bilinear":
			vp.scaling_3d_mode = Viewport.SCALING_3D_MODE_BILINEAR
			vp.scaling_3d_scale = scale
		"fsr1":
			vp.scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR
			vp.scaling_3d_scale = scale
		"fsr2":
			vp.scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR2
			vp.scaling_3d_scale = scale
		"fsr3":
			vp.scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR3
			vp.scaling_3d_scale = scale
		"plugin":
			vp.scaling_3d_mode = Viewport.SCALING_3D_MODE_PLUGIN
			vp.scaling_3d_scale = scale
	vp.fsr_sharpness = sharp
	print("MODE ", mode, " enum=", vp.scaling_3d_mode, " scale=", vp.scaling_3d_scale)

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.45, 0.6, 0.85)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.5, 0.55, 0.65)
	env.ambient_light_energy = 0.6
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-45, 35, 0)
	sun.light_energy = 1.4
	sun.shadow_enabled = true
	add_child(sun)

	# Checker floor.
	var img := Image.create(128, 128, true, Image.FORMAT_RGB8)
	for y in 128:
		for x in 128:
			var v := 0.85 if (x / 8 + y / 8) % 2 == 0 else 0.2
			img.set_pixel(x, y, Color(v, v, v))
	img.generate_mipmaps()
	var floor_mesh := PlaneMesh.new()
	floor_mesh.size = Vector2(40, 40)
	var floor_inst := MeshInstance3D.new()
	floor_inst.mesh = floor_mesh
	var fm := StandardMaterial3D.new()
	fm.albedo_texture = ImageTexture.create_from_image(img)
	fm.uv1_scale = Vector3(20, 20, 1)
	floor_inst.material_override = fm
	add_child(floor_inst)

	# Boxes with stripes, thin poles and a sphere.
	var stripes := Image.create(64, 64, true, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			var v := 1.0 if (x / 2) % 2 == 0 else 0.1
			stripes.set_pixel(x, y, Color(v, 0.4 + 0.5 * v, 0.2))
	stripes.generate_mipmaps()
	var sm := StandardMaterial3D.new()
	sm.albedo_texture = ImageTexture.create_from_image(stripes)
	for i in 5:
		var box := MeshInstance3D.new()
		var bm := BoxMesh.new()
		bm.size = Vector3(1.5, 1.5 + i * 0.3, 1.5)
		box.mesh = bm
		box.material_override = sm
		box.position = Vector3(-6 + i * 3.0, 0.75 + i * 0.15, -4 - (i % 2) * 2.0)
		add_child(box)
	for i in 8:
		var pole := MeshInstance3D.new()
		var cm := CylinderMesh.new()
		cm.top_radius = 0.03
		cm.bottom_radius = 0.03
		cm.height = 3.0
		pole.mesh = cm
		var pmat := StandardMaterial3D.new()
		pmat.albedo_color = Color(0.9, 0.9, 0.9)
		pole.material_override = pmat
		pole.position = Vector3(-7 + i * 2.0, 1.5, -1.5)
		add_child(pole)
	var ball := MeshInstance3D.new()
	ball.mesh = SphereMesh.new()
	var bmat := StandardMaterial3D.new()
	bmat.albedo_color = Color(0.8, 0.2, 0.2)
	bmat.metallic = 0.3
	bmat.roughness = 0.35
	ball.material_override = bmat
	ball.position = Vector3(1.5, 0.5, -1.0)
	add_child(ball)

	var cam := Camera3D.new()
	add_child(cam)
	cam.current = true

	for i in frames:
		var t := 0.0 if static_camera else float(i) * 0.012
		cam.position = Vector3(sin(t) * 9.0, 2.6, 8.0 - cos(t) * 1.5)
		cam.look_at(Vector3(0, 1.0, -3.0))
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var image := get_viewport().get_texture().get_image()
	image.save_png(out)
	print("SAVED ", out)
	get_tree().quit()
