extends Node3D
## Demo of the Astronomy Kit: a flat plain with four markers (N, E, S, W) under the real sky of a place and a time.
## Uses AtmosphereSkyMaterial when the build has it, a plain star panorama otherwise.
##
## Keys: 1 to 5 jump to sunrise, noon, sunset, midnight, and a night with the moon; space starts and stops the time
## (an hour per second), +/- change the speed, arrows turn the camera, PageUp/PageDown the date by a day, Escape quits.
## After --: --shot=out.png (saves an image after a few frames and quits), --date=Y,M,D,h,m (UTC), --lat=, --lon=,
## --look=azimuth,altitude (degrees) or --look=moon, --fov=, --scale=<sky seconds per second>, --sky=panorama (force the star panorama).

var sky: SkyAstronomy
var camera: Camera3D
var label: Label
var shot_path := ""
var frames := 0
var azimuth := 180.0
var altitude := 25.0
var speed := 3600.0
var look_moon := false


func _ready() -> void:
	var date := PackedFloat64Array([2026, 6, 21, 4, 30])
	var lat := 47.0
	var lon := 8.3
	var fov := 75.0
	var force_panorama := false
	var scale := 0.0
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shot="):
			shot_path = arg.get_slice("=", 1)
		elif arg.begins_with("--date="):
			date = PackedFloat64Array(arg.get_slice("=", 1).split_floats(","))
		elif arg.begins_with("--lat="):
			lat = float(arg.get_slice("=", 1))
		elif arg.begins_with("--lon="):
			lon = float(arg.get_slice("=", 1))
		elif arg.begins_with("--look=moon"):
			look_moon = true
		elif arg.begins_with("--look="):
			var v := arg.get_slice("=", 1).split_floats(",")
			azimuth = v[0]
			altitude = v[1]
		elif arg.begins_with("--fov="):
			fov = float(arg.get_slice("=", 1))
		elif arg.begins_with("--scale="):
			scale = float(arg.get_slice("=", 1))
		elif arg.begins_with("--sky=panorama"):
			force_panorama = true
	var environment := Environment.new()
	environment.background_mode = Environment.BG_SKY
	environment.sky = Sky.new()
	if ClassDB.class_exists("AtmosphereSkyMaterial") and not force_panorama:
		environment.sky.sky_material = ClassDB.instantiate("AtmosphereSkyMaterial")
		environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	else:
		environment.sky.sky_material = PanoramaSkyMaterial.new()
		environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
		environment.ambient_light_color = Color(0.25, 0.27, 0.32)
	environment.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var world_environment := WorldEnvironment.new()
	world_environment.environment = environment
	add_child(world_environment)
	var sun := DirectionalLight3D.new()
	sun.name = "Sun"
	sun.shadow_enabled = true
	add_child(sun)
	var moon := DirectionalLight3D.new()
	moon.name = "Moon"
	add_child(moon)
	_build_ground()
	camera = Camera3D.new()
	camera.position = Vector3(0.0, 1.7, 0.0)
	camera.fov = fov
	camera.far = 4000.0
	add_child(camera)
	sky = SkyAstronomy.new()
	sky.latitude_deg = lat
	sky.longitude_deg = lon
	sky.sun_light = sun
	sky.moon_light = moon
	sky.world_environment = world_environment
	sky.camera = camera
	sky.set_utc(int(date[0]), int(date[1]), int(date[2]), int(date[3]), int(date[4]))
	sky.time_scale = scale
	sky.moon_scale = 2.0   # twice the real size, so it can be found in the picture
	add_child(sky)
	if look_moon:
		azimuth = sky.moon_state["az_deg"]
		altitude = clampf(sky.moon_state["alt_deg"] - 4.0, -10.0, 89.0)
	label = Label.new()
	label.position = Vector2(14.0, 10.0)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 6)
	var canvas := CanvasLayer.new()
	canvas.add_child(label)
	add_child(canvas)
	_aim()


func _build_ground() -> void:
	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(4000.0, 4000.0)
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.2, 0.23, 0.17)
	material.roughness = 1.0
	plane.material = material
	ground.mesh = plane
	add_child(ground)
	# four markers on the compass: north red, east yellow, south blue, west green
	var colors := [Color(0.9, 0.2, 0.2), Color(0.9, 0.85, 0.2), Color(0.25, 0.4, 0.9), Color(0.25, 0.8, 0.35)]
	for i in 4:
		var marker := MeshInstance3D.new()
		var box := BoxMesh.new()
		box.size = Vector3(6.0, 14.0, 6.0)
		var m := StandardMaterial3D.new()
		m.albedo_color = colors[i]
		box.material = m
		marker.mesh = box
		var angle := deg_to_rad(90.0 * i)
		marker.position = Vector3(sin(angle), 0.0, -cos(angle)) * 120.0 + Vector3(0.0, 7.0, 0.0)
		marker.set_meta("compass", i)
		add_child(marker)


func _aim() -> void:
	camera.global_basis = Basis.looking_at(sky.compass_to_world(azimuth) * cos(deg_to_rad(altitude)) + Vector3.UP * sin(deg_to_rad(altitude)), Vector3.UP)


func _process(delta: float) -> void:
	frames += 1
	if Input.is_key_pressed(KEY_LEFT):
		azimuth -= 60.0 * delta
	if Input.is_key_pressed(KEY_RIGHT):
		azimuth += 60.0 * delta
	if Input.is_key_pressed(KEY_UP):
		altitude = minf(altitude + 40.0 * delta, 89.0)
	if Input.is_key_pressed(KEY_DOWN):
		altitude = maxf(altitude - 40.0 * delta, -10.0)
	_aim()
	var utc := sky.get_utc()
	var moon: Dictionary = sky.moon_state
	label.text = "Astronomy Kit demo   UTC %04d-%02d-%02d %02d:%02d   local solar time %.2f h   sun %.1f deg   moon %.1f deg, %d %% lit%s\n1 sunrise  2 noon  3 sunset  4 midnight  5 moon night   space time  +/- speed  arrows look  PgUp/PgDn day" % [
			utc["year"], utc["month"], utc["day"], utc["hour"], utc["minute"], sky.get_local_solar_time(),
			sky.get_sun_altitude(), moon.get("alt_deg", 0.0), 100.0 * moon.get("illuminated_fraction", 0.0),
			"   x%d" % int(sky.time_scale) if sky.time_scale != 0.0 else ""]
	if shot_path != "" and frames == 30:
		await RenderingServer.frame_post_draw
		get_viewport().get_texture().get_image().save_png(shot_path)
		get_tree().quit()


func _unhandled_key_input(event: InputEvent) -> void:
	if not (event is InputEvent and event.pressed and event is InputEventKey):
		return
	match event.keycode:
		KEY_1, KEY_2, KEY_3, KEY_4:
			var day_start := floorf(sky.julian_day + 0.5 + sky.longitude_deg / 360.0) - 0.5 - sky.longitude_deg / 360.0
			var jd := day_start + 0.5
			var altitudes := {KEY_1: AstroCalc.ALT_SUNRISE_DEG, KEY_3: AstroCalc.ALT_SUNRISE_DEG}
			match event.keycode:
				KEY_1:
					var h := AstroCalc.sun_crossing_hours(day_start, sky.latitude_deg, sky.longitude_deg, AstroCalc.ALT_SUNRISE_DEG, true)
					sky.julian_day = day_start + (0.0 if is_nan(h) else h) / 24.0 + 0.02
				KEY_2:
					sky.set_local_solar_time(12.0)
				KEY_3:
					var h2 := AstroCalc.sun_crossing_hours(day_start, sky.latitude_deg, sky.longitude_deg, AstroCalc.ALT_SUNRISE_DEG, false)
					sky.julian_day = day_start + (0.5 if is_nan(h2) else h2) / 24.0 - 0.02
				KEY_4:
					sky.set_local_solar_time(0.0)
			sky.time_scale = 0.0
		KEY_5:
			# the evening of the next full moon is close to the sky of 2026-06-29 UTC
			sky.set_utc(2026, 6, 29, 22, 0)
			sky.time_scale = 0.0
		KEY_SPACE:
			sky.time_scale = 0.0 if sky.time_scale != 0.0 else speed
		KEY_EQUAL, KEY_KP_ADD:
			speed *= 2.0
			if sky.time_scale != 0.0:
				sky.time_scale = speed
		KEY_MINUS, KEY_KP_SUBTRACT:
			speed = maxf(speed * 0.5, 1.0)
			if sky.time_scale != 0.0:
				sky.time_scale = speed
		KEY_PAGEUP:
			sky.julian_day += 1.0
		KEY_PAGEDOWN:
			sky.julian_day -= 1.0
		KEY_ESCAPE:
			get_tree().quit()
