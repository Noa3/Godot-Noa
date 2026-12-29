# Custom shader inputs under path tracing (GodotN). Four emissive quads side by side, each with its own ShaderMaterial,
# rendered by the path tracer, pixel read back at the middle of each quad. Prints PASS or FAIL per point and what an
# unfixed build shows:
#   ref     plain green emission. Must stay green even though another material has a Texture2DArray (note 9: without the
#           fix the whole bindless table is invalid, nothing has its uniform set and the picture is empty/black).
#   array   a Texture2DArray uniform. Not sampled by ray tracing yet, so only a warning naming the uniform is expected;
#           the quad may show anything but the ref quad must be fine.
#   vecarr  uniform vec3 colors[3] = (red, green, blue), shader uses colors[1] (note 10: without the fix the array reads
#           zeros, black).
#   early   (17b) a global sampler2D set before the first frame; tells "set later" apart from "never works".
#   global  a global sampler2D set to a blue image only AFTER the first frames (note 17: without the fix the material
#           keeps reading the white default texture, white).
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_custom_uniform_check.gd
extends SceneTree

const SHADER_REF := "shader_type spatial; render_mode unshaded; void fragment() { ALBEDO = vec3(0.0, 0.8, 0.0); }"
# Ray tracing cannot sample an array texture (its table is texture2D only), so that build of the shader has its own branch.
const SHADER_ARRAY := "shader_type spatial; uniform sampler2DArray arr;\nvoid fragment() { ALBEDO = vec3(0.0);\n#if defined(RT)\nEMISSION = vec3(0.0, 0.0, 0.5);\n#else\nEMISSION = texture(arr, vec3(UV, 1.0)).rgb;\n#endif\n}"
const SHADER_VECARR := "shader_type spatial; uniform vec3 colors[3]; void fragment() { ALBEDO = vec3(0.0); EMISSION = colors[1]; }"
const SHADER_GLOBAL := "shader_type spatial; global uniform sampler2D late_tex; void fragment() { ALBEDO = vec3(0.0); EMISSION = texture(late_tex, UV).rgb; }"
const SHADER_EARLY := "shader_type spatial; global uniform sampler2D early_tex; void fragment() { ALBEDO = vec3(0.0); EMISSION = texture(early_tex, UV).rgb; }"

var _frames := 0
var _ready_streak := 0
var _since_ready := 0
var _wait_start_msec := 0
var _last_wait_report := 0
var _early_texture: ImageTexture
var _late_texture: ImageTexture
var _cam: Camera3D
var _names := ["ref", "array", "vecarr", "global"]

func _quad(x: float, code: String) -> ShaderMaterial:
	var mi := MeshInstance3D.new()
	var q := QuadMesh.new()
	q.size = Vector2(1.6, 1.6)
	mi.mesh = q
	mi.position = Vector3(x, 0, 0)
	var sh := Shader.new()
	sh.code = code
	var m := ShaderMaterial.new()
	m.shader = sh
	mi.material_override = m
	root.add_child(mi)
	return m

func _initialize() -> void:
	# --log prints how ray tracing resolves each texture uniform ("RT material N: texture ... -> bindless I").
	if "--log" in OS.get_cmdline_user_args():
		ProjectSettings.set_setting("rendering/pathtracing/debug/log_custom_materials", true)
	RenderingServer.global_shader_parameter_add("late_tex", RenderingServer.GLOBAL_VAR_TYPE_SAMPLER2D, null)
	RenderingServer.global_shader_parameter_add("early_tex", RenderingServer.GLOBAL_VAR_TYPE_SAMPLER2D, null)
	var early := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	early.fill(Color(0, 0, 1))
	_early_texture = ImageTexture.create_from_image(early)
	RenderingServer.global_shader_parameter_set("early_tex", _early_texture)
	_cam = Camera3D.new()
	_cam.position = Vector3(0, 0, 8)
	root.add_child(_cam)
	_quad(-3.0, SHADER_REF)
	var ma := _quad(-1.0, SHADER_ARRAY)
	var imgs: Array[Image] = []
	for i in 2:
		var im := Image.create(4, 4, false, Image.FORMAT_RGBA8)
		im.fill(Color(1, 0, 0) if i == 0 else Color(0, 0, 1))
		imgs.append(im)
	var tex := Texture2DArray.new()
	tex.create_from_images(imgs)
	ma.set_shader_parameter("arr", tex)
	var mv := _quad(1.0, SHADER_VECARR)
	mv.set_shader_parameter("colors", PackedVector3Array([Vector3(1, 0, 0), Vector3(0, 0.8, 0), Vector3(0, 0, 1)]))
	_quad(3.0, SHADER_GLOBAL)
	_quad(5.0, SHADER_EARLY)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.1, 0.1, 0.1)
	we.environment = env
	root.add_child(we)

func _pixel(img: Image, x: float) -> Color:
	var p := _cam.unproject_position(Vector3(x, 0, 0))
	return img.get_pixelv(Vector2i(p)).srgb_to_linear()

func _process(_d: float) -> bool:
	if _frames == 0:
		RenderingServer.set_raytracing_mode(2)
	_frames += 1
	# Wait until rendering has been ready for 20 frames in a row, with no hit shader pending. A cold shader cache can take
	# minutes: wait by time (frames are fast while compiling) and count everything below from the ready point.
	if RenderingServer.get_rendering_not_ready_reasons() != 0 or RenderingServer.get_raytracing_pending_shader_count() != 0:
		_ready_streak = 0
		if _wait_start_msec == 0:
			_wait_start_msec = Time.get_ticks_msec()
		var waited_s := (Time.get_ticks_msec() - _wait_start_msec) / 1000
		if waited_s > 900:
			print("FAIL: ray tracing shaders were still compiling after 900 s")
			quit(1)
			return false
		if waited_s / 15 > _last_wait_report:
			_last_wait_report = waited_s / 15
			print("waiting for ray tracing shaders to compile (%d s) ..." % waited_s)
		return false
	_ready_streak += 1
	if _ready_streak < 20:
		return false
	_since_ready += 1
	if _since_ready == 10:
		# Set only after the materials have been captured by ray tracing once.
		var im := Image.create(4, 4, false, Image.FORMAT_RGBA8)
		im.fill(Color(0, 0, 1))
		_late_texture = ImageTexture.create_from_image(im)
		RenderingServer.global_shader_parameter_set("late_tex", _late_texture)
		return false
	if _since_ready < 90:
		return false
	var img := root.get_texture().get_image()
	var ref := _pixel(img, -3.0)
	var vec := _pixel(img, 1.0)
	var glob := _pixel(img, 3.0)
	var early := _pixel(img, 5.0)
	var ok_ref := ref.g > 0.3 and ref.r < 0.15
	var ok_vec := vec.g > 0.3 and vec.r < 0.15 and vec.b < 0.15
	var ok_glob := glob.b > 0.5 and glob.r < 0.2
	print("9  array  : ref quad %s (ref=%s; unfixed build: no uniform set for any material, black/empty)" % ["PASS" if ok_ref else "FAIL", ref])
	print("10 vec3[] : %s (colors[1] -> %s; unfixed build: black)" % ["PASS" if ok_vec else "FAIL", vec])
	var ok_early := early.b > 0.5 and early.r < 0.2
	print("17b early : %s (global set before the first frame -> %s; FAIL here means global textures do not reach ray tracing at all)" % ["PASS" if ok_early else "FAIL", early])
	print("17 global : %s (late global texture -> %s; unfixed build: white)" % ["PASS" if ok_glob else "FAIL", glob])
	quit()
	return false
