# Eye check for path tracing (Godot-Noa): EyeMaterial on a sphere (planar front UV, iris in the middle) rendered by the
# rasterizer (mode 0) and the path tracer (mode 2), one directional light, flat grey background, no ambient light. Prints the
# mean luminance of three screen regions per row for both and the PT/raster ratio:
#   iris    a disc around the middle of the sphere (the iris, below the cornea)
#   sclera  a patch to the side of it (the white of the eye)
#   all     the whole sphere
# Rows:
#   plain          default look
#   iris_tex       iris_texture at full amount (a coloured checker): texture lookup through the parallax offset
#   sclera_tex     sclera_texture (noise) and redness
#   sclera_shade   sclera_shade_texture (a gradient multiplier; needs the shader of PR 659, ignored without it)
#   lids           lid shadow, corner tint and wet edge (AO + AO_LIGHT_AFFECT of the shader, see "Baked AO" in RAYTRACING.md)
#   parallax       the eye turned 50 degrees, cornea_refraction_index 1 (the simple parallax shift)
#   refract        the same with cornea_refraction_index 1.34 (Snell's law in the shader)
#   cornea_gloss   a bright flat background reflected by the cornea: the glossy dome, SPECULAR 0.55, roughness 0.04
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_eye_check.gd
#
# A ratio within 0.9..1.1 prints OK. Each row waits until get_rendering_not_ready_reasons() is 0.
extends SceneTree

const ROWS := ["plain", "iris_tex", "sclera_tex", "sclera_shade", "lids", "parallax", "refract", "cornea_gloss"]
const RADIUS := 0.5

var _step := 0
var _phase_frames := 0
var _eye: MeshInstance3D
var _light: DirectionalLight3D
var _env: Environment
var _results := {}

func _initialize() -> void:
	var c := Camera3D.new()
	c.position = Vector3(0, 0, 1.6)
	root.add_child(c)
	_light = DirectionalLight3D.new()
	_light.light_energy = 2.0
	_light.shadow_enabled = true
	_light.rotation_degrees = Vector3(-20, 20, 0)
	root.add_child(_light)
	var we := WorldEnvironment.new()
	_env = Environment.new()
	_env.background_mode = Environment.BG_COLOR
	_env.background_color = Color(0.1, 0.1, 0.1)
	_env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	_env.reflected_light_source = Environment.REFLECTION_SOURCE_BG
	we.environment = _env
	root.add_child(we)
	_eye = MeshInstance3D.new()
	_eye.mesh = _eye_mesh()
	root.add_child(_eye)

# A sphere whose UV is the planar projection seen from +Z, so UV (0.5, 0.5) is the middle of the front.
func _eye_mesh() -> ArrayMesh:
	var s := SphereMesh.new()
	s.radius = RADIUS
	s.height = RADIUS * 2.0
	s.radial_segments = 96
	s.rings = 48
	var arrays := s.get_mesh_arrays()
	var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var uvs := PackedVector2Array()
	uvs.resize(verts.size())
	for i in verts.size():
		uvs[i] = Vector2(0.5 + verts[i].x / (2.0 * RADIUS), 0.5 - verts[i].y / (2.0 * RADIUS))
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return m

func _checker() -> ImageTexture:
	var img := Image.create(64, 64, false, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			var on := ((x / 8) + (y / 8)) % 2 == 0
			img.set_pixel(x, y, Color(0.2, 0.5, 0.9) if on else Color(0.9, 0.7, 0.2))
	return ImageTexture.create_from_image(img)

func _noise() -> ImageTexture:
	var img := Image.create(64, 64, false, Image.FORMAT_RGB8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for y in 64:
		for x in 64:
			var g := rng.randf_range(0.6, 1.0)
			img.set_pixel(x, y, Color(g, g * 0.95, g * 0.9))
	return ImageTexture.create_from_image(img)

func _gradient() -> ImageTexture:
	var img := Image.create(64, 64, false, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			var g := lerpf(0.35, 1.0, float(y) / 63.0)
			img.set_pixel(x, y, Color(g, g, g))
	return ImageTexture.create_from_image(img)

# A flat sky instead of a background colour: the rasterizer reflects a sky but not a background colour (reflection source
# "background" with a colour reflects nothing there), so a colour made the cornea's mirror image appear in PT only.
func _set_background(p_grey: float) -> void:
	var sky_material := ProceduralSkyMaterial.new()
	var c := Color(p_grey, p_grey, p_grey)
	sky_material.sky_top_color = c
	sky_material.sky_horizon_color = c
	sky_material.ground_horizon_color = c
	sky_material.ground_bottom_color = c
	sky_material.sky_curve = 0.0001
	sky_material.ground_curve = 0.0001
	sky_material.sun_angle_max = 0.0
	sky_material.sun_curve = 0.0001
	var sky := Sky.new()
	sky.sky_material = sky_material
	_env.background_mode = Environment.BG_SKY
	_env.sky = sky

func _apply(v: String) -> void:
	var mat := EyeMaterial.new()
	_eye.rotation_degrees = Vector3.ZERO
	_set_background(0.1)
	match v:
		"iris_tex":
			mat.set_shader_parameter("iris_texture", _checker())
			mat.set_shader_parameter("iris_texture_amount", 1.0)
		"sclera_tex":
			mat.set_shader_parameter("sclera_texture", _noise())
			mat.set_shader_parameter("redness", 0.5)
		"sclera_shade":
			mat.set_shader_parameter("sclera_shade_texture", _gradient())
			mat.set_shader_parameter("sclera_shade_strength", 1.0)
		"lids":
			mat.set_shader_parameter("lid_shadow_strength", 1.0)
			mat.set_shader_parameter("corner_tint_amount", 1.0)
			mat.set_shader_parameter("wet_edge", 1.0)
		"parallax":
			_eye.rotation_degrees = Vector3(0, 50, 0)
		"refract":
			_eye.rotation_degrees = Vector3(0, 50, 0)
			mat.set_shader_parameter("cornea_refraction_index", 1.34)
		"cornea_gloss":
			_set_background(0.9)
	_eye.material_override = mat

# Mean linear luminance over a screen disc.
func _region_mean(img: Image, centre: Vector2, radius: float) -> float:
	var sum := 0.0
	var n := 0
	for y in range(int(centre.y - radius), int(centre.y + radius) + 1):
		for x in range(int(centre.x - radius), int(centre.x + radius) + 1):
			if Vector2(x, y).distance_to(centre) > radius:
				continue
			var col := img.get_pixel(x, y).srgb_to_linear()
			sum += col.r * 0.2126 + col.g * 0.7152 + col.b * 0.0722
			n += 1
	return sum / maxi(n, 1)

func _process(_d: float) -> bool:
	if _step >= ROWS.size() * 2:
		_report()
		quit()
		return false
	var v: String = ROWS[_step / 2]
	var mode := 0 if _step % 2 == 0 else 2
	if _phase_frames == 0:
		_apply(v)
		RenderingServer.set_raytracing_mode(mode)
	_phase_frames += 1
	if _phase_frames < 6 or RenderingServer.get_rendering_not_ready_reasons() != 0 and _phase_frames < 3000:
		return false
	if _phase_frames < 40:
		return false
	var img := root.get_texture().get_image()
	var size := Vector2(img.get_width(), img.get_height())
	var centre := size * 0.5
	# The sphere covers about 40 % of the image height at this distance.
	var diameter := size.y * 0.41
	_results["%s/%d/iris" % [v, mode]] = _region_mean(img, centre, diameter * 0.08)
	_results["%s/%d/sclera" % [v, mode]] = _region_mean(img, centre + Vector2(diameter * 0.33, 0.0), diameter * 0.05)
	_results["%s/%d/all" % [v, mode]] = _region_mean(img, centre, diameter * 0.45)
	_step += 1
	_phase_frames = 0
	return false

func _report() -> void:
	print("%-13s %-7s %-9s %-9s %s" % ["row", "region", "raster", "pt", "pt/raster"])
	for v in ROWS:
		for region in ["iris", "sclera", "all"]:
			var r: float = _results["%s/0/%s" % [v, region]]
			var p: float = _results["%s/2/%s" % [v, region]]
			var ratio := p / maxf(r, 0.00001)
			print("%-13s %-7s %.5f   %.5f   %.2f %s" % [v, region, r, p, ratio, "OK" if absf(ratio - 1.0) <= 0.1 else "DIFFERS"])
