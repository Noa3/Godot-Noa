extends Node3D

# A bright and a dark panel side by side, both with the same stripe pattern, to look at local exposure.
# User arguments (after "--"):
#   --local=<0..1>        add a volume with PostProcessLocalExposure at this intensity (default: no volume)
#   --shadows=<0..1>      shadow lift (default 0.3)
#   --highlights=<0..1>   highlight compression (default 0.3)
#   --max=<stops>         limit in stops (default 2)
#   --radius=<0..0.5>     blur radius (default 0.1)
#   --edge=<0..1>         edge preservation (default 0.6)
#   --ramp                the dark panel shows a smooth gradient instead of stripes (to look for banding)
#   --disabled            turn the PostProcess singleton off
#   --scale=<0.5..2>      render scale of the 3D view (default 1); above 1 the supersample filter
#                         (project setting rendering/scaling_3d/supersample_filter) has an effect, at 1 or below it changes nothing
#   --pan=<n>             move a small, very bright quad across the view in n frames and print the mean of a fixed patch
#                         every frame (PAN <frame> <value>), to look for flicker
#   --out=<file.png>      where to save the screenshot
#   --frames=<n>          frames to wait before the screenshot (default 20)

func _ready() -> void:
	var local := -1.0
	var shadows := 0.3
	var highlights := 0.3
	var max_stops := 2.0
	var radius := 0.1
	var edge := 0.6
	var disabled := false
	var scale := 1.0
	var out := "user://shot.png"
	var frames := 20
	var pan := 0
	var ramp := false
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--local="):
			local = float(a.substr(8))
		elif a.begins_with("--shadows="):
			shadows = float(a.substr(10))
		elif a.begins_with("--highlights="):
			highlights = float(a.substr(13))
		elif a.begins_with("--max="):
			max_stops = float(a.substr(6))
		elif a.begins_with("--radius="):
			radius = float(a.substr(9))
		elif a.begins_with("--edge="):
			edge = float(a.substr(7))
		elif a == "--disabled":
			disabled = true
		elif a.begins_with("--scale="):
			scale = float(a.substr(8))
		elif a == "--ramp":
			ramp = true
		elif a.begins_with("--pan="):
			pan = int(a.substr(6))
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	# Stripes: alternating full and half brightness (8-bit, so the glow is in the energy multiplier).
	var img := Image.create(64, 64, false, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			var v := 1.0 if (x / 4 + y / 4) % 2 == 0 else 0.5
			img.set_pixel(x, y, Color(v, v, v))
	var tex := ImageTexture.create_from_image(img)

	var ramp_img := Image.create(256, 1, false, Image.FORMAT_RGB8)
	for x in 256:
		var g := lerpf(0.3, 1.0, x / 255.0)
		ramp_img.set_pixel(x, 0, Color(g, g, g))
	var ramp_tex := ImageTexture.create_from_image(ramp_img)

	for i in 2:
		var quad := MeshInstance3D.new()
		var mesh := QuadMesh.new()
		mesh.size = Vector2(16, 14)
		quad.mesh = mesh
		var m := StandardMaterial3D.new()
		m.albedo_color = Color(0, 0, 0)
		m.emission_enabled = true
		m.emission_texture = ramp_tex if (ramp and i == 1) else tex
		m.emission_energy_multiplier = 3.0 if i == 0 else 0.03
		m.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR if (ramp and i == 1) else BaseMaterial3D.TEXTURE_FILTER_NEAREST
		quad.material_override = m
		quad.position = Vector3(-8.0 if i == 0 else 8.0, 0, 0)
		add_child(quad)

	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 8.0)
	add_child(cam)
	cam.current = true
	get_viewport().scaling_3d_scale = scale

	if local >= 0.0:
		var le := PostProcessLocalExposure.new()
		le.intensity = local
		le.shadows = shadows
		le.highlights = highlights
		le.max_stops = max_stops
		le.blur_radius = radius
		le.edge_preserve = edge
		var profile := PostProcessProfile.new()
		profile.add_override(le)
		var vol := PostProcessVolume3D.new()
		vol.profile = profile
		add_child(vol)
	if disabled:
		PostProcess.enabled = false

	if pan > 0:
		var lamp := MeshInstance3D.new()
		var lamp_mesh := QuadMesh.new()
		lamp_mesh.size = Vector2(0.4, 0.4)
		lamp.mesh = lamp_mesh
		var lm := StandardMaterial3D.new()
		lm.albedo_color = Color(0, 0, 0)
		lm.emission_enabled = true
		lm.emission = Color(1, 1, 1)
		lm.emission_energy_multiplier = 30.0
		lamp.material_override = lm
		lamp.position = Vector3(8.0, 0, 0.5)
		add_child(lamp)
		for i in 5:
			await get_tree().process_frame
		for i in pan:
			lamp.position.x = lerpf(8.0, -8.0, float(i) / float(pan))
			await RenderingServer.frame_post_draw
			var img_i := get_viewport().get_texture().get_image()
			var patch := img_i.get_region(Rect2i(700, 380, 200, 100))
			var sum := 0.0
			for y in patch.get_height():
				for x in patch.get_width():
					sum += patch.get_pixel(x, y).get_luminance()
			print("PAN ", i, " ", sum / float(patch.get_width() * patch.get_height()))
		get_tree().quit()
		return

	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var image := get_viewport().get_texture().get_image()
	image.save_png(out)
	print("SAVED ", out)
	get_tree().quit()
