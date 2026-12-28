# Finds out which light component makes path tracing darker (or brighter) than the rasterizer (Godot-Noa).
# One sphere, seven set-ups that each isolate one term; for every one the script renders the rasterizer (mode 0) and the
# path tracer (mode 2) and prints the mean linear luminance of a patch in the middle of the sphere and the ratio PT / raster.
#
#   sun_diffuse       sun only, white matte sphere              -> the direct diffuse term
#   sun_specular      sun only, black dielectric, roughness 0.5 -> the direct specular term (highlight)
#   ambient_diffuse   uniform sky and ambient 0.5, white matte  -> sky light on a diffuse surface
#   ambient_specular  uniform sky and ambient 0.5, black dielectric -> sky reflection (Fresnel, DFG)
#   furnace           uniform sky and ambient 1.0, white matte  -> energy conservation, the ratio should be 1, value 1
#   textured_sun      sun only, checker albedo texture          -> colour handling of textures with direct light
#   textured_ambient  uniform sky, checker albedo texture       -> the same with sky light
#   sky_furnace       a real Sky resource of one uniform colour 1.0, white matte -> ratio 1 means the sky path is right
#   sky_unused        a bright Sky assigned but background colour black and ambient disabled -> both renderers must stay dark
#   sky_and_sun       default procedural sky plus the sun, white matte -> the realistic case behind the map check
#   alpha_sun         white sphere with 50 % alpha blending, sun only -> transparency with direct light
#   alpha_ambient     the same under a uniform sky 0.5 -> transparency with ambient light (a gap here, with sun_* fine, is the
#                     transparent layers' indirect light)
#   glass_clear       a clear, untinted glass sphere (refraction) in a uniform environment of 1.0 -> physically the sphere
#                     is invisible: the path traced value must be about 1.0 (0.9 to 1.0) and never brighter. The raster
#                     value is not the reference here (its refraction is a screen-space copy). Needs 3 or more bounces.
#   coat_furnace      white dielectric with clear coat 1.0 under a uniform SKY of 1.0 -> energy conserving, both renderers must
#                     give 1.0 at every bounce count (finds a wrong coat weight)
#   coat_flat         the same with a flat colour background and ambient colour (no Sky resource): the coat must reflect
#                     the colour, value 1.0 as well
#   sky_procedural    default procedural sky, white matte        -> the same with a gradient and a sun disc
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_brightness_check.gd
#
# Reading the result: a ratio far from 1 in sun_diffuse or furnace points at light units or energy loss; in
# *_specular at the specular lobe or Fresnel; if only the textured_* rows are low, the albedo texture is read wrongly
# (colour space). Each row uses the same sun and sky for both renderers.
extends SceneTree

const VARIANTS := ["sun_diffuse", "sun_specular", "ambient_diffuse", "ambient_specular", "furnace", "textured_sun", "textured_ambient", "sky_furnace", "sky_procedural", "sky_unused", "sky_and_sun", "alpha_sun", "alpha_ambient", "glass_clear", "coat_furnace", "coat_flat"]
const SETTLE_FRAMES := 24

var _step := 0
var _phase_frames := 0
var _mat: StandardMaterial3D
var _mesh: MeshInstance3D
var _sun: DirectionalLight3D
var _env: Environment
var _results := {}
var _checker: ImageTexture

func _initialize() -> void:
	var img := Image.create(64, 64, false, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			var on := ((x / 8) + (y / 8)) % 2 == 0
			img.set_pixel(x, y, Color(0.9, 0.9, 0.9) if on else Color(0.15, 0.15, 0.15))
	_checker = ImageTexture.create_from_image(img)
	_mesh = MeshInstance3D.new()
	var s := SphereMesh.new()
	s.radial_segments = 96
	s.rings = 48
	_mesh.mesh = s
	root.add_child(_mesh)
	var c := Camera3D.new()
	root.add_child(c)
	c.look_at_from_position(Vector3(0, 0, 3), Vector3.ZERO)
	_sun = DirectionalLight3D.new()
	_sun.rotation_degrees = Vector3(-35, 30, 0)
	_sun.shadow_enabled = true
	root.add_child(_sun)
	var we := WorldEnvironment.new()
	_env = Environment.new()
	_env.background_mode = Environment.BG_COLOR
	we.environment = _env
	root.add_child(we)

func _apply(v: String) -> void:
	_mat = StandardMaterial3D.new()
	_mat.albedo_color = Color(1, 1, 1)
	_mat.roughness = 1.0
	_mat.metallic_specular = 0.0
	_mesh.material_override = _mat
	var sky := v.begins_with("ambient") or v == "furnace" or v == "textured_ambient" or v == "alpha_ambient" or v == "glass_clear" or v == "coat_flat"
	var level := 1.0 if (v == "furnace" or v == "glass_clear" or v == "coat_flat") else 0.5
	_sun.visible = not sky
	_env.background_color = Color(level, level, level) if sky else Color(0, 0, 0)
	_env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR if sky else Environment.AMBIENT_SOURCE_DISABLED
	_env.ambient_light_color = Color(level, level, level)
	_env.ambient_light_energy = 1.0
	_env.sky = null
	_env.background_mode = Environment.BG_COLOR # Every row starts from a colour background (the sky rows before change it).
	if v == "sky_unused":
		var su := Sky.new()
		su.sky_material = ProceduralSkyMaterial.new()
		_env.sky = su
		_env.background_mode = Environment.BG_COLOR
		_env.background_color = Color(0, 0, 0)
		_env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
		_env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
		_sun.visible = false
	elif v == "sky_and_sun":
		var ss := Sky.new()
		ss.sky_material = ProceduralSkyMaterial.new()
		_env.sky = ss
		_env.background_mode = Environment.BG_SKY
		_env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
		_env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
		_sun.visible = true
	if v == "sky_furnace" or v == "sky_procedural" or v == "coat_furnace":
		var sm := ProceduralSkyMaterial.new()
		if v == "sky_furnace" or v == "coat_furnace":
			for prop in ["sky_top_color", "sky_horizon_color", "ground_horizon_color", "ground_bottom_color"]:
				sm.set(prop, Color(1, 1, 1))
			sm.sun_angle_max = 0.0
			sm.sun_curve = 1.0
			sm.sky_energy_multiplier = 1.0
		var sk := Sky.new()
		sk.sky_material = sm
		_env.sky = sk
		_env.background_mode = Environment.BG_SKY
		_env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
		_sun.visible = false
	_env.reflected_light_source = Environment.REFLECTION_SOURCE_BG
	match v:
		"coat_furnace", "coat_flat":
			_mat.clearcoat_enabled = true
			_mat.clearcoat = 1.0
			_mat.clearcoat_roughness = 0.03
			_mat.roughness = 1.0
		"glass_clear":
			_mat.refraction_enabled = true
			_mat.refraction_scale = 0.05
			_mat.albedo_color = Color(1, 1, 1)
			_mat.roughness = 0.0
		"alpha_sun", "alpha_ambient":
			_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
			_mat.albedo_color = Color(1, 1, 1, 0.5)
		"sun_specular", "ambient_specular":
			_mat.albedo_color = Color(0, 0, 0)
			_mat.roughness = 0.5
			_mat.metallic_specular = 0.5
		"textured_sun", "textured_ambient":
			_mat.albedo_texture = _checker

func _process(_d: float) -> bool:
	if _step >= VARIANTS.size() * 2:
		_report()
		quit()
		return false
	var v: String = VARIANTS[_step / 2]
	var mode := 0 if _step % 2 == 0 else 2
	if _phase_frames == 0:
		_apply(v)
		RenderingServer.set_raytracing_mode(mode)
	_phase_frames += 1
	if _phase_frames < SETTLE_FRAMES or RenderingServer.get_rendering_not_ready_reasons() != 0:
		return false
	var img := root.get_texture().get_image()
	var w := img.get_width()
	var h := img.get_height()
	var sum := 0.0
	var n := 0
	for y in range(h * 4 / 10, h * 6 / 10):
		for x in range(w * 4 / 10, w * 6 / 10):
			var col := img.get_pixel(x, y).srgb_to_linear()
			sum += col.r * 0.2126 + col.g * 0.7152 + col.b * 0.0722
			n += 1
	_results["%s/%d" % [v, mode]] = sum / float(n)
	_step += 1
	_phase_frames = 0
	return false

func _report() -> void:
	for v in VARIANTS:
		var r: float = _results["%s/0" % v]
		var p: float = _results["%s/2" % v]
		var verdict := ""
		if v == "coat_furnace" or v == "coat_flat":
			verdict = "  -> " + ("OK" if absf(p - 1.0) < 0.06 else "WRONG, energy conservation expects 1.0")
		if v == "glass_clear":
			verdict = "  -> " + ("OK" if p >= 0.9 and p <= 1.03 else "WRONG, expected 0.9 to 1.0 (never brighter than the environment)")
		print("%-17s raster %.4f  pathtraced %.4f  ratio %.2f%s" % [v, r, p, p / maxf(r, 0.0001), verdict])
