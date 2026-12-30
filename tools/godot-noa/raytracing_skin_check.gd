# Skin layer check for path tracing (Godot-Noa): one SkinMaterial sphere per layer, rendered by the rasterizer (mode 0)
# and the path tracer (mode 2). For each layer it prints the mean and contrast (standard deviation) of the linear luminance
# of the centre patch and the PT/raster ratios, so a layer that PT reads differently shows up as its own row instead of
# being guessed from a face. Layers are switched on one at a time on top of "plain" (everything off).
# A contrast ratio well below 1.0 on a texture row means the raster blurs the texture (screen space SSS) and PT does not
# have the same softening, or the other way round for values above 1.0.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_skin_check.gd
#
# Each variant waits until get_rendering_not_ready_reasons() is 0 (custom hit groups compiled) and then 24 frames.
extends SceneTree

const VARIANTS := [
	"plain", "albedo_tex", "blotch_albedo", "ao_tint", "normal", "detail_normal", "sss", "sss_blotch", "sss_mask", "fuzz",
	"transmittance", "all"
]

var _step := 0
var _phase_frames := 0
var _mat: SkinMaterial
var _mesh: MeshInstance3D
var _results := {}
var _tex_checker: ImageTexture
var _tex_blotch: ImageTexture
var _tex_normal: ImageTexture

func _make_checker() -> ImageTexture:
	var img := Image.create(64, 64, false, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			var on := ((x / 8) + (y / 8)) % 2 == 0
			img.set_pixel(x, y, Color(0.95, 0.95, 0.95) if on else Color(0.6, 0.6, 0.6))
	return ImageTexture.create_from_image(img)

# Round pink patches on white, like the age spots and capillary patches on the benchmark face.
func _make_blotch() -> ImageTexture:
	var img := Image.create(128, 128, false, Image.FORMAT_RGB8)
	for y in 128:
		for x in 128:
			var d := Vector2(fposmod(x, 32.0) - 16.0, fposmod(y, 32.0) - 16.0).length() / 10.0
			var k := clampf(1.0 - d, 0.0, 1.0)
			k = k * k * (3.0 - 2.0 * k)
			img.set_pixel(x, y, Color(1.0, 1.0 - 0.45 * k, 1.0 - 0.4 * k))
	img.generate_mipmaps()
	return ImageTexture.create_from_image(img)

func _make_normal() -> ImageTexture:
	var img := Image.create(64, 64, false, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			var nx := 0.6 * cos(x * 0.4) * sin(y * 0.4)
			var ny := 0.6 * sin(x * 0.4) * cos(y * 0.4)
			var nz := sqrt(maxf(1.0 - nx * nx - ny * ny, 0.0))
			img.set_pixel(x, y, Color(nx * 0.5 + 0.5, ny * 0.5 + 0.5, nz * 0.5 + 0.5))
	return ImageTexture.create_from_image(img)

func _initialize() -> void:
	_tex_checker = _make_checker()
	_tex_blotch = _make_blotch()
	_tex_normal = _make_normal()
	_mesh = MeshInstance3D.new()
	var s := SphereMesh.new()
	s.radius = 1.0
	s.height = 2.0
	s.radial_segments = 96
	s.rings = 48
	_mesh.mesh = s
	root.add_child(_mesh)
	var c := Camera3D.new()
	c.position = Vector3(0, 0, 3)
	root.add_child(c)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-35, 30, 0)
	sun.shadow_enabled = true
	root.add_child(sun)
	var we := WorldEnvironment.new()
	we.environment = Environment.new()
	we.environment.background_mode = Environment.BG_COLOR
	we.environment.background_color = Color(0.3, 0.35, 0.4)
	we.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	we.environment.ambient_light_color = Color(0.3, 0.35, 0.4)
	root.add_child(we)

func _apply(v: String) -> void:
	_mat = SkinMaterial.new()
	_mat.set_shader_parameter("sss_strength", 0.0)
	_mat.set_shader_parameter("fuzz", 0.0)
	_mat.set_shader_parameter("detail_strength", 0.0)
	_mat.set_shader_parameter("uv_scale", Vector2(3, 3))
	_mesh.material_override = _mat
	var all := v == "all"
	if v == "albedo_tex" or all:
		_mat.set_shader_parameter("albedo_texture", _tex_checker)
	if v == "blotch_albedo" or v == "sss_blotch" or all:
		_mat.set_shader_parameter("albedo_texture", _tex_blotch)
	if v == "ao_tint" or all:
		_mat.set_shader_parameter("ao_texture", _tex_checker)
	if v == "normal" or all:
		_mat.set_shader_parameter("normal_texture", _tex_normal)
	if v == "detail_normal" or all:
		_mat.set_shader_parameter("detail_normal_texture", _tex_normal)
		_mat.set_shader_parameter("detail_strength", 1.0)
	if v == "sss" or v == "sss_blotch" or v == "sss_mask" or v == "transmittance" or all:
		_mat.set_shader_parameter("sss_strength", 0.8)
	if v == "sss_mask":
		_mat.set_shader_parameter("sss_mask", _tex_checker)
	if v == "fuzz" or all:
		_mat.set_shader_parameter("fuzz", 1.0)
	if v == "transmittance":
		_mat.set_shader_parameter("transmittance_boost", 1.0)
		_mat.set_shader_parameter("light_distance_cm", 20.0)

func _process(_d: float) -> bool:
	var idx := _step
	if idx >= VARIANTS.size() * 2:
		_report()
		quit()
		return false
	var v: String = VARIANTS[idx / 2]
	var mode := 0 if idx % 2 == 0 else 2
	if _phase_frames == 0:
		_apply(v)
		RenderingServer.set_raytracing_mode(mode)
	_phase_frames += 1
	if _phase_frames < 6 or RenderingServer.get_rendering_not_ready_reasons() != 0 and _phase_frames < 3000:
		return false
	if _phase_frames < 30:
		return false
	var img := root.get_texture().get_image()
	var w := img.get_width()
	var h := img.get_height()
	var sum := 0.0
	var sum2 := 0.0
	var n := 0
	for y in range(h * 3 / 10, h * 7 / 10):
		for x in range(w * 3 / 10, w * 7 / 10):
			var col := img.get_pixel(x, y).srgb_to_linear()
			var l := col.r * 0.2126 + col.g * 0.7152 + col.b * 0.0722
			sum += l
			sum2 += l * l
			n += 1
	var mean := sum / n
	_results["%s/%d" % [v, mode]] = Vector2(mean, sqrt(maxf(sum2 / n - mean * mean, 0.0)))
	_step += 1
	_phase_frames = 0
	return false

func _report() -> void:
	for v in VARIANTS:
		var r: Vector2 = _results["%s/0" % v]
		var p: Vector2 = _results["%s/2" % v]
		print("%-15s raster mean %.4f contrast %.4f | pt mean %.4f contrast %.4f | mean ratio %.2f contrast ratio %.2f" % [
			v, r.x, r.y, p.x, p.y, p.x / maxf(r.x, 0.0001), p.y / maxf(r.y, 0.0001)])
