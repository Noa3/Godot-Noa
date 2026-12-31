# Measures how much of a path traced frame goes to alpha-clipped leaves (Godot-Noa).
#
# Bushes of crossed quads with an alpha-clip leaf texture stand on a floor under a sun and a sky. The script switches the
# path tracer on, waits for the shaders and acceleration structures, then averages the frame time over a number of frames.
# Run it twice, once normally and once with `-- ignore_alpha`: that sets rendering/pathtracing/debug/ignore_alpha_clip, so the
# leaves become solid quads and the alpha test disappears from the rays. The picture is wrong then; the time difference is
# the most that opacity micromaps (or any other way of resolving alpha in hardware) could save in this scene.
#
#   godot --rendering-driver vulkan --resolution 1920x1080 --path tools/godot-noa/bench/pt_alpha -s pt_alpha_bench.gd
#   godot --rendering-driver vulkan --resolution 1920x1080 --path tools/godot-noa/bench/pt_alpha -s pt_alpha_bench.gd -- ignore_alpha
#
# Give the window size with --resolution too (a script cannot resize the first window reliably); the size= option only labels
# the run and is checked against the real size. Dense foliage: bushes=1500 quads=6. 4K: --resolution 3840x2160 size=3840x2160.
# Options after `--`: solid=N (N x N solid boxes of 1000 triangles each added to the scene, default 0), hw_opaque (sets
# rendering/pathtracing/shadow_rays_hardware_opaque, the switch of the shadow ray flag), lights=N (N shadow casting point lights spread through the solid grid, default 0; use with solid=20), bushes=N (default 400), quads=N crossed quads per bush (default 3), frames=N (default 120), size=WxH (default 1920x1080).
# The script first measures the plain rasterized frame, then switches path tracing on and waits until the GPU time has settled
# (the hit shaders and acceleration structures are built while it changes, so it also waits for 60 frames and 5 s without anything
# left to compile), then averages `frames` frames.
# Prints one line: PT_ALPHA ignore_alpha=<bool> bushes=<n> quads=<n> size=<real window size> raster_gpu_ms=<..> gpu_ms=<avg GPU time, 0 when
# the driver has no timestamps> frame_ms=<avg wall time> pt_active=<true when gpu_ms is at least 3x the raster time> settle_s=<seconds waited>.
extends SceneTree

const RASTER_FRAMES := 30
const MIN_SETTLE_FRAMES := 60
const MAX_SETTLE_SECONDS := 180.0
const STABLE_WINDOW := 30 # frames in a row whose GPU time stays within 3 % of the window average
const READY_FRAMES := 60 # frames in a row with nothing left to compile (rendering ready, no pending ray tracing shader) ...
const READY_SECONDS := 5.0 # ... and at least this long, else the settle can pass while the fallback look is still drawn

var _bushes := 400
var _quads := 3
var _solid := 0
var _lights := 0
var _hw_opaque := false
var _frames := 120
var _size := Vector2i(1920, 1080)
var _ignore_alpha := false
var _frame := 0
var _t0 := 0
var _gpu_sum := 0.0
var _gpu_n := 0
var _phase := 0 # 0 raster baseline, 1 waiting for the shaders, 2 measuring
var _raster_sum := 0.0
var _raster_n := 0
var _window: Array[float] = []
var _phase_start_frame := 0
var _settle_start_usec := 0
var _ready_frames := 0
var _ready_since_usec := 0
var _settle_s := 0.0

func _initialize() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg == "ignore_alpha":
			_ignore_alpha = true
		elif arg.begins_with("bushes="):
			_bushes = int(arg.get_slice("=", 1))
		elif arg == "hw_opaque":
			_hw_opaque = true
		elif arg.begins_with("lights="):
			_lights = maxi(int(arg.get_slice("=", 1)), 0)
		elif arg.begins_with("solid="):
			_solid = maxi(int(arg.get_slice("=", 1)), 0)
		elif arg.begins_with("quads="):
			_quads = maxi(int(arg.get_slice("=", 1)), 1)
		elif arg.begins_with("frames="):
			_frames = int(arg.get_slice("=", 1))
		elif arg.begins_with("size="):
			var parts := arg.get_slice("=", 1).split("x")
			if parts.size() == 2:
				_size = Vector2i(int(parts[0]), int(parts[1]))
	# Read when the first acceleration structure is built, so it has to be set before the first frame.
	ProjectSettings.set_setting("rendering/pathtracing/debug/ignore_alpha_clip", _ignore_alpha)
	ProjectSettings.set_setting("rendering/pathtracing/shadow_rays_hardware_opaque", _hw_opaque)
	DisplayServer.window_set_size(_size)
	root.size = _size
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	_build_scene()
	RenderingServer.viewport_set_measure_render_time(root.get_viewport_rid(), true)
	print("raytracing available=", RenderingServer.is_raytracing_available(), " window=", DisplayServer.window_get_size(), " viewport=", root.size)
	if root.size != _size:
		print("WARNING: the window is ", root.size, ", not ", _size, ". Start with --resolution ", _size.x, "x", _size.y, ".")

func _leaf_texture() -> ImageTexture:
	var rng := RandomNumberGenerator.new()
	rng.seed = 99
	var img := Image.create_empty(256, 256, false, Image.FORMAT_RGBA8)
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
		for k in _quads:
			var mi := MeshInstance3D.new()
			mi.mesh = quad
			mi.position = base
			mi.rotation_degrees = Vector3(0, k * (180.0 / _quads) + rng.randf_range(0, 40), 0)
			root.add_child(mi)

	# Solid geometry: a grid of spheres (about 1000 triangles each) behind and between the bushes. Shadow rays pass through
	# a lot of it, which is where letting the hardware commit solid hits helps.
	if _solid > 0:
		var ball := SphereMesh.new()
		ball.radius = 0.6
		ball.height = 1.2
		ball.radial_segments = 32
		ball.rings = 16
		var ball_mat := StandardMaterial3D.new()
		ball_mat.albedo_color = Color(0.55, 0.5, 0.6)
		for i in _solid:
			for j in _solid:
				var b := MeshInstance3D.new()
				b.mesh = ball
				b.material_override = ball_mat
				b.position = Vector3(-38.0 + 76.0 * float(i) / float(maxi(_solid - 1, 1)), 0.6, -2.0 - 44.0 * float(j) / float(maxi(_solid - 1, 1)))
				root.add_child(b)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 25, 0)
	sun.shadow_enabled = true
	root.add_child(sun)
	# Shadow casting point lights inside the solid grid: every light sends shadow rays through a lot of solid triangles, which is
	# the case the hardware opaque flag is for (pair with solid=20 and compare plain / hw_opaque).
	for i in _lights:
		var lamp := OmniLight3D.new()
		lamp.omni_range = 14.0
		lamp.light_energy = 2.0
		lamp.shadow_enabled = true
		lamp.light_color = Color.from_hsv(float(i) / float(maxi(_lights, 1)), 0.3, 1.0)
		lamp.position = Vector3(-30.0 + 60.0 * float((i * 7) % 11) / 10.0, 2.5, -4.0 - 38.0 * float((i * 5) % 9) / 8.0)
		root.add_child(lamp)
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
	var gpu := RenderingServer.viewport_get_measured_render_time_gpu(root.get_viewport_rid())
	match _phase:
		0:
			# The plain frame, so that "path tracing is on" can be told from the GPU time (not from a flag).
			if _frame > 10:
				_raster_sum += gpu
				_raster_n += 1
			if _raster_n >= RASTER_FRAMES:
				RenderingServer.set_raytracing_mode(2)
				root.use_pathtracing = true # the viewport has to ask for it too, else only the mode changes and the frame stays rasterized
				_phase = 1
				_phase_start_frame = _frame
				_settle_start_usec = Time.get_ticks_usec()
		1:
			# Shaders are compiled in the background while frames are drawn: wait until the GPU time stops changing.
			_window.append(gpu)
			if _window.size() > STABLE_WINDOW:
				_window.pop_front()
			_settle_s = (Time.get_ticks_usec() - _settle_start_usec) / 1000000.0
			# The GPU time can look steady while hit groups still compile and the frame shows the fallback: also wait for that.
			if RenderingServer.get_rendering_not_ready_reasons() == 0 and RenderingServer.get_raytracing_pending_shader_count() == 0:
				if _ready_frames == 0:
					_ready_since_usec = Time.get_ticks_usec()
				_ready_frames += 1
			else:
				_ready_frames = 0
			var ready := _ready_frames >= READY_FRAMES and (Time.get_ticks_usec() - _ready_since_usec) / 1000000.0 >= READY_SECONDS
			var stable := false
			if _frame - _phase_start_frame >= MIN_SETTLE_FRAMES and _window.size() == STABLE_WINDOW:
				var avg := 0.0
				for v in _window:
					avg += v
				avg /= STABLE_WINDOW
				stable = avg > 0.0 and ready
				for v in _window:
					if absf(v - avg) > avg * 0.03:
						stable = false
						break
			# Without GPU timestamps (gpu is 0) the wall time of the wait has to do.
			if stable or _settle_s >= MAX_SETTLE_SECONDS or (_raster_sum <= 0.0 and ready and _frame - _phase_start_frame >= 600):
				_phase = 2
				_t0 = Time.get_ticks_usec()
				_frame = 0
		2:
			_gpu_sum += gpu
			_gpu_n += 1
			if _frame >= _frames:
				var wall := (Time.get_ticks_usec() - _t0) / 1000.0 / _frames
				var raster := _raster_sum / maxi(_raster_n, 1)
				var gpu_avg := _gpu_sum / maxi(_gpu_n, 1)
				print("PT_ALPHA ignore_alpha=%s hw_opaque=%s lights=%d solid=%d bushes=%d quads=%d size=%dx%d raster_gpu_ms=%.2f gpu_ms=%.2f frame_ms=%.2f pt_active=%s settle_s=%.0f" % [_ignore_alpha, _hw_opaque, _lights, _solid, _bushes, _quads, root.size.x, root.size.y, raster, gpu_avg, wall, gpu_avg >= raster * 3.0, _settle_s])
				quit()
	return false
