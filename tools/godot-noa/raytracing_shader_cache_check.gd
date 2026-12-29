# Shader disk cache check: run it twice with the same project, the first run with user://shader_cache removed (cold), the second
# without (warm). With log_custom_materials=true the log shows "RT shader disk cache so far: SPIR-V N hits / M misses ..." and every
# "(at N ms since start)" time stamp. Warm: all hits and hit groups in a few ms. Based on raytracing_cold_start_timing.gd.
#
# Cold start timing of path tracing (GodotN). Four quads with four custom shaders; prints when the engine first says it is
# ready (no not-ready reasons and no pending hit shader) and when the picture first shows all four shader colours, in
# frames and milliseconds since path tracing was switched on. Run it twice, with the shader cache removed and with it
# warm, to see the cold compile time and whether the engine reports ready too early: a correct picture long before ready,
# or ready long before the correct picture, is a bug.
# Exit code 1 after 15 minutes.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_cold_start_timing.gd
extends SceneTree

const COLS := [Color(1, 0, 0), Color(0, 1, 0), Color(0, 0, 1), Color(1, 1, 0)]

var _frames := 0
var _t0 := 0
var _cam: Camera3D
var _first_ready := -1
var _first_correct := -1
var _last_slow_report := 0

func _initialize() -> void:
	_cam = Camera3D.new()
	_cam.position = Vector3(0, 0, 9)
	root.add_child(_cam)
	for i in 4:
		var mi := MeshInstance3D.new()
		var q := QuadMesh.new()
		q.size = Vector2(1.6, 1.6)
		mi.mesh = q
		mi.position = Vector3(-4.5 + 3.0 * i, 0, 0)
		var sh := Shader.new()
		sh.code = "shader_type spatial; render_mode unshaded; uniform vec4 c : source_color; void fragment() { ALBEDO = c.rgb * (1.0 + 0.0 * float(%d)); }" % i
		var m := ShaderMaterial.new()
		m.shader = sh
		m.set_shader_parameter("c", COLS[i])
		mi.material_override = m
		root.add_child(mi)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.2, 0.2)
	we.environment = env
	root.add_child(we)

func _correct() -> bool:
	var img := root.get_texture().get_image()
	for i in 4:
		var p := img.get_pixelv(Vector2i(_cam.unproject_position(Vector3(-4.5 + 3.0 * i, 0, 0)))).srgb_to_linear()
		var w: Color = COLS[i]
		if absf(p.r - w.r) > 0.1 or absf(p.g - w.g) > 0.1 or absf(p.b - w.b) > 0.1:
			return false
	return true

func _process(_d: float) -> bool:
	if _frames == 0:
		RenderingServer.set_raytracing_mode(2)
		_t0 = Time.get_ticks_msec()
		print("path tracing switched on at %d ms since engine start" % _t0)
	_frames += 1
	var ms := Time.get_ticks_msec() - _t0
	var reasons := RenderingServer.get_rendering_not_ready_reasons()
	var pending := RenderingServer.get_raytracing_pending_shader_count()
	if reasons == 0 and pending == 0 and _first_ready < 0 and _frames > 3:
		_first_ready = _frames
		print("engine ready (no reasons, no pending shader): frame %d, %d ms (at %d ms since start)" % [_frames, ms, Time.get_ticks_msec()])
	# Same clock for both lines: ms since path tracing was switched on, and ms since engine start. While the engine is
	# not ready the picture is the normal raster one, which has the right colours too; only a picture seen after
	# ready counts as the path traced one. _correct() is checked every frame so a late frame cannot hide the time.
	if _first_ready >= 0 and _first_correct < 0 and _correct():
		_first_correct = _frames
		print("first correct picture after ready: frame %d, %d ms (at %d ms since start; ready was at frame %d)" % [_frames, ms, Time.get_ticks_msec(), _first_ready])
	if _frames > 1 and ms - _last_slow_report > 5000 and _first_ready < 0:
		_last_slow_report = ms
		print("waiting: frame %d, %d ms, reasons %d, pending %d" % [_frames, ms, reasons, pending])
	if _frames % 600 == 0:
		print("frame %d, %d ms, reasons %d, pending %d" % [_frames, ms, reasons, pending])
	if _first_correct >= 0 and _first_ready >= 0 and _frames > _first_correct + 60:
		print("done")
		quit()
	elif ms > 900000:
		print("FAIL: not ready and correct after 900 s")
		quit(1)
	return false
