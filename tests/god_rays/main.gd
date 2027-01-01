extends Node3D

# A low sun in front of the camera, a row of dark columns and a ground to look at the light shafts of the
# post-processing module. User arguments (after "--"):
#   --rays=<strength>     add a volume with PostProcessGodRays at this strength (default: no volume)
#   --elevation=<deg>     height of the sun above the horizon (default 12)
#   --azimuth=<deg>       sun direction left (-) or right (+) of the view direction (default 0)
#   --yaw=<deg>           turn the camera away from the sun (default 0)
#   --spread=<deg>        spread angle of the effect (default 40)
#   --reach=<0.1..1>      reach of the shafts (default 0.8)
#   --samples=<n>         samples per pixel (default 48)
#   --fade=<m>            fade distance (default 20)
#   --shadow              follow the shadow map of the sun (Forward+ and Mobile) instead of the screen
#   --sdist=<m>           longest march of the shadow version (default 100)
#   --ssamples=<n>        steps per pixel of the shadow version (default 24)
#   --down=<1..4>         pixels per shaft pixel of the shadow version (default 2)
#   --aniso=<0..0.95>     how much the light scatters toward the sun in the shadow version (default 0.6)
#   --slats               a fence of upright slats in front of the camera, for the light to fall through
#   --hut                 a closed hut around the camera with a window in the right wall; use with --azimuth=90, the
#                         sun is then hidden and off the screen and the light falls through the window
#   --side                a fence of slats along the right side of the view; use with --azimuth=90 for light falling
#                         through it across the view, with the sun off the screen
#   --passes=<n>          print the GPU time of every pass of the light shafts, averaged over n frames (needs a real GPU)
#   --seq=<n>             save n frames named <out>_<i>.png, turning the camera by --turn degrees between frames
#   --turn=<deg>          turn per frame of the sequence (default 0.25)
#   --taa                 anti-aliasing with temporal accumulation (the shadow version then varies its noise per frame)
#   --manual              do not use the light, use a direction of the override instead
#   --disabled            turn the PostProcess singleton off
#   --scale=<0.5..1>      render scale of the 3D view (default 1)
#   --night               dim the light to 0 (the shafts must vanish)
#   --time=<n>            print the frame time of n frames after the warm-up
#   --out=<file.png>      where to save the screenshot
#   --frames=<n>          frames to wait before the screenshot (default 20)

func _ready() -> void:
	var rays := -1.0
	var elevation := 12.0
	var azimuth := 0.0
	var yaw := 0.0
	var spread := 40.0
	var reach := 0.8
	var samples := 48
	var fade := 20.0
	var shadow := false
	var slats := false
	var side := false
	var hut := false
	var seq := 0
	var passes := 0
	var turn := 0.25
	var taa := false
	var sdist := 100.0
	var ssamples := 24
	var down := 2
	var aniso := 0.6
	var manual := false
	var disabled := false
	var night := false
	var scale := 1.0
	var out := "user://shot.png"
	var frames := 20
	var timing := 0
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--rays="):
			rays = float(a.substr(7))
		elif a.begins_with("--elevation="):
			elevation = float(a.substr(12))
		elif a.begins_with("--azimuth="):
			azimuth = float(a.substr(10))
		elif a.begins_with("--yaw="):
			yaw = float(a.substr(6))
		elif a.begins_with("--spread="):
			spread = float(a.substr(9))
		elif a.begins_with("--reach="):
			reach = float(a.substr(8))
		elif a.begins_with("--samples="):
			samples = int(a.substr(10))
		elif a.begins_with("--fade="):
			fade = float(a.substr(7))
		elif a.begins_with("--passes="):
			passes = int(a.substr(9))
		elif a.begins_with("--seq="):
			seq = int(a.substr(6))
		elif a.begins_with("--turn="):
			turn = float(a.substr(7))
		elif a == "--taa":
			taa = true
		elif a == "--hut":
			hut = true
		elif a == "--side":
			side = true
		elif a == "--slats":
			slats = true
		elif a == "--shadow":
			shadow = true
		elif a.begins_with("--sdist="):
			sdist = float(a.substr(8))
		elif a.begins_with("--ssamples="):
			ssamples = int(a.substr(11))
		elif a.begins_with("--down="):
			down = int(a.substr(7))
		elif a.begins_with("--aniso="):
			aniso = float(a.substr(8))
		elif a == "--manual":
			manual = true
		elif a == "--disabled":
			disabled = true
		elif a == "--night":
			night = true
		elif a.begins_with("--scale="):
			scale = float(a.substr(8))
		elif a.begins_with("--time="):
			timing = int(a.substr(7))
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))

	var sky_material := ProceduralSkyMaterial.new()
	sky_material.sky_top_color = Color(0.25, 0.45, 0.8)
	sky_material.sky_horizon_color = Color(0.75, 0.8, 0.85)
	sky_material.ground_horizon_color = Color(0.5, 0.5, 0.5)
	sky_material.ground_bottom_color = Color(0.2, 0.2, 0.2)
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

	var to_sun := Vector3(sin(deg_to_rad(azimuth)) * cos(deg_to_rad(elevation)), sin(deg_to_rad(elevation)), -cos(deg_to_rad(azimuth)) * cos(deg_to_rad(elevation))).normalized()
	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.light_energy = 0.0 if night else 1.0
	sun.light_color = Color(1.0, 0.92, 0.8)
	add_child(sun)
	sun.global_transform = Transform3D(Basis.looking_at(-to_sun), Vector3.ZERO)

	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(200, 200)
	ground.mesh = plane
	var gm := StandardMaterial3D.new()
	gm.albedo_color = Color(0.35, 0.4, 0.3)
	ground.material_override = gm
	add_child(ground)

	# A row of dark columns between the camera and the sun, a wall further away.
	var dark := StandardMaterial3D.new()
	dark.albedo_color = Color(0.12, 0.1, 0.08)
	for i in 9:
		var col := MeshInstance3D.new()
		var cm := CylinderMesh.new()
		cm.top_radius = 0.5
		cm.bottom_radius = 0.6
		cm.height = 14.0
		col.mesh = cm
		col.material_override = dark
		col.position = Vector3(-16.0 + i * 4.0, 7.0, -14.0 - (i % 3) * 3.0)
		add_child(col)
	var wall := MeshInstance3D.new()
	var wm := BoxMesh.new()
	wm.size = Vector3(6, 8, 1)
	wall.mesh = wm
	wall.material_override = dark
	wall.position = Vector3(8.0, 4.0, -40.0)
	add_child(wall)
	if slats:
		for i in 25:
			var slat := MeshInstance3D.new()
			var sm := BoxMesh.new()
			sm.size = Vector3(0.3, 7.0, 0.3)
			slat.mesh = sm
			slat.material_override = dark
			slat.position = Vector3(-12.0 + i * 1.0, 3.5, -7.0)
			add_child(slat)
	if side:
		for i in 40:
			var slat := MeshInstance3D.new()
			var sm := BoxMesh.new()
			sm.size = Vector3(0.3, 9.0, 0.3)
			slat.mesh = sm
			slat.material_override = dark
			slat.position = Vector3(7.0, 4.5, 3.0 - i * 1.0)
			add_child(slat)
	if hut:
		env.ambient_light_energy = 0.2
		var wall_mat := StandardMaterial3D.new()
		wall_mat.albedo_color = Color(0.55, 0.5, 0.45)
		# x, y, z of the center and the size of every piece: back, left, front, roof, right wall around the window.
		var pieces := [
			[Vector3(0, 2.5, -10), Vector3(12.3, 5, 0.3)],
			[Vector3(-6, 2.5, -3), Vector3(0.3, 5, 14)],
			[Vector3(0, 2.5, 4), Vector3(12.3, 5, 0.3)],
			[Vector3(0, 5.1, -3), Vector3(12.3, 0.3, 14.3)],
			[Vector3(6, 0.5, -3), Vector3(0.3, 1, 14)],
			[Vector3(6, 4.5, -3), Vector3(0.3, 1, 14)],
			[Vector3(6, 2.5, -7.3), Vector3(0.3, 3, 5.4)],
			[Vector3(6, 2.5, 0.3), Vector3(0.3, 3, 7.4)],
		]
		for piece in pieces:
			var box := MeshInstance3D.new()
			var bm := BoxMesh.new()
			bm.size = piece[1]
			box.mesh = bm
			box.material_override = wall_mat
			box.position = piece[0]
			add_child(box)
	var near := MeshInstance3D.new()
	var nm := BoxMesh.new()
	nm.size = Vector3(1, 1, 1)
	near.mesh = nm
	near.position = Vector3(2.0, 0.5, -4.0)
	add_child(near)

	var cam := Camera3D.new()
	cam.position = Vector3(0, 1.7, 0)
	cam.rotation_degrees = Vector3(4.0, yaw, 0)
	cam.fov = 75.0
	add_child(cam)
	cam.current = true
	get_viewport().scaling_3d_scale = scale
	if taa:
		get_viewport().use_taa = true

	if rays >= 0.0:
		var god := PostProcessGodRays.new()
		god.strength = rays
		god.spread = spread
		god.reach = reach
		god.samples = samples
		god.fade_distance = fade
		god.use_shadow_map = shadow
		god.shadow_distance = sdist
		god.shadow_samples = ssamples
		god.shadow_downscale = down
		god.shadow_anisotropy = aniso
		if manual:
			god.use_directional_light = false
			god.sun_direction = to_sun
		var profile := PostProcessProfile.new()
		profile.add_override(god)
		var vol := PostProcessVolume3D.new()
		vol.profile = profile
		add_child(vol)
	if disabled:
		PostProcess.enabled = false

	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	if timing > 0:
		var t0 := Time.get_ticks_usec()
		for i in timing:
			await RenderingServer.frame_post_draw
		print("FRAME_MS ", float(Time.get_ticks_usec() - t0) / 1000.0 / timing)
	if passes > 0:
		var device := RenderingServer.get_rendering_device()
		var totals := {}
		var counted := 0
		for i in passes:
			await RenderingServer.frame_post_draw
			# The times of the frame before: every "God rays" stamp lasts until the next stamp of any name.
			var count := device.get_captured_timestamps_count()
			for k in count - 1:
				var name := device.get_captured_timestamp_name(k)
				if name.begins_with("God rays:") and name != "God rays: end":
					var ms := float(device.get_captured_timestamp_gpu_time(k + 1) - device.get_captured_timestamp_gpu_time(k)) / 1000000.0
					totals[name] = totals.get(name, 0.0) + ms
			counted += 1
		for name in totals:
			print("GPU_MS ", name, " ", totals[name] / counted)
		if totals.is_empty():
			print("GPU_MS no timestamps (needs a GPU driver that supports them)")
	if seq > 0:
		for i in seq:
			cam.rotation_degrees.y = yaw + turn * i
			await RenderingServer.frame_post_draw
			await RenderingServer.frame_post_draw
			get_viewport().get_texture().get_image().save_png(out.get_basename() + "_%03d.png" % i)
		print("SAVED sequence ", out)
		get_tree().quit()
		return
	var image := get_viewport().get_texture().get_image()
	image.save_png(out)
	print("SAVED ", out)
	get_tree().quit()
