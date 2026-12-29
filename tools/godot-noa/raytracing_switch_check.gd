# Switch-when-ready check for path tracing (GodotN): eight quads, each with its own custom shader whose colour uniform is
# called "tint" (the stand-in shader used while a hit shader compiles does not know that name and draws such a surface
# white). Path tracing is switched on at the first frame. Every frame the pixel in the middle of each quad is read; a quad
# that is nearly white (all channels > 0.6, linear) counts as a white frame. Prints, per frame with a change, the pending
# shader count and the rendering not-ready reasons, then a summary.
#
#   --switch=1   rendering/raytracing/switch_when_ready on: expect PASS (no white frame, the picture is the normal one
#                until the shaders are ready, then path traced)
#   --switch=0   old behaviour: on a cold shader cache white frames are expected and the line says "old behaviour"
#
# Needs an empty shader cache for a meaningful run (delete the project's shader cache folder first, or pass --fresh to
# change the shader code with a random comment so each run compiles again).
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_switch_check.gd -- --switch=1 --fresh
extends SceneTree

const QUADS := 8

var _frames := 0
var _cam: Camera3D
var _white_frames := 0
var _first_ready := -1
var _last_pending := -1
var _last_reasons := -1
var _max_pending := 0

func _arg(name: String, fallback: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a == "--" + name:
			return "1"
		if a.begins_with("--%s=" % name):
			return a.substr(name.length() + 3)
	return fallback

func _initialize() -> void:
	ProjectSettings.set_setting("rendering/raytracing/switch_when_ready", _arg("switch", "1") == "1")
	_cam = Camera3D.new()
	_cam.position = Vector3(0, 0, 9)
	root.add_child(_cam)
	var salt := str(randi()) if _arg("fresh", "0") == "1" else "0"
	for i in QUADS:
		var mi := MeshInstance3D.new()
		var q := QuadMesh.new()
		q.size = Vector2(1.6, 1.6)
		mi.mesh = q
		mi.position = Vector3(-7.0 + float(i) * 2.0, 0, 0)
		var sh := Shader.new()
		sh.code = "shader_type spatial; render_mode unshaded; // %s %d\nuniform vec3 tint = vec3(0.1, 0.4, 0.1);\nvoid fragment() { ALBEDO = tint * %0.2f; }" % [salt, i, 1.0 + float(i) * 0.01]
		var m := ShaderMaterial.new()
		m.shader = sh
		mi.material_override = m
		root.add_child(mi)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.1, 0.1, 0.1)
	we.environment = env
	root.add_child(we)

func _process(_d: float) -> bool:
	if _frames == 0:
		RenderingServer.set_raytracing_mode(2)
	_frames += 1
	var pending := RenderingServer.get_raytracing_pending_shader_count()
	var reasons := RenderingServer.get_rendering_not_ready_reasons()
	_max_pending = maxi(_max_pending, pending)
	if pending != _last_pending or reasons != _last_reasons:
		print("frame %d: pending shaders %d, not ready reasons %d" % [_frames, pending, reasons])
		_last_pending = pending
		_last_reasons = reasons
	if _frames >= 4:
		var img := root.get_texture().get_image()
		for i in QUADS:
			var p := _cam.unproject_position(Vector3(-7.0 + float(i) * 2.0, 0, 0))
			var c := img.get_pixelv(Vector2i(p)).srgb_to_linear()
			if minf(c.r, minf(c.g, c.b)) > 0.6:
				_white_frames += 1
				break
	if pending == 0 and reasons == 0 and _frames > 10 and _first_ready < 0:
		_first_ready = _frames
	# Run a while past the moment everything is ready, at most ten minutes of frames.
	if (_first_ready >= 0 and _frames > _first_ready + 60) or _frames > 36000:
		var sw := _arg("switch", "1") == "1"
		var verdict := "PASS" if _white_frames == 0 else ("FAIL" if sw else "old behaviour, white frames expected on a cold cache")
		print("%s: switch_when_ready=%s, white frames %d of %d, most pending %d, ready at frame %d" % [verdict, str(sw), _white_frames, _frames, _max_pending, _first_ready])
		quit()
	return false
