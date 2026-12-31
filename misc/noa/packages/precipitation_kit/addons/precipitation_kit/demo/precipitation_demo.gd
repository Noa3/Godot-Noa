extends Node3D
## Demo of the Precipitation Kit: a village square under rain or snow. The camera walks slowly; the particles stay in the
## world, only the volume around the camera follows.
##
## Keys: 1 clear, 2 rain, 3 heavy rain, 4 snow, T time-lapse on/off (one hour per second: WeatherSchedule decides the
## weather and the snow line), W/S/A/D walk, arrow keys turn, Escape quits.
## After --: --shot=out.png (saves an image and quits), --rain=0.7, --snow=0.8, --wind=x,z (m/s), --temp=degrees.

var precipitation: Precipitation
var schedule := WeatherSchedule.new()
var camera: Camera3D
var label: Label
var sun: DirectionalLight3D
var world_environment: WorldEnvironment
var shot_path := ""
var frames := 0
var time_lapse := false
var game_seconds := 0.0
var surface_weather: Node
var ground_material: StandardMaterial3D


func _ready() -> void:
	var rain := 0.0
	var snow := 0.0
	var wind := Vector2.ZERO
	var temperature := 5.0
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shot="):
			shot_path = arg.get_slice("=", 1)
		elif arg.begins_with("--rain="):
			rain = float(arg.get_slice("=", 1))
		elif arg.begins_with("--snow="):
			snow = float(arg.get_slice("=", 1))
		elif arg.begins_with("--wind="):
			var v := arg.get_slice("=", 1).split_floats(",")
			wind = Vector2(v[0], v[1])
		elif arg.begins_with("--temp="):
			temperature = float(arg.get_slice("=", 1))
	_build_world()
	camera = Camera3D.new()
	camera.position = Vector3(0.0, 1.7, 14.0)
	camera.fov = 70.0
	camera.far = 400.0
	add_child(camera)
	precipitation = Precipitation.new()
	add_child(precipitation)
	precipitation.wind = wind
	precipitation.temperature_c = temperature
	if ClassDB.class_exists("SurfaceWeather"):
		# the weather module of the fork: the ground gets wet and snowy by what falls
		surface_weather = ClassDB.instantiate("SurfaceWeather")
		add_child(surface_weather)
		surface_weather.set("target", NodePath("../World"))
		precipitation.surface_weather = surface_weather
	precipitation.rain = rain
	precipitation.snow = snow
	# the ground in a shot shows what a few minutes of weather would have left
	if shot_path != "":
		precipitation.state.step(600.0, rain, snow, temperature)
	label = Label.new()
	label.position = Vector2(14.0, 10.0)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 6)
	var canvas := CanvasLayer.new()
	canvas.add_child(label)
	add_child(canvas)


func _build_world() -> void:
	var sky_material := ProceduralSkyMaterial.new()
	sky_material.sky_top_color = Color(0.22, 0.25, 0.3)
	sky_material.sky_horizon_color = Color(0.4, 0.43, 0.47)
	sky_material.ground_horizon_color = Color(0.36, 0.37, 0.38)
	var sky := Sky.new()
	sky.sky_material = sky_material
	var environment := Environment.new()
	environment.background_mode = Environment.BG_SKY
	environment.sky = sky
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	environment.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	environment.fog_enabled = true
	environment.fog_light_color = Color(0.4, 0.43, 0.47)
	environment.fog_density = 0.012
	world_environment = WorldEnvironment.new()
	world_environment.environment = environment
	add_child(world_environment)
	sun = DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-35.0, -30.0, 0.0)
	sun.light_energy = 0.8
	sun.shadow_enabled = true
	add_child(sun)
	var world := Node3D.new()
	world.name = "World"
	add_child(world)
	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(400.0, 400.0)
	ground_material = StandardMaterial3D.new()
	ground_material.albedo_color = Color(0.36, 0.34, 0.3)
	ground_material.roughness = 0.95
	plane.material = ground_material
	ground.mesh = plane
	world.add_child(ground)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for i in 26:
		var house := MeshInstance3D.new()
		var box := BoxMesh.new()
		box.size = Vector3(rng.randf_range(4.0, 8.0), rng.randf_range(3.0, 7.0), rng.randf_range(4.0, 8.0))
		var material := StandardMaterial3D.new()
		material.albedo_color = Color(0.55 + rng.randf() * 0.2, 0.48 + rng.randf() * 0.15, 0.4 + rng.randf() * 0.12)
		material.roughness = 0.9
		box.material = material
		house.mesh = box
		var angle := rng.randf() * TAU
		var distance := rng.randf_range(12.0, 60.0)
		house.position = Vector3(cos(angle) * distance, box.size.y * 0.5, sin(angle) * distance - 20.0)
		house.rotation.y = rng.randf() * TAU
		world.add_child(house)


func _process(delta: float) -> void:
	frames += 1
	var move := 0.0
	if Input.is_key_pressed(KEY_W):
		move -= 1.0
	if Input.is_key_pressed(KEY_S):
		move += 1.0
	var strafe := 0.0
	if Input.is_key_pressed(KEY_A):
		strafe -= 1.0
	if Input.is_key_pressed(KEY_D):
		strafe += 1.0
	camera.position += camera.global_transform.basis * Vector3(strafe, 0.0, move) * 4.0 * delta
	if Input.is_key_pressed(KEY_LEFT):
		camera.rotate_y(deg_to_rad(60.0) * delta)
	if Input.is_key_pressed(KEY_RIGHT):
		camera.rotate_y(-deg_to_rad(60.0) * delta)
	if surface_weather == null:
		# without the weather module: tint the ground ourselves, darker when wet, white under snow
		var base := Color(0.36, 0.34, 0.3).darkened(0.35 * precipitation.state.wetness)
		ground_material.albedo_color = base.lerp(Color(0.92, 0.94, 0.97), precipitation.state.snow_cover)
	var extra := ""
	if time_lapse:
		game_seconds += delta * 3600.0
		var w := schedule.sample(game_seconds)
		precipitation.temperature_c = w.temperature_c
		precipitation.set_weather(w.rain, w.snow, 3.0)
		extra = "   day %d %02d:00   %s   %.1f C   snow line %d m" % [w.day_of_year, int(fposmod(game_seconds, 86400.0) / 3600.0), w.condition, w.temperature_c, int(w.snow_line_m)]
	label.text = "Precipitation Kit demo   %d fps   rain %.2f  snow %.2f  wet %.2f  snow cover %.2f%s\n1 clear  2 rain  3 heavy rain  4 snow  T time-lapse  W/S/A/D walk, arrows turn" % [
			Engine.get_frames_per_second(), precipitation.rain, precipitation.snow, precipitation.state.wetness, precipitation.state.snow_cover, extra]
	if shot_path != "" and frames == 90:
		get_viewport().get_texture().get_image().save_png(shot_path)
		get_tree().quit()


func _unhandled_key_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed:
		match event.keycode:
			KEY_1:
				time_lapse = false
				precipitation.set_weather(0.0, 0.0, 3.0)
			KEY_2:
				time_lapse = false
				precipitation.set_weather(0.45, 0.0, 3.0)
			KEY_3:
				time_lapse = false
				precipitation.set_weather(1.0, 0.0, 3.0)
			KEY_4:
				time_lapse = false
				precipitation.temperature_c = -2.0
				precipitation.set_weather(0.0, 0.8, 3.0)
			KEY_T:
				time_lapse = not time_lapse
			KEY_ESCAPE:
				get_tree().quit()
