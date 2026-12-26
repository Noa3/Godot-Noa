extends Node3D

# Static world with many shadow casters, a sun with 4 shadow splits and a camera that flies a fixed path.
# Used to check the setting "rendering/lights_and_shadows/directional_shadow/reuse_far_splits": the same path is run
# with the setting off and on, then the screenshots are compared and the number of shadow draw calls per frame is printed.
#
# Start:  godot --rendering-method forward_plus --path tests/far_shadow_reuse -- --reuse=1 --shots=100,160,220 --out=/tmp/far_on
# Arguments (after "--"):
#   --reuse=0|1        turn the setting on (default 0)
#   --frames=<n>       frames to run (default 240)
#   --speed=<m>        camera speed in meters per frame (default 0.05)
#   --turn=<deg>       camera yaw swing in degrees per second-ish (default 0 = looks straight ahead)
#   --mover=none|near|far|skinless_far   a box that moves: near (inside split 0), far (inside split 2). default none
#   --count=<n>        number of static boxes (default 1500)
#   --shots=<a,b,c>    frames at which a screenshot is saved (needs --out)
#   --out=<prefix>     screenshot file prefix
# Output: one line "FARSHADOW reuse=.. renderer=.. shadow_draws_avg=.. shadow_draws_min=.. frames_with_less_than_half=.."

var reuse := 0
var frames := 240
var speed := 0.05
var turn := 0.0
var mover_mode := "none"
var count := 1500
var shots: Array[int] = []
var out := ""
var frame_index := 0
var camera: Camera3D
var mover: MeshInstance3D
var draws: Array[int] = []
var rng := RandomNumberGenerator.new()


func _init() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--reuse="):
			reuse = int(a.substr(8))
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a.begins_with("--speed="):
			speed = float(a.substr(8))
		elif a.begins_with("--turn="):
			turn = float(a.substr(7))
		elif a.begins_with("--mover="):
			mover_mode = a.substr(8)
		elif a.begins_with("--count="):
			count = int(a.substr(8))
		elif a.begins_with("--shots="):
			for s in a.substr(8).split(","):
				shots.append(int(s))
		elif a.begins_with("--out="):
			out = a.substr(6)
	ProjectSettings.set_setting("rendering/lights_and_shadows/directional_shadow/reuse_far_splits/enabled", reuse == 1)


func _ready() -> void:
	rng.seed = 4242
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.55, 0.65, 0.8)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.35, 0.35, 0.4)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	camera = Camera3D.new()
	camera.far = 400.0
	camera.current = true
	add_child(camera)

	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(1000, 1000)
	ground.mesh = plane
	var gmat := StandardMaterial3D.new()
	gmat.albedo_color = Color(0.7, 0.7, 0.65)
	ground.material_override = gmat
	add_child(ground)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-35, 40, 0)
	sun.shadow_enabled = true
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	sun.directional_shadow_max_distance = 300.0
	add_child(sun)

	var mats: Array[Material] = []
	for i in 3:
		var m := StandardMaterial3D.new()
		m.albedo_color = Color.from_hsv(0.08 * i, 0.4, 0.85)
		mats.append(m)
	var box := BoxMesh.new()
	for i in count:
		var mi := MeshInstance3D.new()
		mi.mesh = box
		mi.material_override = mats[i % 3]
		var h := rng.randf_range(1.0, 12.0)
		mi.scale = Vector3(rng.randf_range(1.0, 5.0), h, rng.randf_range(1.0, 5.0))
		mi.position = Vector3(rng.randf_range(-300, 300), h * 0.5, rng.randf_range(-300, 300))
		add_child(mi)

	if mover_mode != "none":
		mover = MeshInstance3D.new()
		mover.mesh = box
		mover.scale = Vector3(3, 6, 3)
		mover.material_override = mats[0]
		add_child(mover)


func _place(f: int) -> void:
	var t := float(f)
	camera.position = Vector3(0.0, 3.0, 40.0 - speed * t)
	camera.rotation_degrees = Vector3(-6.0, turn * sin(t / 60.0), 0.0)
	if mover:
		var base := Vector3(8, 3, 10) if mover_mode == "near" else Vector3(25, 3, -70)
		mover.position = camera.position * Vector3(0, 0, 0) + base + Vector3(sin(t / 30.0) * 6.0, 0, 0)


func _process(_delta: float) -> void:
	frame_index += 1
	_place(frame_index)
	if frame_index > 3:
		var v := get_viewport()
		draws.append(v.get_render_info(Viewport.RENDER_INFO_TYPE_SHADOW, Viewport.RENDER_INFO_DRAW_CALLS_IN_FRAME))
	if frame_index in shots:
		await RenderingServer.frame_post_draw
		var img := get_viewport().get_texture().get_image()
		img.save_png("%s_%d.png" % [out, frame_index])
	if frame_index >= frames:
		_report()
		get_tree().quit()


func _report() -> void:
	# Skip the first frames, shaders and pipelines compile there.
	var from := 40
	var sum := 0
	var mn := 1 << 30
	var mx := 0
	var n := 0
	for i in range(from, draws.size()):
		sum += draws[i]
		mn = mini(mn, draws[i])
		mx = maxi(mx, draws[i])
		n += 1
	var half := 0
	for i in range(from, draws.size()):
		if draws[i] < mx / 2:
			half += 1
	print("FARSHADOW reuse=%d renderer=%s mover=%s frames=%d shadow_draws_avg=%.1f shadow_draws_min=%d shadow_draws_max=%d frames_below_half_of_max=%d" % [reuse, RenderingServer.get_current_rendering_method(), mover_mode, n, float(sum) / maxi(n, 1), mn, mx, half])
	if "--list" in OS.get_cmdline_user_args():
		print(draws)
