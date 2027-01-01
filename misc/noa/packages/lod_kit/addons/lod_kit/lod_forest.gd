class_name LodForest
extends Node3D
## A forest in two layers that fade into each other: the detailed model near the camera and an
## octahedral impostor beyond [member switch_start] ... [member switch_end] (meters, for a 25 m tree;
## taller and shorter trees switch proportionally later and earlier). Both layers are drawn with the
## screen-door dither of lod_fade.gdshaderinc, so every pixel belongs to exactly one of them: no
## double trees, no holes, no popping.
##
## Instances are sorted into square chunks; each chunk is one MultiMesh per variant and layer, with a
## visibility range so that chunks far from the camera cost nothing. Call [method build] once with all
## tree transforms (the trees can be anything that was baked as a variant). The position of the camera
## is published as the global shader parameter lod_camera every frame.
##
## [codeblock]
## var forest := LodForest.new()
## forest.atlas = atlas                                   # from ImpostorBaker / ImpostorAtlas.save_to
## forest.near_meshes = [LodForest.convert_mesh(mesh_a, 12.0), LodForest.convert_mesh(mesh_b, 9.0)]
## add_child(forest)
## forest.build(transforms, variants)                     # Array[Transform3D], PackedInt32Array
## [/codeblock]

## The baked impostors (one layer per variant).
@export var atlas: ImpostorAtlas
## The detailed model of each variant, in the order of the atlas. The materials must fade with the
## dither: make them with [method convert_mesh] or [method convert_material].
@export var near_meshes: Array[Mesh] = []
## The detailed layer starts to fade out at this distance (25 m tree) ...
@export_range(10.0, 2000.0, 1.0, "suffix:m") var switch_start := 130.0
## ... and is gone at this one. The impostors fade in over the same range.
@export_range(10.0, 2000.0, 1.0, "suffix:m") var switch_end := 150.0
## Impostors start to fade out here (0 = never) ...
@export_range(0.0, 20000.0, 10.0, "suffix:m") var far_start := 5600.0
## ... and are gone here.
@export_range(0.0, 20000.0, 10.0, "suffix:m") var far_end := 6000.0
## Side of a chunk in meters.
@export_range(32.0, 1024.0, 1.0, "suffix:m") var chunk_size := 128.0
## All models of a chunk share one impostor MultiMesh (one draw call per chunk instead of one per model and
## chunk). Falls back to one per model when the atlas does not fit the shared build (see
## [method can_share_impostors]).
@export var shared_impostor_batches := true
## Most array layers (pages) the shared build uses; more fall back to the per-model build. Phones and the
## Compatibility renderer allow 256 layers.
@export_range(1, 2048, 1) var max_shared_pages := 256
## Draw the impostors as a few strips that are only as wide as the object is there, instead of one full
## quad: the same picture on fewer pixels (the pixels around the object are never shaded). Needs an atlas
## baked with strips (package 1.2 or newer, option "strips" of [ImpostorBaker]); older atlases are drawn
## with the full quad as before.
@export var tight_impostors := true
## Strips only pay for impostors that are large on the screen; a small one has few pixels to save and the
## strip mesh has eight times the vertices. Impostors smaller than this (pixels, height of the quad) are drawn
## with the plain quad: the chunks get a second MultiMesh and the vertex shader hands every impostor to
## exactly one of the two. 0 = strips for every size (one MultiMesh).
@export_range(0.0, 400.0, 1.0, "suffix:px") var tight_min_pixels := 64.0
## The parallax step (texture reads per pixel) fades out for impostors smaller than this on the screen
## (pixels, side of the quad): full from this size, none below half of it. Small impostors show little of
## the shift between two views, so it costs more than it gives; the picture changes a little (see README).
## 0 = always on (the picture of package 1.1). -1 (default) = automatic: 24 for an atlas baked with strips
## (package 1.2 or newer, so new forests), 0 for older atlases, whose scenes keep their picture.
@export_range(-1.0, 200.0, 1.0, "suffix:px") var parallax_min_pixels := -1.0
## Debug: strips of the full width, to tell the effect of the strips on the picture from that of the
## different triangles.
@export var debug_full_width_strips := false:
	set(value):
		debug_full_width_strips = value
		for material in get_impostor_materials():
			material.set_shader_parameter("strip_full", 1.0 if value else 0.0)
## The near layer casts shadows (the impostors never do).
@export var near_casts_shadows := true
## Colors the impostors (to see where they are drawn).
@export var debug_tint := false:
	set(value):
		debug_tint = value
		for material in get_impostor_materials():
			material.set_shader_parameter("debug_tint", Color(1.0, 0.1, 0.1, 0.6 if value else 0.0))

## parallax_min_pixels = -1 uses this for atlases baked with strips (measured: quads of 24 px and more keep their
## picture; about 16 % less GPU time on an iGPU together with the strips, 20000 trees).
const AUTO_PARALLAX_MIN_PIXELS := 24.0

var _impostor_material: ShaderMaterial  # the strip mesh, or the only one
var _plain_material: ShaderMaterial  # the plain quad mesh for small impostors (with tight_min_pixels)
var _split_nodes: Array[Dictionary] = []  # per chunk: the strip node, the plain node and their distance data
var _split_focal := -1.0  # focal length (pixels) the ranges of the split nodes were set for
var _chunk_count := 0
var _multimesh_count := 0
var _instance_count := 0


func _process(_delta: float) -> void:
	var camera := get_viewport().get_camera_3d()
	if camera != null:
		LodGlobals.set_camera(camera.global_position)
		if not _split_nodes.is_empty():
			_update_split_ranges(camera)


## With tight_min_pixels a chunk has a strip node and a plain node, and every instance is drawn by the one its
## size on the screen picks (in the vertex shader). Where all instances of a chunk are larger than the limit
## the plain node draws nothing, where all are smaller the strip node draws nothing: hide the node that has
## nothing to draw, so that only the band around the limit pays for both (and for the vertices of both).
## The size on the screen is 2 * radius * focal / distance, as the shader computes it.
func _update_split_ranges(camera: Camera3D) -> void:
	var ortho := camera.projection != Camera3D.PROJECTION_PERSPECTIVE
	var focal := 0.0 if ortho else absf(camera.get_camera_projection().y.y) * get_viewport().get_visible_rect().size.y * 0.5
	if is_equal_approx(focal, _split_focal) or (focal > 0.0 and absf(focal - _split_focal) < _split_focal * 0.01):
		return
	_split_focal = focal
	for entry in _split_nodes:
		var strips: MultiMeshInstance3D = entry.strips
		var plain: MultiMeshInstance3D = entry.plain
		if ortho or focal <= 0.0:  # the shader takes every instance as large in an orthogonal view
			plain.visible = false
			strips.visibility_range_end = entry.end
			continue
		plain.visible = true
		var end_strips: float = 2.0 * entry.r_max * focal / maxf(tight_min_pixels, 0.001) + entry.margin
		strips.visibility_range_end = minf(end_strips, entry.end) if entry.end > 0.0 else end_strips
		var begin_plain: float = maxf(2.0 * entry.r_min * focal / maxf(tight_min_pixels, 0.001) - entry.margin, 0.0)
		plain.visibility_range_begin = maxf(begin_plain, entry.begin)


func _enter_tree() -> void:
	LodGlobals.declare()


## True when the impostors can be drawn with one MultiMesh per chunk: the atlas has at most
## [constant ImpostorAtlas.MAX_VARIANTS] variants and its pages fit [member max_shared_pages].
func can_share_impostors() -> bool:
	if atlas == null or atlas.variants.size() > ImpostorAtlas.MAX_VARIANTS:
		return false
	return atlas.albedo != null and atlas.albedo.get_layers() <= max_shared_pages


## Number of impostor and near MultiMeshes (the draw calls of a full view), for statistics.
func get_multimesh_count() -> int:
	return _multimesh_count


## Number of chunks (per variant and layer) and trees, for statistics.
func get_chunk_count() -> int:
	return _chunk_count


func get_instance_count() -> int:
	return _instance_count


## The material of the impostors (null before [method build]), for the debug parameters of the shader. With
## tight_min_pixels there are two: the strip mesh and the plain quad.
func get_impostor_material() -> ShaderMaterial:
	return _impostor_material


## Every impostor material: the strip mesh's (or the only one) and, with tight_min_pixels, the plain quad's.
func get_impostor_materials() -> Array[ShaderMaterial]:
	var list: Array[ShaderMaterial] = []
	if _impostor_material != null:
		list.append(_impostor_material)
	if _plain_material != null:
		list.append(_plain_material)
	return list


## Builds the forest. [param transforms] are world transforms of the trees (relative to this node),
## [param variants] the index into the atlas and [member near_meshes] of each tree.
func build(transforms: Array[Transform3D], variants: PackedInt32Array) -> void:
	for child in get_children():
		child.queue_free()
	_chunk_count = 0
	_multimesh_count = 0
	_instance_count = 0
	_split_nodes.clear()
	if atlas == null or atlas.variants.is_empty():
		push_error("LodForest: an ImpostorAtlas with at least one variant is needed.")
		return
	if near_meshes.size() < atlas.variants.size() or transforms.size() != variants.size():
		push_error("LodForest: one near mesh per variant and one variant per transform are needed.")
		return
	_instance_count = transforms.size()
	LodGlobals.declare()

	var near_band := Vector4(0.0, 0.0, switch_start, switch_end)
	var far_band := Vector4(switch_start, switch_end, far_start, far_end)
	for i in atlas.variants.size():
		_set_near_band(near_meshes[i], float(atlas.variants[i].get("height", 10.0)), near_band)
	var tight := tight_impostors and atlas.has_strips()
	var split := tight and tight_min_pixels > 0.0
	var parallax_px := parallax_min_pixels if parallax_min_pixels >= 0.0 else (AUTO_PARALLAX_MIN_PIXELS if atlas.has_strips() else 0.0)
	_impostor_material = atlas.make_material(far_band, tight, parallax_px, tight_min_pixels if split else 0.0)
	_plain_material = atlas.make_material(far_band, false, parallax_px, tight_min_pixels) if split else null
	debug_tint = debug_tint  # applies the setters to the new materials
	debug_full_width_strips = debug_full_width_strips

	# Sort the trees into chunks: key -> variant -> indices.
	var chunks := {}
	for i in transforms.size():
		var p := transforms[i].origin
		var key := chunk_key(p, chunk_size)
		if not chunks.has(key):
			chunks[key] = {}
		var by_variant: Dictionary = chunks[key]
		var v := variants[i]
		var list: PackedInt32Array = by_variant.get(v, PackedInt32Array())
		list.append(i)
		by_variant[v] = list  # packed arrays are copied on read: store the changed one back

	var quad := QuadMesh.new()
	quad.size = Vector2.ONE
	var strip_mesh: Mesh = ImpostorAtlas.make_strip_mesh(atlas.strip_bands) if tight else quad
	var shared := shared_impostor_batches and can_share_impostors()
	for key: Vector2i in chunks:
		var center := Vector3((key.x + 0.5) * chunk_size, 0.0, (key.y + 0.5) * chunk_size)
		var by_variant: Dictionary = chunks[key]
		var all := PackedInt32Array()
		for v: int in by_variant:
			var indices: PackedInt32Array = by_variant[v]
			_add_near(center, transforms, indices, v)
			if not shared:
				_add_far(center, transforms, indices, variants, quad, strip_mesh)
			all.append_array(indices)
			_chunk_count += 1
		if shared:
			_add_far(center, transforms, all, variants, quad, strip_mesh)


## The chunk (a square of [param size] meters on the ground) a point belongs to.
static func chunk_key(point: Vector3, size: float) -> Vector2i:
	return Vector2i(floori(point.x / size), floori(point.z / size))


## Statistics of a set of trees for the visibility ranges: scale of the distance band, tallest scale,
## lowest and highest origin, largest sphere radius and model height.
func _stats(transforms: Array[Transform3D], indices: PackedInt32Array, variants: PackedInt32Array) -> Dictionary:
	var st := {"k_min": 100.0, "k_max": 0.0, "lowest": INF, "highest": -INF, "max_scale": 0.0, "radius": 0.0, "min_radius": INF, "top": 0.0}
	for i in indices:
		var info := atlas.variants[variants[i]]
		var height := float(info.get("height", 10.0))
		var scale := transforms[i].basis.y.length()
		var k := clampf(height * scale / ImpostorMath.REFERENCE_HEIGHT, 0.35, 1.6)
		st.k_min = minf(st.k_min, k)
		st.k_max = maxf(st.k_max, k)
		st.max_scale = maxf(st.max_scale, scale)
		st.lowest = minf(st.lowest, transforms[i].origin.y)
		st.highest = maxf(st.highest, transforms[i].origin.y)
		st.radius = maxf(st.radius, float(info.get("radius", 5.0)) * scale)
		st.min_radius = minf(st.min_radius, float(info.get("radius", 5.0)) * scale)
		st.top = maxf(st.top, height * scale)
	return st


func _add_near(center: Vector3, transforms: Array[Transform3D], indices: PackedInt32Array, variant: int) -> void:
	var variants := PackedInt32Array()
	variants.resize(transforms.size())
	variants.fill(variant)
	var st := _stats(transforms, indices, variants)
	var margin: float = chunk_size * 0.75 + st.radius
	var near := MultiMeshInstance3D.new()
	near.multimesh = _multimesh(near_meshes[variant], center, transforms, indices, false, PackedInt32Array())
	near.position = center
	near.visibility_range_end = switch_end * st.k_max + margin
	near.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON if near_casts_shadows else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(near)
	_multimesh_count += 1


## The impostors of [param indices] (one variant in the per-model build, all models of a chunk in the shared one).
func _add_far(center: Vector3, transforms: Array[Transform3D], indices: PackedInt32Array, variants: PackedInt32Array, quad: Mesh, strip_mesh: Mesh) -> void:
	var strip_node := _add_far_one(center, transforms, indices, variants, strip_mesh, _impostor_material)
	if _plain_material != null:
		var plain_node := _add_far_one(center, transforms, indices, variants, quad, _plain_material)
		var st := _stats(transforms, indices, variants)
		_split_nodes.append({"strips": strip_node, "plain": plain_node, "r_max": st.radius, "r_min": st.min_radius,
				"margin": chunk_size * 0.75 + st.radius, "begin": strip_node.visibility_range_begin, "end": strip_node.visibility_range_end})
		_split_focal = -1.0  # the next _process sets the ranges


func _add_far_one(center: Vector3, transforms: Array[Transform3D], indices: PackedInt32Array, variants: PackedInt32Array, quad: Mesh, material: ShaderMaterial) -> MultiMeshInstance3D:
	var st := _stats(transforms, indices, variants)
	var margin: float = chunk_size * 0.75 + st.radius
	var far := MultiMeshInstance3D.new()
	far.multimesh = _multimesh(quad, center, transforms, indices, true, variants)
	far.material_override = material
	far.position = center
	far.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	far.visibility_range_begin = maxf(switch_start * st.k_min - margin, 0.0)
	if far_end > 0.0:
		far.visibility_range_end = far_end * st.k_max + margin
	var extent: float = chunk_size * 0.5 + st.radius * 2.0
	far.multimesh.custom_aabb = AABB(Vector3(-extent, st.lowest - center.y - st.radius * 2.0, -extent),
			Vector3(extent * 2.0, st.highest - st.lowest + st.radius * 4.0 + st.top, extent * 2.0))
	add_child(far)
	_multimesh_count += 1
	return far


func _multimesh(mesh: Mesh, center: Vector3, transforms: Array[Transform3D], indices: PackedInt32Array, with_variant: bool, variants: PackedInt32Array) -> MultiMesh:
	var multimesh := MultiMesh.new()
	multimesh.transform_format = MultiMesh.TRANSFORM_3D
	multimesh.use_custom_data = with_variant
	multimesh.mesh = mesh
	multimesh.instance_count = indices.size()
	for n in indices.size():
		var t := transforms[indices[n]]
		t.origin -= center
		multimesh.set_instance_transform(n, t)
		if with_variant:
			multimesh.set_instance_custom_data(n, Color(float(variants[indices[n]]), 0.0, 0.0, 0.0))
	return multimesh


func _set_near_band(mesh: Mesh, height: float, band: Vector4) -> void:
	for s in mesh.get_surface_count():
		var material := mesh.surface_get_material(s) as ShaderMaterial
		if material != null and material.shader == NEAR_SHADER:
			material.set_shader_parameter("band", band)
			material.set_shader_parameter("model_height", height)


const NEAR_SHADER := preload("res://addons/lod_kit/lod_near.gdshader")


## A ShaderMaterial for the detailed layer made from a StandardMaterial3D (albedo texture and colour, alpha
## scissor, normal map, roughness, metallic, vertex colour). [param model_height] is the height of the
## model in meters. Other materials are returned as they are, which means they do not fade.
static func convert_material(source: Material, model_height: float) -> Material:
	if not source is StandardMaterial3D:
		return source
	var m := source as StandardMaterial3D
	var material := ShaderMaterial.new()
	material.shader = NEAR_SHADER
	material.set_shader_parameter("albedo_texture", m.albedo_texture)
	material.set_shader_parameter("albedo_color", m.albedo_color)
	material.set_shader_parameter("roughness", m.roughness)
	material.set_shader_parameter("metallic", m.metallic)
	material.set_shader_parameter("vertex_color_as_albedo", m.vertex_color_use_as_albedo)
	material.set_shader_parameter("uv_scale", m.uv1_scale)
	material.set_shader_parameter("model_height", model_height)
	if m.transparency == BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR:
		material.set_shader_parameter("alpha_cut", m.alpha_scissor_threshold)
	elif m.transparency != BaseMaterial3D.TRANSPARENCY_DISABLED:
		material.set_shader_parameter("alpha_cut", 0.5)
	if m.normal_enabled and m.normal_texture != null:
		material.set_shader_parameter("use_normal_texture", true)
		material.set_shader_parameter("normal_texture", m.normal_texture)
	return material


## A copy of [param mesh] whose StandardMaterial3D surfaces are replaced by [method convert_material].
static func convert_mesh(mesh: Mesh, model_height: float) -> Mesh:
	var result := mesh.duplicate() as Mesh
	for s in result.get_surface_count():
		result.surface_set_material(s, convert_material(result.surface_get_material(s), model_height))
	return result
