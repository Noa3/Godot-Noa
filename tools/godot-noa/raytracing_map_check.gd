# Map and feature check for path tracing (Godot-Noa): one StandardMaterial3D sphere per map or feature, rendered by the
# rasterizer (mode 0) and the path tracer (mode 2). For each one it compares the mean and the contrast (standard
# deviation) of the linear luminance of the sphere's centre patch and prints OK or DIFFERENT. A feature that path
# tracing ignores shows up as a DIFFERENT contrast (texture lost) or mean. Small differences are normal (path tracing is
# global illumination, the raster has a fixed ambient), so the tolerance is loose: the point is to find missing maps.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_map_check.gd
#
# Each variant waits until get_rendering_not_ready_reasons() is 0 (custom hit groups finished compiling) and then 24 frames.
extends SceneTree

const VARIANTS := [
	"base", "albedo_tex", "normal", "roughness_tex", "metallic_tex", "orm", "ao", "emission_tex", "heightmap", "detail_albedo",
	"detail_normal", "rim", "clearcoat", "anisotropy", "backlight", "sss", "transmittance", "refraction", "triplanar",
	"uv2_scale", "alpha_scissor", "alpha_hash", "alpha_blend", "vertex_color", "unshaded", "toon_diffuse", "burley_diffuse"
]
const MEAN_TOLERANCE := 0.35 # relative
const CONTRAST_TOLERANCE := 0.5 # relative

var _step := 0
var _phase_frames := 0
var _mat: StandardMaterial3D
var _mesh: MeshInstance3D
var _results := {}
var _tex_checker: ImageTexture
var _tex_bump: ImageTexture
var _tex_normal: ImageTexture

func _make_checker() -> ImageTexture:
	var img := Image.create(64, 64, false, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			var on := ((x / 8) + (y / 8)) % 2 == 0
			img.set_pixel(x, y, Color(0.9, 0.9, 0.9) if on else Color(0.15, 0.15, 0.15))
	return ImageTexture.create_from_image(img)

func _make_bump() -> ImageTexture:
	var img := Image.create(64, 64, false, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			var v := 0.5 + 0.5 * sin(x * 0.4) * sin(y * 0.4)
			img.set_pixel(x, y, Color(v, v, v))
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
	_tex_bump = _make_bump()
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
	_mat = StandardMaterial3D.new()
	_mat.albedo_color = Color(0.8, 0.6, 0.5)
	_mat.roughness = 0.5
	_mesh.material_override = _mat
	match v:
		"albedo_tex": _mat.albedo_texture = _tex_checker
		"normal":
			_mat.normal_enabled = true
			_mat.normal_texture = _tex_normal
		"roughness_tex":
			_mat.roughness_texture = _tex_bump
		"metallic_tex":
			_mat.metallic_texture = _tex_bump
			_mat.metallic = 1.0
		"orm":
			_mat.orm_texture = _tex_bump
		"ao":
			_mat.ao_enabled = true
			_mat.ao_texture = _tex_checker
			_mat.ao_light_affect = 1.0
		"emission_tex":
			_mat.emission_enabled = true
			_mat.emission_texture = _tex_checker
			_mat.emission_energy_multiplier = 1.0
		"heightmap":
			_mat.heightmap_enabled = true
			_mat.heightmap_texture = _tex_bump
			_mat.heightmap_scale = 8.0
			_mat.albedo_texture = _tex_checker
		"detail_albedo":
			_mat.detail_enabled = true
			_mat.detail_albedo = _tex_checker
			_mat.detail_blend_mode = BaseMaterial3D.BLEND_MODE_MIX
		"detail_normal":
			_mat.detail_enabled = true
			_mat.detail_normal = _tex_normal
		"rim":
			_mat.rim_enabled = true
			_mat.rim = 1.0
		"clearcoat":
			_mat.clearcoat_enabled = true
			_mat.clearcoat = 1.0
			_mat.clearcoat_roughness = 0.03
			_mat.roughness = 0.6
		"anisotropy":
			_mat.anisotropy_enabled = true
			_mat.anisotropy = 1.0
			_mat.metallic = 1.0
			_mat.roughness = 0.35
		"backlight":
			_mat.backlight_enabled = true
			_mat.backlight = Color(0.8, 0.3, 0.2)
		"sss":
			_mat.subsurf_scatter_enabled = true
			_mat.subsurf_scatter_strength = 1.0
		"transmittance":
			_mat.subsurf_scatter_enabled = true
			_mat.subsurf_scatter_transmittance_enabled = true
			_mat.subsurf_scatter_transmittance_color = Color(1, 0.4, 0.3)
		"refraction":
			_mat.refraction_enabled = true
			_mat.refraction_scale = 0.1
			_mat.albedo_color = Color(0.8, 0.8, 1.0, 0.5)
			_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		"triplanar":
			_mat.albedo_texture = _tex_checker
			_mat.uv1_triplanar = true
		"uv2_scale":
			_mat.albedo_texture = _tex_checker
			_mat.uv1_scale = Vector3(3, 3, 1)
		"alpha_scissor":
			_mat.albedo_texture = _tex_checker
			_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR
			_mat.alpha_scissor_threshold = 0.5
			_mat.albedo_color = Color(1, 1, 1, 0.6)
		"alpha_hash":
			_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_HASH
			_mat.albedo_color = Color(0.8, 0.6, 0.5, 0.5)
		"alpha_blend":
			_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
			_mat.albedo_color = Color(0.8, 0.6, 0.5, 0.5)
		"vertex_color":
			_mat.vertex_color_use_as_albedo = true
		"unshaded": _mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		"toon_diffuse": _mat.diffuse_mode = BaseMaterial3D.DIFFUSE_TOON
		"burley_diffuse": _mat.diffuse_mode = BaseMaterial3D.DIFFUSE_BURLEY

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
	# Global brightness differences between the renderers (environment, ambient) must not flag every map, so each ratio
	# pt / raster is compared with the ratio of the "base" sphere without maps.
	var base_r: Vector2 = _results["base/0"]
	var base_p: Vector2 = _results["base/2"]
	var base_ratio := base_p.x / maxf(base_r.x, 0.0001)
	print("base ratio pt / raster: %.2f (other rows are judged relative to it)" % base_ratio)
	var different := 0
	for v in VARIANTS:
		var r: Vector2 = _results["%s/0" % v]
		var p: Vector2 = _results["%s/2" % v]
		var ratio := p.x / maxf(r.x, 0.0001)
		var mean_rel := absf(ratio / maxf(base_ratio, 0.0001) - 1.0)
		var con_ratio := p.y / maxf(r.y, 0.0001)
		var base_con_ratio := base_p.y / maxf(base_r.y, 0.0001)
		var con_rel := absf(con_ratio / maxf(base_con_ratio, 0.0001) - 1.0)
		var ok := mean_rel <= MEAN_TOLERANCE and (r.y < 0.01 or con_rel <= CONTRAST_TOLERANCE)
		if not ok:
			different += 1
		print("%-15s raster mean %.4f contrast %.4f | pt mean %.4f contrast %.4f | ratio %.2f (rel. to base %+.2f) | %s" % [v, r.x, r.y, p.x, p.y, ratio, ratio / maxf(base_ratio, 0.0001) - 1.0, "OK" if ok else "DIFFERENT"])
	print("%d of %d DIFFERENT" % [different, VARIANTS.size()])
