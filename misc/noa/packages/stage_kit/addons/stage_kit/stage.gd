class_name Stage
extends RefCounted
## Stage: a few calls for a good-looking 3D scene made entirely from code.
##
## Every function is static and returns what it creates, so you can change it afterwards. Nothing is
## stored anywhere else. See README.md for the full list and three complete examples in demo/.
##
##   extends SceneTree
##   func _initialize() -> void:
##       Stage.look(root, "studio")
##       Stage.camera(root, Vector3(0, 2, 8), Vector3(0, 1, 0))
##       Stage.add(root, Stage.mesh("torus_knot"), Stage.material("gold"), Vector3(0, 1, 0))
##
## Works in Forward+, Mobile and Compatibility. Where Compatibility lacks an effect (screen-space
## reflections, MSAA of the 3D buffer on some drivers) the call leaves it out instead of failing.

const DIR := "res://addons/stage_kit/"
const Geometry := preload("stage_geometry.gd")


## Builds the environment of a scene and adds it to `parent` as a WorldEnvironment. Returns the Environment.
## preset: "studio" (product shots: hidden photo-studio lighting on a dark backdrop),
##         "day" (sky with clouds, sun with shadows, aerial perspective), "dusk" (same, low sun),
##         "space" (near-black background with wide glow for stars, galaxies and neon).
## options (all optional): exposure, bloom (0 off, 1 default), background (Color), ambient (energy),
##         sun_elevation and sun_azimuth in degrees ("day"/"dusk"), sun_energy, fog (density), msaa (bool),
##         quality (name of a RenderQuality level: "low", "medium", "high", "ultra"; default "high").
static func look(parent: Node, preset: String = "studio", options: Dictionary = {}) -> Environment:
	var env := Environment.new()
	var bloom: float = options.get("bloom", 1.0)
	env.tonemap_mode = Environment.TONE_MAPPER_ACES
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	var glow := {"intensity": 0.2, "threshold": 1.0, "first_level": 3, "compat_gain": 6.0}
	match preset:
		"studio":
			var mat := ShaderMaterial.new()
			mat.shader = load(DIR + "shaders/stage_sky_studio.gdshader")
			if _is_compatibility() and not _hdr_look():
				# Its sky light is stored in a 10-bit texture that clips at 1.0: write the sky 4 times darker
				# and let the light of the sky be 4 times stronger (see the sky shader).
				mat.set_shader_parameter("radiance_scale", 4.0)
				env.background_energy_multiplier = 4.0
			else:
				mat.set_shader_parameter("radiance_scale", 1.0)
				mat.set_shader_parameter("encode_srgb", _is_compatibility())
			env.sky = Sky.new()
			env.sky.sky_material = mat
			# The lights of the "room" are hidden behind a plain colour: a BG_SKY background could not be
			# dimmed without dimming the light of the sky with it.
			env.background_mode = Environment.BG_COLOR
			env.background_color = options.get("background", Color(0.03, 0.033, 0.04)) / env.background_energy_multiplier
			env.tonemap_exposure = options.get("exposure", 1.1)
			env.ambient_light_energy = options.get("ambient", 1.0)
		"day", "dusk":
			var dusk := preset == "dusk"
			sun(parent, options.get("sun_elevation", 6.0 if dusk else 18.0), options.get("sun_azimuth", -70.0), options.get("sun_energy", 1.7))
			var noise := FastNoiseLite.new()
			noise.fractal_type = FastNoiseLite.FRACTAL_FBM
			noise.fractal_octaves = 5
			noise.frequency = 0.004
			var clouds := NoiseTexture2D.new()
			clouds.noise = noise
			clouds.seamless = true
			clouds.width = 1024
			clouds.height = 1024
			var mat := ShaderMaterial.new()
			mat.shader = load(DIR + "shaders/stage_sky_day.gdshader")
			mat.set_shader_parameter("clouds", clouds)
			mat.set_shader_parameter("encode_srgb", _is_compatibility())
			mat.set_shader_parameter("view_gain", 1.0 / COMPAT_DAY_EXPOSURE if _is_compatibility() else 1.0)
			if dusk:
				mat.set_shader_parameter("horizon", Color(1.0, 0.55, 0.3))
				mat.set_shader_parameter("zenith", Color(0.15, 0.2, 0.5))
			env.sky = Sky.new()
			env.sky.sky_material = mat
			env.background_mode = Environment.BG_SKY
			env.tonemap_exposure = options.get("exposure", 0.9) * (COMPAT_DAY_EXPOSURE if _is_compatibility() else 1.0) # Compatibility lights the sun-lit ground brighter
			env.ambient_light_energy = options.get("ambient", 0.18)
			env.fog_enabled = true
			env.fog_density = options.get("fog", 0.0008)
			env.fog_aerial_perspective = 0.55
			env.fog_sky_affect = 0.0 # the default (1.0) paints the whole sky in the fog colour
			env.ssr_enabled = _has_screen_space_effects()
			glow = {"intensity": 0.25, "threshold": 1.5, "first_level": 3, "compat_gain": 1.0}
		"space":
			env.background_mode = Environment.BG_COLOR
			env.background_color = options.get("background", Color(0.0006, 0.0009, 0.004))
			env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
			env.ambient_light_color = Color(0.45, 0.55, 0.85)
			env.ambient_light_energy = options.get("ambient", 1.1)
			env.tonemap_exposure = options.get("exposure", 1.0)
			glow = {"intensity": 0.45, "threshold": 0.7, "first_level": 2, "compat_gain": 2.5}
		_:
			push_error("Stage.look: unknown preset '%s' (studio, day, dusk, space)" % preset)
	if bloom > 0.0:
		env.glow_enabled = true
		env.glow_blend_mode = Environment.GLOW_BLEND_MODE_SCREEN
		# Compatibility glow is weaker for faint glowing points than Forward+, so "space" gets more gain there.
		env.glow_intensity = glow.intensity * bloom * (glow.compat_gain if _needs_glow_help() else 1.0)
		env.glow_hdr_threshold = glow.threshold * (0.6 if _needs_glow_help() else 1.0)
		env.glow_bloom = 0.0
		for i in 7:
			env.set_glow_level(i, 1.0 if i >= glow.first_level else 0.3)
	var we := WorldEnvironment.new()
	we.name = "StageEnvironment"
	we.environment = env
	parent.add_child(we)
	_apply_quality(parent, options)
	return env


## Sets the 3D anti-aliasing of the window, and the RenderQuality level if that module is in the build.
static func _apply_quality(parent: Node, options: Dictionary) -> void:
	var viewport: Viewport = parent if parent is Viewport else (parent.get_viewport() if parent.is_inside_tree() else null)
	if viewport != null and options.get("msaa", true):
		viewport.msaa_3d = Viewport.MSAA_4X
	if viewport != null and _is_compatibility():
		viewport.use_hdr_2d = true # a 16-bit float target: without it glow only sees values up to 4 in 10 bits
	if Engine.has_singleton("RenderQuality"):
		var levels := {"low": 1, "medium": 2, "high": 3, "ultra": 4}
		Engine.get_singleton("RenderQuality").call("set_level", levels.get(options.get("quality", "high"), 3))


## Without the project setting rendering/gl_compatibility/hdr_look, the glow of the Compatibility renderer hugs
## the object and its sky light clips at 1.0: Stage works around both. With the setting it needs no help.
static func _needs_glow_help() -> bool:
	return _is_compatibility() and not _hdr_look()


## True if the project turned on rendering/gl_compatibility/hdr_look (seven glow levels, floating point sky light).
static func _hdr_look() -> bool:
	return bool(ProjectSettings.get_setting("rendering/gl_compatibility/hdr_look", false))


## The value x that the Compatibility renderer turns into the linear light `linear` (it converts sRGB with the
## polynomial x * (x * (x * 0.305306011 + 0.682171111) + 0.012522878), which is also defined above 1).
static func _compat_srgb_value(linear: float) -> float:
	var low := 0.0
	var high := 1.0
	while high * (high * (high * 0.305306011 + 0.682171111) + 0.012522878) < linear:
		high *= 2.0
	for i in 30:
		var mid := (low + high) * 0.5
		if mid * (mid * (mid * 0.305306011 + 0.682171111) + 0.012522878) < linear:
			low = mid
		else:
			high = mid
	return (low + high) * 0.5


const COMPAT_DAY_EXPOSURE := 0.94 # Compatibility lights the sun-lit ground brighter than Forward+; the sky shader makes up for it
const POINT_CELL := 0.35 # metres: size of the cells in which the points are counted
const POINT_OVERLAP := 0.1 # points on one pixel per point in a cell
const POINT_SPARSE := 4.0 # sparse regions (outer stars) hardly overlap: this many of them are ignored


static func _is_compatibility() -> bool:
	return RenderingServer.get_current_rendering_method() == "gl_compatibility"


static func _has_screen_space_effects() -> bool:
	return RenderingServer.get_current_rendering_method() == "forward_plus"


## Directional light for a given sun height and compass direction (degrees; azimuth 0 shines from +z).
static func sun(parent: Node, elevation: float = 30.0, azimuth: float = 0.0, energy: float = 1.7, shadows: bool = true) -> DirectionalLight3D:
	var light := DirectionalLight3D.new()
	light.name = "Sun"
	light.light_energy = energy
	light.light_color = Color(1.0, 0.95, 0.85)
	light.shadow_enabled = shadows
	light.directional_shadow_max_distance = 900.0
	var up := deg_to_rad(elevation)
	var toward_sun := Vector3(cos(up) * sin(deg_to_rad(azimuth)), sin(up), cos(up) * cos(deg_to_rad(azimuth)))
	light.transform = Transform3D(Basis.looking_at(-toward_sun, Vector3.UP), toward_sun * 300.0)
	parent.add_child(light)
	return light


## Point light (omni).
static func point_light(parent: Node, position: Vector3, color: Color = Color.WHITE, energy: float = 5.0, light_range: float = 40.0) -> OmniLight3D:
	var light := OmniLight3D.new()
	light.light_color = color
	light.light_energy = energy
	light.omni_range = light_range
	light.position = position
	parent.add_child(light)
	return light


## Spot light at `from` aimed at `target`.
static func spot(parent: Node, from: Vector3, target: Vector3, energy: float = 90.0, angle: float = 32.0) -> SpotLight3D:
	var light := SpotLight3D.new()
	light.light_energy = energy
	light.spot_angle = angle
	light.spot_range = from.distance_to(target) * 4.0
	light.shadow_enabled = true
	light.transform = Transform3D(Basis.looking_at(target - from, Vector3.UP), from)
	parent.add_child(light)
	return light


static func camera(parent: Node, position: Vector3, target: Vector3, fov: float = 50.0) -> Camera3D:
	var cam := Camera3D.new()
	cam.fov = fov
	cam.far = 5000.0
	cam.transform = Transform3D(Basis.looking_at(target - position, Vector3.UP), position)
	parent.add_child(cam)
	return cam


## Moves `cam` on a circle around `target` (call from _process with a growing `angle` in radians).
static func orbit(cam: Camera3D, target: Vector3, radius: float, height: float, angle: float) -> void:
	var position := target + Vector3(sin(angle) * radius, height, cos(angle) * radius)
	cam.transform = Transform3D(Basis.looking_at(target - position, Vector3.UP), position)


## Round floor (a flat disc) that receives shadows and reflects the sky a little.
static func ground(parent: Node, radius: float = 40.0, color: Color = Color(0.06, 0.065, 0.075), roughness: float = 0.6, metallic: float = 0.0, fade: Vector2 = Vector2(7.0, 26.0)) -> MeshInstance3D:
	var disc := CylinderMesh.new()
	disc.top_radius = radius
	disc.bottom_radius = radius
	disc.height = 0.02
	disc.radial_segments = 96
	var mat := ShaderMaterial.new()
	mat.shader = load(DIR + "shaders/stage_ground.gdshader")
	mat.set_shader_parameter("albedo", color)
	mat.set_shader_parameter("roughness", roughness)
	mat.set_shader_parameter("metallic", metallic)
	mat.set_shader_parameter("fade_start", fade.x)
	mat.set_shader_parameter("fade_end", fade.y)
	var node := add(parent, disc, mat, Vector3(0, -0.01, 0))
	node.name = "Ground"
	return node


## Materials by name: "gold", "silver", "copper", "plastic" (color), "matte" (color), "clearcoat" (color,
## car paint), "glass" (tint, thickness, ior, roughness), "emissive" (color, energy).
static func material(kind: String, options: Dictionary = {}) -> Material:
	var color: Color = options.get("color", Color.WHITE)
	if kind == "glass":
		var glass := ShaderMaterial.new()
		glass.shader = load(DIR + "shaders/stage_glass.gdshader")
		glass.set_shader_parameter("tint", options.get("tint", Color(0.7, 0.9, 1.0)))
		glass.set_shader_parameter("thickness", options.get("thickness", 1.2))
		glass.set_shader_parameter("ior", options.get("ior", 1.5))
		glass.set_shader_parameter("glass_roughness", options.get("roughness", 0.04))
		return glass
	var mat := StandardMaterial3D.new()
	match kind:
		"gold", "silver", "copper":
			mat.albedo_color = {"gold": Color(1.0, 0.78, 0.4), "silver": Color(0.95, 0.95, 0.97), "copper": Color(0.95, 0.55, 0.4)}[kind]
			mat.metallic = 1.0
			mat.roughness = options.get("roughness", 0.18)
		"plastic":
			mat.albedo_color = color
			mat.roughness = options.get("roughness", 0.35)
		"matte":
			mat.albedo_color = color
			mat.roughness = 0.9
		"clearcoat":
			mat.albedo_color = color
			mat.metallic = 0.25
			mat.roughness = 0.6
			mat.clearcoat_enabled = true
			mat.clearcoat = 1.0
			mat.clearcoat_roughness = 0.03
		"emissive":
			mat.albedo_color = color
			mat.emission_enabled = true
			var energy: float = options.get("energy", 2.0)
			if _is_compatibility() and _hdr_look():
				# Compatibility reads the emission colour as sRGB after the energy is applied, so an energy above 1 would grow
				# much faster than in Forward+ and shift the hue. Hand it the sRGB value of the linear light instead.
				var lin := color.srgb_to_linear()
				mat.emission = Color(_compat_srgb_value(lin.r * energy), _compat_srgb_value(lin.g * energy), _compat_srgb_value(lin.b * energy))
				mat.emission_energy_multiplier = 1.0
			else:
				mat.emission = color
				mat.emission_energy_multiplier = energy
		_:
			push_error("Stage.material: unknown kind '%s'" % kind)
	return mat


## Meshes by name: "sphere" (radius), "box" (size: Vector3), "torus_knot" (radius, tube, p, q), "icosphere"
## (radius, detail, smooth), "lathe" (profile: PackedVector2Array of radius/height, segments).
static func mesh(kind: String, options: Dictionary = {}) -> Mesh:
	match kind:
		"sphere":
			var s := SphereMesh.new()
			var r: float = options.get("radius", 1.0)
			s.radius = r
			s.height = r * 2.0
			s.radial_segments = 96
			s.rings = 48
			return s
		"box":
			var b := BoxMesh.new()
			b.size = options.get("size", Vector3.ONE)
			return b
		"torus_knot":
			return Geometry.torus_knot(options.get("radius", 1.0), options.get("tube", 0.3), 256, 48, options.get("p", 2), options.get("q", 3))
		"icosphere":
			return Geometry.icosphere(options.get("radius", 1.0), options.get("detail", 1), options.get("smooth", false))
		"lathe":
			return Geometry.lathe(options.get("profile", PackedVector2Array([Vector2(0.5, 0.0), Vector2(0.5, 1.0)])), options.get("segments", 48))
	push_error("Stage.mesh: unknown kind '%s'" % kind)
	return null


static func add(parent: Node, shape: Mesh, surface: Material, position: Vector3 = Vector3.ZERO) -> MeshInstance3D:
	var node := MeshInstance3D.new()
	node.mesh = shape
	node.material_override = surface
	node.position = position
	parent.add_child(node)
	return node


## Many copies of one mesh in a single draw call. `placer` is called for every instance as
## placer.call(index, rng) and returns a Dictionary with any of: position (Vector3), rotation (Euler angles),
## scale (float or Vector3), color (Color; the material then needs vertex_color_use_as_albedo, which this
## function sets on StandardMaterial3D).
static func scatter(parent: Node, shape: Mesh, surface: Material, count: int, placer: Callable, seed_value: int = 1) -> MultiMeshInstance3D:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	var multi := MultiMesh.new()
	multi.transform_format = MultiMesh.TRANSFORM_3D
	multi.use_colors = true
	multi.mesh = shape
	multi.instance_count = count
	# Compatibility reads the colour of an instance as sRGB where Forward+ reads it as linear light.
	var encode_colors := _is_compatibility() and _hdr_look()
	for i in count:
		var spec: Dictionary = placer.call(i, rng)
		var size: Variant = spec.get("scale", 1.0)
		var basis := Basis.from_euler(spec.get("rotation", Vector3.ZERO)).scaled(size if size is Vector3 else Vector3.ONE * float(size))
		multi.set_instance_transform(i, Transform3D(basis, spec.get("position", Vector3.ZERO)))
		var instance_color: Color = spec.get("color", Color.WHITE)
		if encode_colors:
			instance_color = instance_color.linear_to_srgb()
		multi.set_instance_color(i, instance_color)
	if surface is StandardMaterial3D:
		(surface as StandardMaterial3D).vertex_color_use_as_albedo = true
	var node := MultiMeshInstance3D.new()
	node.multimesh = multi
	node.material_override = surface
	parent.add_child(node)
	return node


## Additive glowing points (stars, dust, sparks, galaxies), drawn by the GPU. `colors` are sRGB, `sizes` in pixels
## at 720p. options: spin (rotation speed around Y, 0 = still), brightness, alpha. Needs bloom ("space" look) to glow.
static func points(parent: Node, positions: PackedVector3Array, colors: PackedColorArray, sizes: PackedFloat32Array, options: Dictionary = {}) -> MeshInstance3D:
	var linear := PackedColorArray()
	linear.resize(colors.size())
	var uvs := PackedVector2Array()
	uvs.resize(positions.size())
	var bounds := AABB(positions[0], Vector3.ZERO)
	var exact_srgb := _is_compatibility() and _hdr_look()
	var cells := {}
	for i in positions.size():
		linear[i] = colors[i].srgb_to_linear()
		uvs[i] = Vector2(sizes[i], 0.0)
		bounds = bounds.expand(positions[i])
		if exact_srgb:
			var cell := Vector3i((positions[i] / POINT_CELL).floor())
			cells[cell] = cells.get(cell, 0) + 1
	if exact_srgb:
		# Compatibility adds the sRGB values of overlapping points: tell the shader how many points share a spot.
		for i in positions.size():
			uvs[i].y = maxf(1.0, float(cells[Vector3i((positions[i] / POINT_CELL).floor())]) * POINT_OVERLAP - POINT_SPARSE)
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = positions
	arrays[Mesh.ARRAY_COLOR] = linear
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	var points_mesh := ArrayMesh.new()
	points_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_POINTS, arrays)
	points_mesh.custom_aabb = bounds.grow(2.0)
	var mat := ShaderMaterial.new()
	mat.shader = load(DIR + "shaders/stage_points.gdshader")
	mat.set_shader_parameter("spin", options.get("spin", 0.0))
	mat.set_shader_parameter("brightness", options.get("brightness", 0.75) * (1.8 if _needs_glow_help() else 1.0))
	mat.set_shader_parameter("alpha", options.get("alpha", 0.5))
	mat.set_shader_parameter("exact_srgb", exact_srgb)
	return add(parent, points_mesh, mat)


## Height field mesh. height_fn.call(x, z) returns the height. color_fn (optional) returns the vertex colour (sRGB),
## called as color_fn.call(height) or color_fn.call(height, slope) (slope 0 flat to 1 vertical); without it
## the ground gets natural colours: wet sand, grass that darkens with height, forest, rock on steep parts, snow.
static func terrain(parent: Node, size: float, segments: int, height_fn: Callable, color_fn: Callable = Callable()) -> MeshInstance3D:
	var step := size / segments
	var noise := FastNoiseLite.new()
	noise.frequency = 0.05
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for z in segments + 1:
		for x in segments + 1:
			var wx := (x - segments * 0.5) * step
			var wz := (z - segments * 0.5) * step
			var h: float = height_fn.call(wx, wz)
			var dx: float = (height_fn.call(wx + step, wz) as float) - (height_fn.call(wx - step, wz) as float)
			var dz: float = (height_fn.call(wx, wz + step) as float) - (height_fn.call(wx, wz - step) as float)
			var slope := clampf(sqrt(dx * dx + dz * dz) / (2.0 * step) * 0.5, 0.0, 1.0)
			if not color_fn.is_valid():
				# The default colours are computed per pixel by the material, from height, slope and noise.
				st.set_uv(Vector2(h, slope))
				st.set_uv2(Vector2(noise.get_noise_2d(wx, wz), 0.0))
			else:
				st.set_color(color_fn.call(h, slope) if color_fn.get_argument_count() >= 2 else color_fn.call(h))
			st.add_vertex(Vector3(wx, h, wz))
	for z in segments:
		for x in segments:
			var i := z * (segments + 1) + x
			st.add_index(i)
			st.add_index(i + 1)
			st.add_index(i + segments + 1)
			st.add_index(i + 1)
			st.add_index(i + segments + 2)
			st.add_index(i + segments + 1)
	st.generate_normals()
	if not color_fn.is_valid():
		var terrain_mat := ShaderMaterial.new()
		terrain_mat.shader = load(DIR + "shaders/stage_terrain.gdshader")
		return add(parent, st.commit(), terrain_mat)
	var mat := StandardMaterial3D.new()
	mat.vertex_color_use_as_albedo = true
	mat.vertex_color_is_srgb = true
	mat.roughness = 0.9
	return add(parent, st.commit(), mat)


## Large water plane at `level` (y). options: color, size (metres), wave_size (metres per normal-map repeat), strength.
static func water(parent: Node, options: Dictionary = {}) -> MeshInstance3D:
	var noise := FastNoiseLite.new()
	noise.frequency = 0.02
	var normals := NoiseTexture2D.new()
	normals.noise = noise
	normals.seamless = true
	normals.as_normal_map = true
	normals.bump_strength = options.get("bump", 14.0)
	normals.width = 512
	normals.height = 512
	var mat := ShaderMaterial.new()
	mat.shader = load(DIR + "shaders/stage_water.gdshader")
	mat.set_shader_parameter("normal_map", normals)
	mat.set_shader_parameter("water_color", options.get("color", Color(0.0, 0.2, 0.36)))
	mat.set_shader_parameter("wave_size", options.get("wave_size", 50.0))
	mat.set_shader_parameter("strength", options.get("strength", 1.0))
	var plane := PlaneMesh.new()
	var extent: float = options.get("size", 4000.0)
	plane.size = Vector2(extent, extent)
	return add(parent, plane, mat, Vector3(0, options.get("level", 0.0), 0))
