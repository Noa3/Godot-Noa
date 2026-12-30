# Measures how much of a path traced frame goes to alpha-clipped leaves (Godot-Noa).
#
# Bushes of crossed quads with an alpha-clip leaf texture stand on a floor under a sun and a sky. The script switches the
# path tracer on, waits for the shaders and acceleration structures, then averages the frame time over a number of frames.
# Run it twice, once normally and once with `-- ignore_alpha`: that sets rendering/pathtracing/debug/ignore_alpha_clip, so the
# leaves become solid quads and the alpha test disappears from the rays. The picture is wrong then; the time difference is
# the most that opacity micromaps (or any other way of resolving alpha in hardware) could save in this scene.
#
#   godot --rendering-driver vulkan --path tools/godot-noa/bench/pt_alpha -s pt_alpha_bench.gd
#   godot --rendering-driver vulkan --path tools/godot-noa/bench/pt_alpha -s pt_alpha_bench.gd -- ignore_alpha
#
# Options after `--`: bushes=N (default 400), frames=N (default 120), size=WxH (default 1920x1080).
# Prints one line: PT_ALPHA ignore_alpha=<bool> bushes=<n> frame_ms=<avg wall time> gpu_ms=<avg GPU time, 0 when the driver has no timestamps>.
extends SceneTree

const SETTLE_FRAMES := 90

var _bushes := 400
var _frames := 120
var _size := Vector2i(1920, 1080)
var _ignore_alpha := false
var _frame := 0
var _t0 := 0
var _gpu_sum := 0.0
var _gpu_n := 0

func _initialize() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg == "ignore_alpha":
			_ignore_alpha = true
		elif arg.begins_with("bushes="):
			_bushes = int(arg.get_slice("=", 1))
		elif arg.begins_with("frames="):
			_frames = int(arg.get_slice("=", 1))
		elif arg.begins_with("size="):
			var parts := arg.get_slice("=", 1).split("x")
			if parts.size() == 2:
				_size = Vector2i(int(parts[0]), int(parts[1]))
	# Read when the first acceleration structure is built, so it has to be set before the first frame.
	ProjectSettings.set_setting("rendering/pathtracing/debug/ignore_alpha_clip", _ignore_alpha)
	root.size = _size
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	_build_scene()
	RenderingServer.viewport_set_measure_render_time(root.get_viewport_rid(), true)
	RenderingServer.set_raytracing_mode(2)
	print("raytracing available=", RenderingServer.is_raytracing_available())

func _leaf_texture() -> ImageTexture:
	var rng := RandomNumberGenerator.new()
	rng.seed = 99
	var img := Image.create(256, 256, false, Image.FORMAT_RGBA8)
	img.fill(Color(0.1, 0.35, 0.08, 0.0))
	# Many small round leaves: about half of the texture is empty, with edges everywhere, like foliage.
	for i in 220:
		var c := Vector2(rng.randf_range(8, 248), rng.randf_range(8, 248))
		var r := rng.randf_range(5.0, 12.0)
		var col := Color(rng.randf_range(0.05, 0.2), rng.randf_range(0.3, 0.55), rng.randf_range(0.03, 0.12), 1.0)
		for y in range(maxi(0, int(c.y - r)), mini(256, int(c.y + r) + 1)):
			for x in range(maxi(0, int(c.x - r)), mini(256, int(c.x + r) + 1)):
				if Vector2(x, y).distance_to(c) <= r:
					img.set_pixel(x, y, col)
	img.generate_mipmaps()
	return ImageTexture.create_from_image(img)

func _build_scene() -> void:
	var floor_mi := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(80, 80)
	floor_mi.mesh = plane
	var floor_mat := StandardMaterial3D.new()
	floor_mat.albedo_color = Color(0.35, 0.3, 0.2)
	floor_mi.material_override = floor_mat
	root.add_child(floor_mi)

	var leaf_mat := StandardMaterial3D.new()
	leaf_mat.albedo_texture = _leaf_texture()
	leaf_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR
	leaf_mat.alpha_scissor_threshold = 0.5
	leaf_mat.cull_mode = BaseMaterial3D.CULL_DISABLED
	leaf_mat.roughness = 0.8
	var quad := QuadMesh.new()
	quad.size = Vector2(2.5, 2.0)
	quad.material = leaf_mat

	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for i in _bushes:
		var base := Vector3(rng.randf_range(-35, 35), 1.0, rng.randf_range(-45, -3))
		for k in 3:
			var mi := MeshInstance3D.new()
			mi.mesh = quad
			mi.position = base
			mi.rotation_degrees = Vector3(0, k * 60.0 + rng.randf_range(0, 40), 0)
			root.add_child(mi)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 25, 0)
	sun.shadow_enabled = true
	root.add_child(sun)
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = Sky.new()
	env.sky.sky_material = ProceduralSkyMaterial.new()
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 3.0, 4.0)
	cam.rotation_degrees = Vector3(-8, 0, 0)
	root.add_child(cam)

func _process(_delta: float) -> bool:
	_frame += 1
	if _frame == SETTLE_FRAMES:
		_t0 = Time.get_ticks_usec()
	elif _frame > SETTLE_FRAMES:
		_gpu_sum += RenderingServer.viewport_get_measured_render_time_gpu(root.get_viewport_rid())
		_gpu_n += 1
		if _frame - SETTLE_FRAMES >= _frames:
			var wall := (Time.get_ticks_usec() - _t0) / 1000.0 / _frames
			print("PT_ALPHA ignore_alpha=%s bushes=%d frame_ms=%.2f gpu_ms=%.2f" % [_ignore_alpha, _bushes, wall, _gpu_sum / maxi(_gpu_n, 1)])
			quit()
	return false
