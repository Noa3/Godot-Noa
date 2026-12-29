# Custom shader inputs under path tracing (GodotN). Four emissive quads side by side, each with its own ShaderMaterial,
# rendered by the path tracer, pixel read back at the middle of each quad. Prints PASS or FAIL per point and what an
# unfixed build shows:
#   ref     plain green emission. Must stay green even though another material has a Texture2DArray (note 9: without the
#           fix the whole bindless table is invalid, nothing has its uniform set and the picture is empty/black).
#   array   a Texture2DArray uniform. Not sampled by ray tracing yet, so only a warning naming the uniform is expected;
#           the quad may show anything but the ref quad must be fine.
#   vecarr  uniform vec3 colors[3] = (red, green, blue), shader uses colors[1] (note 10: without the fix the array reads
#           zeros, black).
#   global  a global sampler2D set to a blue image only AFTER the first frames (note 17: without the fix the material
#           keeps reading the white default texture, white).
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_custom_uniform_check.gd
extends SceneTree

const SHADER_REF := "shader_type spatial; render_mode unshaded; void fragment() { ALBEDO = vec3(0.0, 0.8, 0.0); }"
const SHADER_ARRAY := "shader_type spatial; uniform sampler2DArray arr; void fragment() { ALBEDO = vec3(0.0); EMISSION = texture(arr, vec3(UV, 1.0)).rgb; }"
const SHADER_VECARR := "shader_type spatial; uniform vec3 colors[3]; void fragment() { ALBEDO = vec3(0.0); EMISSION = colors[1]; }"
const SHADER_GLOBAL := "shader_type spatial; global uniform sampler2D late_tex; void fragment() { ALBEDO = vec3(0.0); EMISSION = texture(late_tex, UV).rgb; }"

var _frames := 0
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
	RenderingServer.global_shader_parameter_add("late_tex", RenderingServer.GLOBAL_VAR_TYPE_SAMPLER2D, null)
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
	if _frames < 6 or RenderingServer.get_rendering_not_ready_reasons() != 0 and _frames < 3000:
		return false
	if _frames == 60:
		# Set only after the materials have been captured by ray tracing once.
		var im := Image.create(4, 4, false, Image.FORMAT_RGBA8)
		im.fill(Color(0, 0, 1))
		RenderingServer.global_shader_parameter_set("late_tex", ImageTexture.create_from_image(im))
		return false
	if _frames < 140:
		return false
	var img := root.get_texture().get_image()
	var ref := _pixel(img, -3.0)
	var vec := _pixel(img, 1.0)
	var glob := _pixel(img, 3.0)
	var ok_ref := ref.g > 0.3 and ref.r < 0.15
	var ok_vec := vec.g > 0.3 and vec.r < 0.15 and vec.b < 0.15
	var ok_glob := glob.b > 0.5 and glob.r < 0.2
	print("9  array  : ref quad %s (ref=%s; unfixed build: no uniform set for any material, black/empty)" % ["PASS" if ok_ref else "FAIL", ref])
	print("10 vec3[] : %s (colors[1] -> %s; unfixed build: black)" % ["PASS" if ok_vec else "FAIL", vec])
	print("17 global : %s (late global texture -> %s; unfixed build: white)" % ["PASS" if ok_glob else "FAIL", glob])
	quit()
	return false
