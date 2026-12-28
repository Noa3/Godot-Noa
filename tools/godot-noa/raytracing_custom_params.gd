# Path tracing check: custom shader parameters and textures must reach the hit shader, whenever they are set.
# Run on a machine with a ray tracing GPU:
#   godot --path <project with rendering/raytracing/enabled=true> -s res://raytracing_custom_params.gd
# Every variant draws a quad with an unshaded ShaderMaterial (colour = tint * texture * gain), once in raster and once in
# path tracing, and prints the mean colour of the middle of the image. Expected: ratio PT / raster between 0.9 and 1.1
# for every row, and "native_eye" / "native_skin" (the fork's EyeMaterial and SkinMaterial with textures set after
# creation, like the old-man scene does) must not be white or flat: their ratio is about 1 as well.
extends SceneTree

const VARIANTS := ["before", "after", "texture_after", "change_later", "native_eye", "native_skin"]
const FRAMES := 24
var _step := 0
var _quad: MeshInstance3D
var _results := {}
var _tex_a: ImageTexture
var _tex_b: ImageTexture

const SHADER := """
shader_type spatial;
render_mode unshaded;
uniform vec4 tint : source_color = vec4(1.0);
uniform float gain = 1.0;
uniform sampler2D color_tex : source_color, hint_default_white;
uniform sampler2D normal_tex : hint_normal;
void fragment() {
	vec3 n = texture(normal_tex, UV).rgb;
	ALBEDO = tint.rgb * texture(color_tex, UV).rgb * gain * (0.5 + 0.5 * n.z);
}
"""

func _solid(c: Color) -> ImageTexture:
	var img := Image.create(8, 8, false, Image.FORMAT_RGB8)
	img.fill(c)
	return ImageTexture.create_from_image(img)

func _initialize() -> void:
	_tex_a = _solid(Color(0.8, 0.2, 0.1))
	_tex_b = _solid(Color(0.1, 0.4, 0.9))
	_quad = MeshInstance3D.new()
	var q := QuadMesh.new()
	q.size = Vector2(2, 2)
	_quad.mesh = q
	root.add_child(_quad)
	var c := Camera3D.new()
	c.position = Vector3(0, 0, 2.5)
	root.add_child(c)
	var we := WorldEnvironment.new()
	we.environment = Environment.new()
	we.environment.background_mode = Environment.BG_COLOR
	we.environment.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	root.add_child(we)
	root.add_child(DirectionalLight3D.new())

func _make_material(v: String) -> Material:
	if v == "native_eye" or v == "native_skin":
		var cls := "EyeMaterial" if v == "native_eye" else "SkinMaterial"
		if not ClassDB.class_exists(cls):
			return null
		var m = ClassDB.instantiate(cls)
		if v == "native_eye":
			m.set_shader_parameter("iris_radius", 0.2)
			m.set_shader_parameter("iris_texture", _tex_b)
			m.set_shader_parameter("iris_texture_amount", 1.0)
			m.set_shader_parameter("sclera_texture", _tex_a)
		else:
			m.set_shader_parameter("albedo", Color(1, 1, 1))
			m.set_shader_parameter("albedo_texture", _tex_a)
			m.set_shader_parameter("normal_texture", _tex_b)
			m.set_shader_parameter("detail_strength", 0.8)
		return m
	var sm := ShaderMaterial.new()
	var sh := Shader.new()
	sh.code = SHADER
	sm.shader = sh
	return sm

func _set_params(m: Material, v: String, late: bool) -> void:
	if not m is ShaderMaterial or v.begins_with("native"):
		return
	if v == "texture_after" and not late:
		m.set_shader_parameter("tint", Color(0.9, 0.9, 0.9))
		m.set_shader_parameter("gain", 1.5)
		return
	m.set_shader_parameter("tint", Color(0.9, 0.9, 0.9))
	m.set_shader_parameter("gain", 1.5)
	m.set_shader_parameter("color_tex", _tex_b if v == "change_later" and late else _tex_a)

func _process(_d: float) -> bool:
	var idx := _step / FRAMES
	if idx >= VARIANTS.size() * 2:
		_report()
		quit()
		return false
	var v: String = VARIANTS[idx / 2]
	var mode := 0 if idx % 2 == 0 else 2
	var phase := _step % FRAMES
	if phase == 0:
		var m := _make_material(v)
		if m == null:
			_quad.material_override = null
		else:
			if v == "before" or v == "native_eye" or v == "native_skin":
				_set_params(m, v, false)
			_quad.material_override = m
		RenderingServer.set_raytracing_mode(mode)
	elif phase == 8:
		var m2 := _quad.material_override
		if m2 != null:
			if v == "after":
				_set_params(m2, v, true)
			elif v == "texture_after":
				_set_params(m2, v, true)
			elif v == "change_later":
				_set_params(m2, v, false)
	elif phase == 14 and v == "change_later" and _quad.material_override != null:
		_set_params(_quad.material_override, v, true)
	if phase == FRAMES - 1:
		# Custom hit groups compile in the background: hold the last frame until they are live, so the picture is the real one.
		if RenderingServer.get_rendering_not_ready_reasons() != 0:
			return false
		var img := root.get_texture().get_image()
		var w := img.get_width()
		var h := img.get_height()
		var sum := Vector3.ZERO
		var n := 0
		for y in range(h * 2 / 5, h * 3 / 5):
			for x in range(w * 2 / 5, w * 3 / 5):
				var col := img.get_pixel(x, y).srgb_to_linear()
				sum += Vector3(col.r, col.g, col.b)
				n += 1
		_results["%s/%d" % [v, mode]] = sum / float(n)
	_step += 1
	return false

func _report() -> void:
	for v in VARIANTS:
		var r: Vector3 = _results["%s/0" % v]
		var p: Vector3 = _results["%s/2" % v]
		var ratio := p.length() / maxf(r.length(), 0.0001)
		print("%-14s raster (%.3f %.3f %.3f)  pathtraced (%.3f %.3f %.3f)  ratio %.2f %s" % [v, r.x, r.y, r.z, p.x, p.y, p.z, ratio, "OK" if absf(ratio - 1.0) < 0.1 else "DIFFERENT"])
