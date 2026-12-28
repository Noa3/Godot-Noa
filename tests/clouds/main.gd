extends Node3D

# Draws the atmosphere sky with a cloud layer and saves a screenshot, or prints numbers.
# User arguments (after "--"):
#   --sun=<deg>         sun elevation in degrees (default 40)
#   --pitch=<deg>       camera pitch (default 25)
#   --yaw=<deg>         camera yaw, 0 looks towards the sun (default 0)
#   --coverage=<0..1>   cloud coverage (default 0.5)
#   --density=<x>       cloud density (default 1)
#   --detail=<0..1>
#   --quality=<0..3>    Low, Medium, High, Ultra (default 1)
#   --boost=<0..1>      weather boost
#   --windspeed=<m/s>   wind speed used together with --time (default 10)
#   --live              leave the wind on (update_interval 0.05 s), to check that clouds move by themselves while the game runs
#   --time=<s>          let the wind move the clouds for this many seconds before the picture
#   --noclouds          sky without a cloud layer
#   --ground            a ground plane and some boxes
#   --shadows           add CloudShadows3D (needs --ground)
#   --cscale=<km>       size of the pattern of clear and cloudy areas (default 40), smaller for shadow tests
#   --scale=<km>        size of one cloud puff (default 6)
#   --check             look straight down from 700 m with shadows and print how well the picture matches the CPU shadow
#   --dumpcover=<file>  write the CPU cloud cover for a grid of pixels (x y cover), to compare with the picture
#   --sphere            a mirror sphere in front of the camera (look at it with --pitch=5), to see the clouds in the reflection
#   --weather=<0..1>    a SurfaceWeather node with wetness at this value, linked to the layer (prints the weather boost)
#   --energy=<x>        background energy multiplier of the environment (default 1)
#   --out=<file.png>    screenshot file
#   --frames=<n>        frames to wait (default 20)

func _ready() -> void:
	var sun_deg := 40.0
	var pitch := 25.0
	var yaw := 0.0
	var coverage := 0.5
	var density := 1.0
	var detail := 0.5
	var quality := 1
	var boost := 0.0
	var wind_time := 0.0
	var live := false
	var windspeed := 10.0
	var no_clouds := false
	var ground := false
	var shadows := false
	var energy := 1.0
	var weather := -1.0
	var sphere := false
	var dumpcover := ""
	var check := false
	var cscale := 40.0
	var scale := 6.0
	var out := "user://shot.png"
	var frames := 20
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--sun="):
			sun_deg = float(a.substr(6))
		elif a.begins_with("--pitch="):
			pitch = float(a.substr(8))
		elif a.begins_with("--yaw="):
			yaw = float(a.substr(6))
		elif a.begins_with("--coverage="):
			coverage = float(a.substr(11))
		elif a.begins_with("--density="):
			density = float(a.substr(10))
		elif a.begins_with("--detail="):
			detail = float(a.substr(9))
		elif a.begins_with("--quality="):
			quality = int(a.substr(10))
		elif a.begins_with("--boost="):
			boost = float(a.substr(8))
		elif a == "--live":
			live = true
		elif a.begins_with("--windspeed="):
			windspeed = float(a.substr(12))
		elif a.begins_with("--time="):
			wind_time = float(a.substr(7))
		elif a.begins_with("--dumpcover="):
			dumpcover = a.substr(12)
		elif a.begins_with("--weather="):
			weather = float(a.substr(10))
		elif a == "--sphere":
			sphere = true
		elif a == "--check":
			check = true
		elif a.begins_with("--cscale="):
			cscale = float(a.substr(9))
		elif a.begins_with("--scale="):
			scale = float(a.substr(8))
		elif a.begins_with("--energy="):
			energy = float(a.substr(9))
		elif a == "--noclouds":
			no_clouds = true
		elif a == "--ground":
			ground = true
		elif a == "--shadows":
			shadows = true
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))

	var atm := AtmosphereSkyMaterial.new()
	var layer: CloudLayer = null
	if not no_clouds:
		layer = CloudLayer.new()
		layer.coverage = coverage
		layer.density = density
		layer.detail = detail
		layer.quality = quality
		layer.coverage_scale = cscale
		layer.scale = scale
		layer.weather_boost = boost
		layer.wind_speed = windspeed
		layer.update_interval = 0.05 if live else 0.0 # otherwise no automatic movement: the picture only depends on --time
		layer.advance(0.0)
		if wind_time != 0.0:
			layer.time_offset = wind_time
		atm.clouds = layer
	var sky := Sky.new()
	sky.sky_material = atm
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.background_energy_multiplier = energy
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	if weather >= 0.0 and layer:
		var sw := SurfaceWeather.new()
		sw.clouds = layer
		add_child(sw)
		sw.wetness = weather
		print("WEATHER wetness ", weather, " boost ", layer.weather_boost)
		sw.snow = 0.5
		print("WEATHER snow 0.5, wetness ", weather, " boost ", layer.weather_boost)
		sw.transition_to(0.0, 0.0, 0.0)
		print("WEATHER back to dry, boost ", layer.weather_boost)
		sw.wetness = weather

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-sun_deg, 0, 0)
	sun.shadow_enabled = ground
	add_child(sun)

	if ground:
		var g := MeshInstance3D.new()
		var plane := PlaneMesh.new()
		plane.size = Vector2(4000, 4000)
		g.mesh = plane
		var gm := StandardMaterial3D.new()
		gm.albedo_color = Color(0.3, 0.33, 0.25)
		g.material_override = gm
		add_child(g)
		var bm := StandardMaterial3D.new()
		bm.albedo_color = Color(0.8, 0.78, 0.74)
		for t in [[-20, 3, 6, 10], [-45, -12, 8, 20], [-90, 20, 16, 40]]:
			var m := MeshInstance3D.new()
			var b := BoxMesh.new()
			b.size = Vector3(t[2], t[3], t[2])
			m.mesh = b
			m.material_override = bm
			m.position = Vector3(t[1], t[3] * 0.5, t[0])
			add_child(m)

	if sphere:
		var sm := MeshInstance3D.new()
		sm.mesh = SphereMesh.new()
		var mm := StandardMaterial3D.new()
		mm.albedo_color = Color(1, 1, 1)
		mm.metallic = 1.0
		mm.roughness = 0.02
		sm.material_override = mm
		sm.position = Vector3(0, 2, 3)
		add_child(sm)

	if shadows and layer:
		var cs := CloudShadows3D.new()
		cs.clouds = layer
		cs.strength = 0.8
		cs.size = 1500.0
		cs.resolution = 128
		sun.add_child(cs)

	var cam := Camera3D.new()
	cam.fov = 80.0
	cam.position = Vector3(0, 700 if check else 2, 0)
	cam.rotation_degrees = Vector3(-90 if check else pitch, 180.0 + yaw, 0)
	cam.current = true
	add_child(cam)

	if layer:
		for el in [10, 30, 60, 90]:
			var sumc := 0.0
			var n := 72
			for k in n:
				var az := TAU * k / n
				var d := Vector3(cos(deg_to_rad(el)) * sin(az), sin(deg_to_rad(el)), cos(deg_to_rad(el)) * cos(az))
				sumc += layer.get_cover_in_direction(d)
			print("COVER elevation ", el, " mean ", sumc / n)
	for i in frames:
		await get_tree().process_frame
	if shadows and layer:
		var cs: CloudShadows3D = sun.get_child(0)
		var tex := cs.get_shadow_texture()
		if tex:
			var im := tex.get_image()
			var sum := 0.0
			var mx := 0.0
			for y in im.get_height():
				for x in im.get_width():
					var al := im.get_pixel(x, y).a
					sum += al
					mx = maxf(mx, al)
			print("SHADOW texture mean ", sum / (im.get_width() * im.get_height()), " max ", mx)
		else:
			print("SHADOW no texture")
	var img := get_viewport().get_texture().get_image()
	img.save_png(out)
	if dumpcover != "" and layer:
		var f := FileAccess.open(dumpcover, FileAccess.WRITE)
		for gy in range(10, img.get_height(), 20):
			for gx in range(10, img.get_width(), 20):
				var d := cam.project_ray_normal(Vector2(gx, gy))
				f.store_line("%d %d %f" % [gx, gy, layer.get_cover_in_direction(d, 48)])
		f.close()
	if check and shadows and layer:
		var cs: CloudShadows3D = sun.get_child(0)
		var xs := PackedFloat32Array()
		var ys := PackedFloat32Array()
		for gy in range(8, img.get_height() - 8, 24):
			for gx in range(8, img.get_width() - 8, 24):
				var dir := cam.project_ray_normal(Vector2(gx, gy))
				var p := cam.global_position + dir * (-cam.global_position.y / dir.y)
				if absf(p.x) > 700.0 or absf(p.z) > 700.0:
					continue # outside the area of the shadow decal
				xs.append(1.0 - cs.get_shadow_at(p))
				var c := img.get_pixel(gx, gy)
				ys.append(0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b)
		var n := float(xs.size())
		var mx := 0.0
		var my := 0.0
		for i in xs.size():
			mx += xs[i] / n
			my += ys[i] / n
		var sxy := 0.0
		var sxx := 0.0
		var syy := 0.0
		for i in xs.size():
			sxy += (xs[i] - mx) * (ys[i] - my)
			sxx += (xs[i] - mx) * (xs[i] - mx)
			syy += (ys[i] - my) * (ys[i] - my)
		print("CHECK samples ", xs.size(), " shadow mean ", mx, " correlation ", sxy / sqrt(maxf(sxx * syy, 1e-12)))
	print("SAVED ", out)
	get_tree().quit()
