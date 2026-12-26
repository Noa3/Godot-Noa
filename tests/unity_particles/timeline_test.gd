extends Node3D
# Checks the timeline of ParticleSystem3D (rate, bursts, start delay, rate over distance, emit()) and saves
# three pictures one below the other, taken at about 0.7 s, 1.4 s and 2.4 s after the start.
# Run in the project folder: godot --rendering-driver vulkan --main-scene res://timeline_test.tscn -- --out=/tmp/timeline.png

var out_path := "/tmp/unity_particles_timeline.png"
var systems: Array[ParticleSystem3D] = []
var mover: ParticleSystem3D

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out_path = a.substr(6)
	get_window().size = Vector2i(1280, 640)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.08, 0.08, 0.1)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 12.0
	cam.position = Vector3(0, 0, 10)
	add_child(cam)

	var a := _make("Rate 20/s", 0)
	a.rate_over_time = 20.0
	var b := _make("Burst 80 at 0.5 s", 1)
	b.looping = false
	b.duration = 3.0
	b.rate_over_time = 0.0
	b.bursts = [_burst(0.5, 80, 1, 0.1)]
	var c := _make("3 bursts of 60, every 0.5 s from 0.3 s", 2)
	c.duration = 4.0
	c.rate_over_time = 0.0
	c.bursts = [_burst(0.3, 60, 3, 0.5)]
	mover = _make("Rate over distance 8/m", 3)
	mover.rate_over_time = 0.0
	mover.rate_over_distance = 8.0
	mover.speed_scale = 1.0
	var e := _make("Start delay 1.0 s, rate 30/s", 4)
	e.start_delay = 1.0
	e.rate_over_time = 30.0
	var f := _make("emit(40) at 1.0 s", 5)
	f.rate_over_time = 0.0
	f.looping = false
	f.play_on_awake = false

	await get_tree().create_timer(0.7).timeout
	var shots: Array[Image] = [await _shot()]
	await get_tree().create_timer(0.7).timeout
	f.emit(40)
	shots.append(await _shot())
	await get_tree().create_timer(1.0).timeout
	shots.append(await _shot())
	var w := 960
	var h := 480
	var sheet := Image.create(w, h * shots.size(), false, Image.FORMAT_RGBA8)
	for i in shots.size():
		shots[i].convert(Image.FORMAT_RGBA8)
		shots[i].resize(w, h, Image.INTERPOLATE_BILINEAR)
		sheet.blit_rect(shots[i], Rect2i(0, 0, w, h), Vector2i(0, i * h))
	sheet.save_png(out_path)
	print("saved ", out_path, " system time of the first system: ", a.get_system_time())
	get_tree().quit()

func _process(_delta: float) -> void:
	if mover:
		mover.position.x = -2.0 + 3.0 * sin(Time.get_ticks_msec() / 1000.0 * 2.0)

func _shot() -> Image:
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()

func _burst(t: float, count: int, cycles: int, interval: float) -> ParticleBurst:
	var b := ParticleBurst.new()
	b.time = t
	b.count_min = count
	b.count_max = count
	b.cycles = cycles
	b.interval = interval
	return b

func _make(label_text: String, index: int) -> ParticleSystem3D:
	var m := ParticleProcessMaterial.new()
	m.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_SPHERE
	m.emission_sphere_radius = 0.2
	m.particle_flag_direction_from_shape = true
	m.initial_velocity_min = 1.2
	m.initial_velocity_max = 1.6
	m.gravity = Vector3.ZERO
	if index == 3:
		m.initial_velocity_min = 0.0
		m.initial_velocity_max = 0.0
	m.scale_min = 0.5
	m.scale_max = 0.5
	var mesh := QuadMesh.new()
	mesh.size = Vector2(0.22, 0.22)
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color = Color.from_hsv(index / 6.0, 0.6, 1.0)
	mat.billboard_mode = BaseMaterial3D.BILLBOARD_ENABLED
	mesh.material = mat
	var p := ParticleSystem3D.new()
	p.process_material = m
	p.draw_pass_1 = mesh
	p.lifetime = 1.5
	p.fixed_fps = 0
	p.visibility_aabb = AABB(Vector3(-8, -8, -8), Vector3(16, 16, 16))
	p.duration = 5.0
	p.position = Vector3(-8.0 + (index % 3) * 8.0, 2.8 - (index / 3) * 5.5, 0)
	var l := Label3D.new()
	l.text = label_text
	l.pixel_size = 0.012
	l.font_size = 32
	l.position = Vector3(0, -2.2, 0)
	p.add_child(l)
	add_child(p)
	systems.append(p)
	return p
