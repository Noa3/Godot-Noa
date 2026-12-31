@tool
class_name Meadow
extends Node3D
## A whole stylised meadow from code: rolling ground with a dirt path, grass that follows the camera and parts around
## a walker, flowers, trees made of leaf-card crowns, rocks, far hills, a painted sky, haze, drifting petals and a fake
## sun/shade ramp with tree and cloud shadows. No textures, no imported assets; GDScript and shaders only.
##
##   var meadow := Meadow.new()
##   meadow.quality = Meadow.Quality.MEDIUM      # AUTO picks by renderer and device
##   add_child(meadow)                           # builds itself; the camera is found in the viewport
##
## Works in Forward+, Mobile and Compatibility. Existing projects are not affected: nothing happens until a
## Meadow node is added.
##
## The look is derived from the technique of the "anime-meadow" demo by andrewtdiz (MIT, https://github.com/andrewtdiz/anime-meadow):
## camera-following wrapped grass patches, leaf-spray tree crowns lit by their mass, a painted sun/shade ramp,
## distance haze. All code here is written new for GodotN; see LICENSE.md in this folder for the notice.

enum Quality { AUTO, LOW, MEDIUM, HIGH }
enum Mood { DAY, GOLDEN_HOUR }

const DIR := "res://addons/meadow_kit/"

signal built

@export var quality: Quality = Quality.AUTO
@export var mood: Mood = Mood.DAY
@export var seed_value := 7
## Radius in metres in which trees and rocks are placed.
@export var extent := 150.0
@export_range(0.0, 3.0, 0.05) var wind_strength := 0.9
@export var wind_direction := Vector2(1.0, 0.3)
## Sun height above the horizon in degrees and its compass direction.
@export_range(5.0, 80.0) var sun_elevation := 44.0
@export_range(-180.0, 180.0) var sun_azimuth := -32.0
@export var grass := true
@export var flowers := true
@export var trees := true
@export var rocks := true
@export var hills := true
@export var petals := true
## Sun shafts, warm glow and richer colour as a post-process pass (module post_process, Forward+ and Mobile only; off in LOW).
@export var veil := true
## Adds a DirectionalLight3D with the same direction (for your own objects) and a WorldEnvironment with the sky.
@export var add_light_and_environment := true
## Grass parts around this node (for example the player).
@export var walker: Node3D

var effective_quality: int = Quality.HIGH
var environment: Environment
var sun: DirectionalLight3D

var _materials: Array[ShaderMaterial] = []
var _focus_materials: Array[ShaderMaterial] = []
var _grass_mats: Array[ShaderMaterial] = []
var _sky_mat: ShaderMaterial
var _veil_mat: ShaderMaterial
var _compat_grade := false # Compatibility: the warm part of the veil is added by the materials
const COMPAT_GRADE := 0.4 # strength of that warm light (the veil pass uses shafts 0.35 * 0.5)
var _rng := RandomNumberGenerator.new()
var _tree_spots: Array[Vector3] = [] # x, z, crown radius
var _tree_crown: Array[float] = [] # height of the underside of the crown
var _rock_spots: Array[Vector3] = []
var _mask_texture: ImageTexture
var _built := false
var _time := 0.0

const MOODS := {
	Mood.DAY: {
		"sun_tint": Color(1.0, 0.9, 0.62), "shade": Color(0.32, 0.5, 0.74), "haze": Color(0.72, 0.84, 0.95),
		"haze_sun": Color(1.0, 0.88, 0.62), "zenith": Color(0.16, 0.42, 0.88), "haze_density": 0.0042, "exposure": 1.0,
	},
	Mood.GOLDEN_HOUR: {
		"sun_tint": Color(1.0, 0.72, 0.42), "shade": Color(0.40, 0.45, 0.68), "haze": Color(0.95, 0.74, 0.58),
		"haze_sun": Color(1.0, 0.7, 0.4), "zenith": Color(0.28, 0.38, 0.72), "haze_density": 0.0055, "exposure": 1.0,
	},
}


## Height of the ground at a world position (x, z). The same formula runs in the shaders.
static func height_at(x: float, z: float) -> float:
	var h := 2.4 * sin(x * 0.031) * cos(z * 0.027) + 1.1 * sin(x * 0.072 + z * 0.05) + 0.35 * sin(z * 0.23 - x * 0.17) + 0.15 * sin(x * 0.5 + z * 0.4)
	return h * smoothstep(0.0, 40.0, Vector2(x, z).length() + 8.0)


## 1 on the dirt path, 0 in the grass.
static func path_mask(x: float, z: float) -> float:
	var c := z - 7.0 * sin(x * 0.022) - 6.0
	return 1.0 - smoothstep(1.3, 2.4, absf(c))


static func quality_for_this_device() -> Quality:
	var method := String(RenderingServer.get_current_rendering_method())
	if OS.has_feature("mobile"):
		return Quality.LOW
	if method == "gl_compatibility":
		return Quality.MEDIUM
	if method == "mobile":
		return Quality.MEDIUM
	return Quality.HIGH


func _ready() -> void:
	if not _built:
		rebuild()


## Builds (or builds again after a setting changed) all parts.
func rebuild() -> void:
	for c in get_children():
		remove_child(c)
		c.queue_free()
	_compat_grade = false
	_materials.clear()
	_focus_materials.clear()
	_grass_mats.clear()
	_tree_spots.clear()
	_tree_crown.clear()
	_rock_spots.clear()
	_rng.seed = seed_value
	effective_quality = quality_for_this_device() if quality == Quality.AUTO else quality
	var q := _settings(effective_quality)
	if add_light_and_environment:
		_make_environment(q)
	_make_ground()
	if hills:
		_make_hills(q)
	if trees:
		_make_trees(q)
	if rocks:
		_make_rocks(q)
	if trees and q["shafts"] > 0:
		_make_shafts(q)
	_bake_mask(q)
	if grass:
		_make_grass(q)
	if flowers and q["flowers"] > 0:
		_make_flowers(q)
	if petals and q["petals"] > 0:
		_make_petals(q)
	_apply_style()
	if _compat_grade:
		for m in _materials:
			m.set_shader_parameter("u_grade", COMPAT_GRADE)
	_built = true
	built.emit()


static func _settings(level: int) -> Dictionary:
	match level:
		Quality.LOW:
			return {"grass": 2600, "close": 1300, "blades": 4, "grass_span": 36.0, "far": 0, "flowers": 0, "trees": 6, "variants": 2, "cards": 46, "masses": 6,
				"petals": 0, "shafts": 0, "veil": false, "mask": 96, "hill_rings": 2, "shadows": false, "cloud_shadow": 0.0, "msaa": 0, "glow": false}
		Quality.MEDIUM:
			return {"grass": 6500, "close": 3600, "blades": 5, "grass_span": 50.0, "far": 2800, "flowers": 700, "trees": 14, "variants": 3, "cards": 80, "masses": 9,
				"petals": 120, "shafts": 3, "veil": true, "mask": 160, "hill_rings": 3, "shadows": true, "cloud_shadow": 0.45, "msaa": 2, "glow": true}
		_:
			return {"grass": 11000, "close": 7000, "blades": 7, "grass_span": 64.0, "far": 9000, "flowers": 2400, "trees": 26, "variants": 4, "cards": 150, "masses": 12,
				"petals": 320, "shafts": 5, "veil": true, "mask": 256, "hill_rings": 3, "shadows": true, "cloud_shadow": 0.5, "msaa": 3, "glow": true}


func _shader_material(shader_name: String, follows_camera := false) -> ShaderMaterial:
	var m := ShaderMaterial.new()
	m.shader = load(DIR + "shaders/" + shader_name + ".gdshader")
	_materials.append(m)
	if follows_camera:
		_focus_materials.append(m)
	return m


func _instance(mesh: Mesh, mat: Material, name_: String) -> MeshInstance3D:
	var mi := MeshInstance3D.new()
	mi.name = name_
	mi.mesh = mesh
	mi.material_override = mat
	mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	mi.custom_aabb = AABB(Vector3(-2000, -100, -2000), Vector3(4000, 400, 4000))
	add_child(mi)
	return mi


# ------------------------------------------------------------------ light, sky, environment

func _make_environment(q: Dictionary) -> void:
	var mood_set: Dictionary = MOODS[mood]
	_sky_mat = ShaderMaterial.new()
	_sky_mat.shader = load(DIR + "shaders/meadow_sky.gdshader")
	var sky := Sky.new()
	sky.sky_material = _sky_mat
	sky.radiance_size = Sky.RADIANCE_SIZE_32
	sky.process_mode = Sky.PROCESS_MODE_INCREMENTAL
	environment = Environment.new()
	environment.background_mode = Environment.BG_SKY
	environment.sky = sky
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	environment.ambient_light_energy = 0.8
	environment.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	environment.tonemap_exposure = mood_set["exposure"]
	environment.glow_enabled = q["glow"]
	environment.glow_intensity = 0.5
	environment.glow_bloom = 0.04
	environment.glow_hdr_threshold = 1.0
	var we := WorldEnvironment.new()
	we.name = "Environment"
	we.environment = environment
	add_child(we)
	sun = DirectionalLight3D.new()
	sun.name = "Sun"
	sun.shadow_enabled = q["shadows"]
	sun.directional_shadow_max_distance = 80.0
	add_child(sun)
	if veil and q["veil"] and ClassDB.class_exists("PostProcessVolume3D") and String(RenderingServer.get_current_rendering_method()) != "gl_compatibility":
		_veil_mat = ShaderMaterial.new()
		_veil_mat.shader = load(DIR + "shaders/meadow_veil.gdshader")
		var effect: Object = ClassDB.instantiate("PostProcessShaderEffect")
		effect.set("material", _veil_mat)
		effect.set("intensity", 1.0)
		var profile: Object = ClassDB.instantiate("PostProcessProfile")
		profile.set("overrides", [effect])
		var volume: Node = ClassDB.instantiate("PostProcessVolume3D")
		volume.name = "Veil"
		volume.set("profile", profile)
		volume.set("global", true)
		add_child(volume)
	elif veil and q["veil"] and String(RenderingServer.get_current_rendering_method()) == "gl_compatibility":
		# no post processing in Compatibility: the materials add the warm part of the veil themselves (meadow_grade)
		_compat_grade = true
	var vp := get_viewport()
	if vp != null and q["msaa"] > 0:
		vp.msaa_3d = q["msaa"]


## Where the trees stand: x, z and the crown radius, in world metres.
func tree_spots() -> Array[Vector3]:
	return _tree_spots.duplicate()


func sun_direction() -> Vector3:
	var el := deg_to_rad(sun_elevation)
	var az := deg_to_rad(sun_azimuth)
	return Vector3(sin(az) * cos(el), sin(el), cos(az) * cos(el)).normalized()


func _apply_style() -> void:
	var mood_set: Dictionary = MOODS[mood]
	var dir := sun_direction()
	var wind := wind_direction.normalized() * wind_strength
	var q := _settings(effective_quality)
	for m in _materials:
		m.set_shader_parameter("u_sun_dir", dir)
		m.set_shader_parameter("u_sun_tint", mood_set["sun_tint"])
		m.set_shader_parameter("u_shade", mood_set["shade"])
		m.set_shader_parameter("u_haze_color", mood_set["haze"])
		m.set_shader_parameter("u_haze_sun", mood_set["haze_sun"])
		m.set_shader_parameter("u_haze_density", mood_set["haze_density"])
		m.set_shader_parameter("u_wind", wind)
		m.set_shader_parameter("u_cloud_shadow", q["cloud_shadow"])
		if _mask_texture != null:
			m.set_shader_parameter("u_mask", _mask_texture)
			m.set_shader_parameter("u_mask_rect", _mask_rect())
	if _sky_mat != null:
		_sky_mat.set_shader_parameter("u_sun_dir", dir)
		_sky_mat.set_shader_parameter("u_wind", wind)
		_sky_mat.set_shader_parameter("u_horizon", mood_set["haze"])
		_sky_mat.set_shader_parameter("u_zenith", mood_set["zenith"])
		_sky_mat.set_shader_parameter("u_sun_color", mood_set["haze_sun"])
		_sky_mat.set_shader_parameter("u_encode_srgb", String(RenderingServer.get_current_rendering_method()) == "gl_compatibility")
	if sun != null:
		sun.light_color = mood_set["sun_tint"]
		sun.basis = Basis.looking_at(-dir, Vector3.UP)


func _mask_rect() -> Vector4:
	var r := extent * 1.25
	return Vector4(-r, -r, 2.0 * r, 2.0 * r)


# ------------------------------------------------------------------ per frame

func _process(delta: float) -> void:
	if not _built:
		return
	_time += delta
	var cam := get_viewport().get_camera_3d() if get_viewport() != null else null
	var focus := cam.global_position if cam != null else Vector3.ZERO
	var walker_pos := Vector4(0.0, -1000.0, 0.0, 1.2)
	if walker != null and is_instance_valid(walker):
		var wp := walker.global_position
		walker_pos = Vector4(wp.x, wp.y, wp.z, 1.3)
	for m in _materials:
		m.set_shader_parameter("u_time", _time)
	for m in _focus_materials:
		m.set_shader_parameter("u_focus", focus)
	for m in _grass_mats:
		m.set_shader_parameter("u_walker", walker_pos)
	if (_veil_mat != null or _compat_grade) and cam != null:
		var dir := sun_direction()
		var far_point := cam.global_position + dir * 1000.0
		var behind := cam.is_position_behind(far_point)
		var size := get_viewport().get_visible_rect().size
		var uv := cam.unproject_position(far_point) / size
		if _veil_mat != null:
			_veil_mat.set_shader_parameter("sun_uv", uv)
			_veil_mat.set_shader_parameter("sun_front", 0.0 if behind else 1.0)
			_veil_mat.set_shader_parameter("sun_dir", dir)
		if _compat_grade:
			for m in _materials:
				m.set_shader_parameter("u_sun_uv", uv)
				m.set_shader_parameter("u_sun_front", 0.0 if behind else 1.0)


# ------------------------------------------------------------------ ground and hills

func _make_ground() -> void:
	var radii: Array[float] = [0.0]
	var r := 0.7
	while r < 950.0:
		radii.append(r)
		r *= 1.085
	var segs := 72
	var verts := PackedVector3Array()
	var idx := PackedInt32Array()
	for ri in radii.size():
		for s in segs:
			var a := TAU * float(s) / float(segs)
			verts.append(Vector3(cos(a) * radii[ri], 0.0, sin(a) * radii[ri]))
	for ri in range(radii.size() - 1):
		for s in segs:
			var s2 := (s + 1) % segs
			var a0 := ri * segs + s
			var a1 := ri * segs + s2
			var b0 := (ri + 1) * segs + s
			var b1 := (ri + 1) * segs + s2
			idx.append_array([a0, b0, a1, a1, b0, b1])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_INDEX] = idx
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	_instance(mesh, _shader_material("meadow_ground", true), "Ground")


func _make_hills(q: Dictionary) -> void:
	var cols := 220
	var verts := PackedVector3Array()
	var idx := PackedInt32Array()
	for c in cols + 1:
		var a := TAU * float(c) / float(cols)
		verts.append(Vector3(a, 0.0, 1.0)) # x = angle, y = bottom/top, z = radius (set per ring below)
		verts.append(Vector3(a, 1.0, 1.0))
	for c in cols:
		var i := c * 2
		idx.append_array([i, i + 1, i + 2, i + 2, i + 1, i + 3])
	for ring in q["hill_rings"]:
		var v2 := verts.duplicate()
		var radius: float = 330.0 + 120.0 * ring
		for i in v2.size():
			v2[i] = Vector3(v2[i].x, v2[i].y, radius)
		var arrays := []
		arrays.resize(Mesh.ARRAY_MAX)
		arrays[Mesh.ARRAY_VERTEX] = v2
		arrays[Mesh.ARRAY_INDEX] = idx
		var mesh := ArrayMesh.new()
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
		var mat := _shader_material("meadow_hills", true)
		mat.set_shader_parameter("u_ring", float(ring) / maxf(1.0, float(q["hill_rings"] - 1)))
		mat.set_shader_parameter("u_height", 60.0 + 25.0 * ring)
		mat.set_shader_parameter("u_seed", float(seed_value) + 3.7 * ring)
		_instance(mesh, mat, "Hills%d" % ring)


# ------------------------------------------------------------------ grass and flowers

static func _tuft_mesh(blades: int, height: float, rng: RandomNumberGenerator, wide := 1.0) -> ArrayMesh:
	var verts := PackedVector3Array()
	var uvs := PackedVector2Array()
	var idx := PackedInt32Array()
	var segs := 3
	for b in blades:
		var ang := rng.randf() * TAU
		var dist := 0.16 * sqrt((float(b) + 0.35) / float(blades)) * (0.6 + 0.8 * rng.randf())
		var h := height * (0.55 + 0.65 * rng.randf())
		var w := 0.026 * wide * (0.8 + 0.5 * rng.randf())
		var lean := 0.16 + 0.22 * rng.randf()
		var face := ang + 1.4 + rng.randf()
		var fx := Vector3(cos(face), 0, sin(face))   # direction the blade leans
		var side := Vector3(-fx.z, 0, fx.x)
		var root := Vector3(cos(ang) * dist, 0, sin(ang) * dist)
		var base := verts.size()
		for s in segs + 1:
			var t := float(s) / float(segs)
			var width := w * (1.0 - t * t * 0.95)
			var p := root + fx * lean * t * t * h + Vector3.UP * h * t
			verts.append(p - side * width)
			verts.append(p + side * width)
			uvs.append(Vector2(0.0, t))
			uvs.append(Vector2(1.0, t))
		for s in segs:
			var i := base + s * 2
			idx.append_array([i, i + 1, i + 2, i + 2, i + 1, i + 3])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_INDEX] = idx
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh


func _scatter_multimesh(mesh: Mesh, count: int, span: float, size_min: float, size_max: float) -> MultiMesh:
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_custom_data = true
	mm.mesh = mesh
	mm.instance_count = count
	var n := int(ceil(sqrt(float(count))))
	var buf := PackedFloat32Array()
	buf.resize(count * 16)
	for i in count:
		var gx := float(i % n)
		var gz := float(i / n)
		var x := ((gx + _rng.randf()) / float(n) - 0.5) * span
		var z := ((gz + _rng.randf()) / float(n) - 0.5) * span
		var o := i * 16
		buf[o + 0] = 1.0
		buf[o + 3] = x
		buf[o + 5] = 1.0
		buf[o + 10] = 1.0
		buf[o + 11] = z
		buf[o + 12] = _rng.randf() * TAU
		buf[o + 13] = lerpf(size_min, size_max, _rng.randf())
		buf[o + 14] = _rng.randf()
		buf[o + 15] = _rng.randf()
	mm.buffer = buf
	return mm


func _multimesh_node(mm: MultiMesh, mat: Material, node_name: String) -> MultiMeshInstance3D:
	var mmi := MultiMeshInstance3D.new()
	mmi.name = node_name
	mmi.multimesh = mm
	mmi.material_override = mat
	mmi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	mmi.custom_aabb = AABB(Vector3(-4000, -200, -4000), Vector3(8000, 800, 8000))
	add_child(mmi)
	return mmi


func _make_grass(q: Dictionary) -> void:
	var near_mat := _shader_material("meadow_grass", true)
	near_mat.set_shader_parameter("u_span", q["grass_span"])
	near_mat.set_shader_parameter("u_blade_height", 0.55)
	near_mat.set_shader_parameter("u_thin", Vector2(0.25, 0.48))
	_grass_mats.append(near_mat)
	var mm := _scatter_multimesh(_tuft_mesh(q["blades"], 0.55, _rng), q["grass"], q["grass_span"], 0.8, 1.3)
	_multimesh_node(mm, near_mat, "GrassNear")
	# dense, wider tufts right around the camera
	var close_mat := _shader_material("meadow_grass", true)
	close_mat.set_shader_parameter("u_span", 20.0)
	close_mat.set_shader_parameter("u_blade_height", 0.55)
	close_mat.set_shader_parameter("u_thin", Vector2(0.1, 0.48)) # full density up to 2 m, none at 9.6 m
	_grass_mats.append(close_mat)
	var mm_close := _scatter_multimesh(_tuft_mesh(int(q["blades"]) + 3, 0.55, _rng, 0.85), q["close"], 20.0, 0.9, 1.4)
	_multimesh_node(mm_close, close_mat, "GrassClose")
	if q["far"] > 0:
		var far_mat := _shader_material("meadow_grass", true)
		var far_span := float(q["grass_span"]) * 3.2
		far_mat.set_shader_parameter("u_span", far_span)
		far_mat.set_shader_parameter("u_blade_height", 0.8)
		far_mat.set_shader_parameter("u_thin", Vector2(0.2, 0.48))
		far_mat.set_shader_parameter("u_inner", Vector2(float(q["grass_span"]) * 0.2, float(q["grass_span"]) * 0.5))
		_grass_mats.append(far_mat)
		var mm2 := _scatter_multimesh(_tuft_mesh(max(3, int(q["blades"]) - 1), 0.8, _rng), q["far"], far_span, 1.5, 2.4)
		_multimesh_node(mm2, far_mat, "GrassFar")


func _flower_mesh() -> ArrayMesh:
	var verts := PackedVector3Array()
	var uvs := PackedVector2Array()
	var cols := PackedColorArray()
	var idx := PackedInt32Array()
	# stem: a thin quad
	var stem := [Vector3(-0.02, 0, 0), Vector3(0.02, 0, 0), Vector3(-0.014, 0.9, 0), Vector3(0.014, 0.9, 0)]
	for v in stem:
		verts.append(v)
		uvs.append(Vector2(0, 0))
		cols.append(Color(0, 0, 0))
	idx.append_array([0, 1, 2, 2, 1, 3])
	# head: two crossed quads at the top of the stem
	for k in 2:
		var base := verts.size()
		var d := Vector3(1, 0, 0) if k == 0 else Vector3(0, 0, 1)
		var half := 0.17
		verts.append(Vector3(0, 0.9, 0) - d * half + Vector3.UP * -half * 0.1)
		verts.append(Vector3(0, 0.9, 0) + d * half + Vector3.UP * -half * 0.1)
		verts.append(Vector3(0, 0.9, 0) - d * half + Vector3.UP * half * 1.9)
		verts.append(Vector3(0, 0.9, 0) + d * half + Vector3.UP * half * 1.9)
		uvs.append_array([Vector2(0, 0), Vector2(1, 0), Vector2(0, 1), Vector2(1, 1)])
		for i in 4:
			cols.append(Color(1, 0, 0))
		idx.append_array([base, base + 1, base + 2, base + 2, base + 1, base + 3])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_COLOR] = cols
	arrays[Mesh.ARRAY_INDEX] = idx
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh


func _make_flowers(q: Dictionary) -> void:
	var span := float(q["grass_span"]) * 0.8
	var mat := _shader_material("meadow_flowers", true)
	mat.set_shader_parameter("u_span", span)
	var mm := _scatter_multimesh(_flower_mesh(), q["flowers"], span, 0.28, 0.5)
	_multimesh_node(mm, mat, "Flowers")


func _make_petals(q: Dictionary) -> void:
	var quad := QuadMesh.new()
	quad.size = Vector2.ONE
	var mat := _shader_material("meadow_petals", true)
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_custom_data = true
	mm.mesh = quad
	var count: int = q["petals"]
	mm.instance_count = count
	var buf := PackedFloat32Array()
	buf.resize(count * 16)
	for i in count:
		var o := i * 16
		buf[o + 0] = 1.0
		buf[o + 3] = _rng.randf_range(-15, 15)
		buf[o + 5] = 1.0
		buf[o + 7] = _rng.randf_range(0, 8)
		buf[o + 10] = 1.0
		buf[o + 11] = _rng.randf_range(-15, 15)
		buf[o + 12] = _rng.randf()
		buf[o + 13] = _rng.randf()
		buf[o + 14] = _rng.randf()
		buf[o + 15] = [0.0, 0.0, 0.5, 1.0][_rng.randi() % 4]
	mm.buffer = buf
	_multimesh_node(mm, mat, "Petals")


# ------------------------------------------------------------------ trees and rocks

class MeshBuilder:
	var pos := PackedVector3Array()
	var nrm := PackedVector3Array()
	var col := PackedColorArray()
	var uv := PackedVector2Array()
	var uv2 := PackedVector2Array()
	var idx := PackedInt32Array()

	func vertex(p: Vector3, n: Vector3, c: Color, t := Vector2.ZERO, t2 := Vector2.ZERO) -> int:
		pos.append(p)
		nrm.append(n)
		col.append(c)
		uv.append(t)
		uv2.append(t2)
		return pos.size() - 1

	func tube(points: Array, radii: Array, sides: int, paint: Color, rng: RandomNumberGenerator) -> void:
		var base := pos.size()
		for i in points.size():
			var dir: Vector3 = (points[min(i + 1, points.size() - 1)] - points[max(i - 1, 0)]).normalized()
			var ref := Vector3.RIGHT if absf(dir.dot(Vector3.RIGHT)) < 0.9 else Vector3.FORWARD
			var a := dir.cross(ref).normalized()
			var b := dir.cross(a).normalized()
			for s in sides + 1:
				var ang := TAU * float(s) / float(sides)
				var n := a * cos(ang) + b * sin(ang)
				var shade := 0.85 + 0.3 * rng.randf() * 0.5 + 0.1 * sin(ang * 3.0 + float(i))
				vertex(points[i] + n * radii[i], n, Color(paint.r * shade, paint.g * shade, paint.b * shade))
		for i in range(points.size() - 1):
			for s in sides:
				var a0 := base + i * (sides + 1) + s
				var a1 := a0 + 1
				var b0 := a0 + sides + 1
				var b1 := b0 + 1
				idx.append_array([a0, a1, b0, b0, a1, b1])

	func to_mesh() -> ArrayMesh:
		var arrays := []
		arrays.resize(Mesh.ARRAY_MAX)
		arrays[Mesh.ARRAY_VERTEX] = pos
		arrays[Mesh.ARRAY_NORMAL] = nrm
		arrays[Mesh.ARRAY_COLOR] = col
		arrays[Mesh.ARRAY_TEX_UV] = uv
		arrays[Mesh.ARRAY_TEX_UV2] = uv2
		arrays[Mesh.ARRAY_INDEX] = idx
		var mesh := ArrayMesh.new()
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
		return mesh


func _tree_variant(cards_per_mass: int, mass_count: int) -> Dictionary:
	var wood := MeshBuilder.new()
	var leaves := MeshBuilder.new()
	var h := _rng.randf_range(4.6, 6.8)
	var bark := Color(0.40, 0.28, 0.20)
	var trunk_pts: Array = []
	var trunk_r: Array = []
	var lean := Vector3(_rng.randf_range(-0.5, 0.5), 0, _rng.randf_range(-0.5, 0.5))
	for i in 7:
		var t := float(i) / 6.0
		trunk_pts.append(Vector3(0, h * t, 0) + lean * t * t * 1.4)
		trunk_r.append(lerpf(0.5, 0.17, t) * (1.0 + (0.6 * pow(1.0 - t, 6.0))))
	wood.tube(trunk_pts, trunk_r, 8, bark, _rng)
	var masses: Array[Vector4] = [] # centre xyz + radius
	var top: Vector3 = trunk_pts[6]
	masses.append(Vector4(top.x, top.y + 1.2, top.z, _rng.randf_range(2.6, 3.2)))
	# a dome of overlapping masses on limbs: wide at the middle, a few higher up in the centre
	for l in mass_count - 1:
		var ang := TAU * (float(l) + _rng.randf() * 0.7) / float(mass_count - 1)
		var level := _rng.randf()
		var from: Vector3 = trunk_pts[_rng.randi_range(3, 5)]
		var reach := lerpf(2.4, 3.4, 1.0 - level * 0.6)
		var out := Vector3(cos(ang), 0.0, sin(ang))
		var end := from + out * reach + Vector3.UP * lerpf(0.4, 1.9, level)
		var mid := from.lerp(end, 0.5) + Vector3.UP * 0.3
		wood.tube([from, mid, end], [0.16, 0.11, 0.06], 5, bark * 0.95, _rng)
		masses.append(Vector4(end.x, end.y + 0.8, end.z, _rng.randf_range(2.0, 2.9)))
	var crown_top := 0.0
	var crown_reach := 0.0
	var crown_bottom := 100.0
	for m in masses:
		var c := Vector3(m.x, m.y, m.z)
		var radius := m.w
		crown_top = maxf(crown_top, c.y + radius)
		crown_bottom = minf(crown_bottom, c.y - radius * 0.5)
		crown_reach = maxf(crown_reach, Vector2(c.x, c.z).length() + radius)
		# a mass is made of clumps: each clump is lit as a little ball of its own, which gives the lumpy
		# light and dark of a painted crown
		var clumps: Array[Vector3] = []
		for k in 9:
			var cd := Vector3(_rng.randfn(), _rng.randfn(), _rng.randfn()).normalized()
			cd.y = lerpf(cd.y, absf(cd.y), 0.6)
			clumps.append(cd.normalized())
		for k in cards_per_mass:
			var cd: Vector3 = clumps[_rng.randi() % clumps.size()]
			var d := (cd + Vector3(_rng.randfn(), _rng.randfn(), _rng.randfn()) * 0.22).normalized()
			var inside := _rng.randf() < 0.18
			var depth := _rng.randf_range(0.2, 0.75) if inside else _rng.randf_range(0.85, 1.0)
			var p := c + d * radius * depth
			var size := radius * _rng.randf_range(0.34, 0.5)
			var roll := _rng.randf() * TAU
			var n := (d * 0.55 + cd * 0.45).normalized() # light comes from the clump and the mass together
			var tint := _rng.randf()
			var paint := Color(0.20, 0.44, 0.11).lerp(Color(0.48, 0.68, 0.16), tint * tint)
			if _rng.randf() < 0.025:
				paint = Color(0.62, 0.6, 0.2)
			paint = Color(paint.r, paint.g, paint.b, depth)
			var base := leaves.pos.size()
			for corner in 4:
				leaves.vertex(p, n, paint, Vector2(float(corner % 2), float(corner / 2)), Vector2(size, roll))
			leaves.idx.append_array([base, base + 1, base + 2, base + 2, base + 1, base + 3])
	var leaf_mesh := leaves.to_mesh()
	leaf_mesh.custom_aabb = AABB(Vector3(-crown_reach - 2.0, -1.0, -crown_reach - 2.0), Vector3(2.0 * crown_reach + 4.0, crown_top + 4.0, 2.0 * crown_reach + 4.0))
	return {"wood": wood.to_mesh(), "leaves": leaf_mesh, "radius": crown_reach, "height": crown_top, "bottom": crown_bottom}


func _make_trees(q: Dictionary) -> void:
	var variants: Array[Dictionary] = []
	for v in q["variants"]:
		variants.append(_tree_variant(q["cards"], q["masses"]))
	var transforms: Array = []
	for v in variants.size():
		transforms.append([])
	var tries := 0
	var placed := 0
	while placed < int(q["trees"]) and tries < 2000:
		tries += 1
		var ang := _rng.randf() * TAU
		var dist := lerpf(12.0, extent, pow(_rng.randf(), 0.7))
		var x := cos(ang) * dist
		var z := sin(ang) * dist
		if path_mask(x, z) > 0.02 or path_mask(x, z + 4.0) > 0.02 or path_mask(x, z - 4.0) > 0.02:
			continue
		var tooclose := false
		for s in _tree_spots:
			if Vector2(s.x - x, s.y - z).length() < (s.z + 4.0) * 0.8:
				tooclose = true
				break
		if tooclose:
			continue
		var vi := placed % variants.size()
		var scale_ := _rng.randf_range(0.95, 1.5)
		var t := Transform3D(Basis(Vector3.UP, _rng.randf() * TAU).scaled(Vector3.ONE * scale_), Vector3(x, height_at(x, z) - 0.1, z))
		transforms[vi].append(t)
		_tree_spots.append(Vector3(x, z, float(variants[vi]["radius"]) * scale_))
		_tree_crown.append(float(variants[vi]["bottom"]) * scale_)
		placed += 1
	var wood_mat := _shader_material("meadow_solid")
	wood_mat.set_shader_parameter("u_stroke", 0.5)
	var leaf_mat := _shader_material("meadow_leaves")
	for vi in variants.size():
		var ts: Array = transforms[vi]
		if ts.is_empty():
			continue
		for part in ["wood", "leaves"]:
			var mm := MultiMesh.new()
			mm.transform_format = MultiMesh.TRANSFORM_3D
			mm.mesh = variants[vi][part]
			mm.instance_count = ts.size()
			for i in ts.size():
				mm.set_instance_transform(i, ts[i])
			var mmi := MultiMeshInstance3D.new()
			mmi.name = "Tree%s%d" % [part.capitalize(), vi]
			mmi.multimesh = mm
			mmi.material_override = wood_mat if part == "wood" else leaf_mat
			mmi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
			add_child(mmi)


func _rock_mesh(seed_: int) -> ArrayMesh:
	# icosphere, pushed around with noise, flat shaded
	var t := (1.0 + sqrt(5.0)) / 2.0
	var base: Array[Vector3] = [Vector3(-1, t, 0), Vector3(1, t, 0), Vector3(-1, -t, 0), Vector3(1, -t, 0), Vector3(0, -1, t), Vector3(0, 1, t),
		Vector3(0, -1, -t), Vector3(0, 1, -t), Vector3(t, 0, -1), Vector3(t, 0, 1), Vector3(-t, 0, -1), Vector3(-t, 0, 1)]
	var faces := [[0, 11, 5], [0, 5, 1], [0, 1, 7], [0, 7, 10], [0, 10, 11], [1, 5, 9], [5, 11, 4], [11, 10, 2], [10, 7, 6], [7, 1, 8],
		[3, 9, 4], [3, 4, 2], [3, 2, 6], [3, 6, 8], [3, 8, 9], [4, 9, 5], [2, 4, 11], [6, 2, 10], [8, 6, 7], [9, 8, 1]]
	var tris: Array = []
	for f in faces:
		tris.append([base[f[0]].normalized(), base[f[1]].normalized(), base[f[2]].normalized()])
	for level in 2:
		var next: Array = []
		for tr in tris:
			var a: Vector3 = tr[0]
			var b: Vector3 = tr[1]
			var c: Vector3 = tr[2]
			var ab := (a + b).normalized()
			var bc := (b + c).normalized()
			var ca := (c + a).normalized()
			next.append_array([[a, ab, ca], [b, bc, ab], [c, ca, bc], [ab, bc, ca]])
		tris = next
	var noise := FastNoiseLite.new()
	noise.seed = seed_
	noise.frequency = 1.3
	var shape := Vector3(_rng.randf_range(1.0, 1.5), _rng.randf_range(0.6, 0.9), _rng.randf_range(0.9, 1.3))
	var mb := MeshBuilder.new()
	var gray := Color(0.52, 0.5, 0.48).lerp(Color(0.5, 0.46, 0.4), _rng.randf())
	for tr in tris:
		var p: Array[Vector3] = []
		for v in tr:
			var d := 1.0 + 0.35 * noise.get_noise_3dv(v * 1.4) + 0.1 * noise.get_noise_3dv(v * 4.0)
			var q: Vector3 = v * d * shape
			q.y = maxf(q.y, -0.35) # flat bottom, so it sits on the ground
			p.append(q)
		var n := (p[1] - p[0]).cross(p[2] - p[0]).normalized()
		var shade := 0.82 + 0.3 * absf(noise.get_noise_3dv((p[0] + p[1] + p[2]) * 2.5))
		var c := Color(gray.r * shade, gray.g * shade, gray.b * shade)
		var base_i := mb.pos.size()
		for k in 3:
			mb.vertex(p[k], n, c)
		mb.idx.append_array([base_i, base_i + 1, base_i + 2])
	return mb.to_mesh()


func _make_rocks(q: Dictionary) -> void:
	var count := 10 if effective_quality == Quality.LOW else (22 if effective_quality == Quality.MEDIUM else 36)
	var meshes: Array[ArrayMesh] = []
	for i in 3:
		meshes.append(_rock_mesh(seed_value * 7 + i))
	var per: Array = [[], [], []]
	var tries := 0
	var placed := 0
	while placed < count and tries < 1500:
		tries += 1
		var ang := _rng.randf() * TAU
		var dist := lerpf(8.0, extent, pow(_rng.randf(), 0.8))
		var x := cos(ang) * dist
		var z := sin(ang) * dist
		var on_path := path_mask(x, z) > 0.05
		if on_path:
			continue
		var big := _rng.randf() < 0.18
		var s := _rng.randf_range(1.6, 3.2) if big else _rng.randf_range(0.35, 1.1)
		var t := Transform3D(Basis(Vector3.UP, _rng.randf() * TAU).scaled(Vector3(s, s * _rng.randf_range(0.8, 1.2), s)), Vector3(x, height_at(x, z) + 0.05 * s, z))
		per[placed % 3].append(t)
		_rock_spots.append(Vector3(x, z, s * 1.2))
		placed += 1
	var mat := _shader_material("meadow_solid")
	mat.set_shader_parameter("u_moss", 0.55)
	for vi in 3:
		if per[vi].is_empty():
			continue
		var mm := MultiMesh.new()
		mm.transform_format = MultiMesh.TRANSFORM_3D
		mm.mesh = meshes[vi]
		mm.instance_count = per[vi].size()
		for i in per[vi].size():
			mm.set_instance_transform(i, per[vi][i])
		var mmi := MultiMeshInstance3D.new()
		mmi.name = "Rocks%d" % vi
		mmi.multimesh = mm
		mmi.material_override = mat
		mmi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		add_child(mmi)


func _make_shafts(q: Dictionary) -> void:
	var dir := sun_direction()
	var per: int = q["shafts"]
	var quad := QuadMesh.new()
	quad.size = Vector2.ONE
	quad.center_offset = Vector3(0.5, 0.5, 0.0) # UV (0..1) maps to x 0..1, y 0..1 below: the shader uses UV only
	var mesh := ArrayMesh.new()
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3.ZERO, Vector3.ZERO, Vector3.ZERO, Vector3.ZERO])
	arrays[Mesh.ARRAY_TEX_UV] = PackedVector2Array([Vector2(0, 0), Vector2(1, 0), Vector2(0, 1), Vector2(1, 1)])
	arrays[Mesh.ARRAY_INDEX] = PackedInt32Array([0, 1, 2, 2, 1, 3])
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	mesh.custom_aabb = AABB(Vector3(-1000, -100, -1000), Vector3(2000, 400, 2000))
	var count := _tree_spots.size() * per
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_custom_data = true
	mm.mesh = mesh
	mm.instance_count = count
	var buf := PackedFloat32Array()
	buf.resize(count * 16)
	var i := 0
	for ti in _tree_spots.size():
		var s := _tree_spots[ti]
		for k in per:
			var ang := _rng.randf() * TAU
			var off := Vector2(cos(ang), sin(ang)) * s.z * _rng.randf_range(0.2, 0.85)
			var x := s.x + off.x
			var z := s.y + off.y
			var top_y := height_at(x, z) + _tree_crown[ti] * _rng.randf_range(0.9, 1.15)
			var length_ := (top_y - height_at(x, z)) / maxf(dir.y, 0.25)
			var o := i * 16
			buf[o + 0] = 1.0
			buf[o + 3] = x
			buf[o + 5] = 1.0
			buf[o + 7] = top_y
			buf[o + 10] = 1.0
			buf[o + 11] = z
			buf[o + 12] = _rng.randf_range(0.8, 1.8) # width
			buf[o + 13] = length_
			buf[o + 14] = _rng.randf()
			buf[o + 15] = _rng.randf_range(0.5, 1.0)
			i += 1
	mm.buffer = buf
	_multimesh_node(mm, _shader_material("meadow_shafts"), "LightShafts")


# ------------------------------------------------------------------ baked shadow mask

func _bake_mask(q: Dictionary) -> void:
	var res: int = q["mask"]
	var img := Image.create_empty(res, res, false, Image.FORMAT_L8)
	img.fill(Color(1, 1, 1))
	var rect := _mask_rect()
	var dir := sun_direction()
	var shift := Vector2(-dir.x, -dir.z) / maxf(dir.y, 0.2)
	var cell := rect.z / float(res)
	var blobs: Array[Vector4] = [] # x, z, radius, darkness
	for s in _tree_spots:
		var centre := Vector2(s.x, s.y) + shift * 4.0 # crown centre is about 4 m above the ground
		blobs.append(Vector4(centre.x, centre.y, s.z * 0.95, 0.62))
	for s in _rock_spots:
		var centre := Vector2(s.x, s.y) + shift * s.z * 0.4
		blobs.append(Vector4(centre.x, centre.y, s.z * 1.1, 0.45))
	for b in blobs:
		var x0 := maxi(0, int((b.x - b.z - rect.x) / cell))
		var x1 := mini(res - 1, int((b.x + b.z - rect.x) / cell) + 1)
		var z0 := maxi(0, int((b.y - b.z - rect.y) / cell))
		var z1 := mini(res - 1, int((b.y + b.z - rect.y) / cell) + 1)
		for iz in range(z0, z1 + 1):
			for ix in range(x0, x1 + 1):
				var wx := rect.x + (float(ix) + 0.5) * cell
				var wz := rect.y + (float(iz) + 0.5) * cell
				var d := Vector2(wx - b.x, wz - b.y).length() / b.z
				var dark := b.w * (1.0 - smoothstep(0.55, 1.0, d))
				if dark > 0.0:
					var cur := img.get_pixel(ix, iz).r
					var nv := minf(cur, 1.0 - dark)
					img.set_pixel(ix, iz, Color(nv, nv, nv))
	# the border is lit, so nothing is cut at the edge of the mask
	for i in res:
		for edge in [0, res - 1]:
			img.set_pixel(i, edge, Color(1, 1, 1))
			img.set_pixel(edge, i, Color(1, 1, 1))
	_mask_texture = ImageTexture.create_from_image(img)
