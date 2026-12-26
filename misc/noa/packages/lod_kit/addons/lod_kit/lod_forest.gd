class_name LodForest
extends Node3D
## A forest in two layers that fade into each other: the detailed model near the camera and an
## octahedral impostor beyond [member switch_start] ... [member switch_end] (metres, for a 25 m tree;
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
## Side of a chunk in metres.
@export_range(32.0, 1024.0, 1.0, "suffix:m") var chunk_size := 128.0
## The near layer casts shadows (the impostors never do).
@export var near_casts_shadows := true
## Colours the impostors (to see where they are drawn).
@export var debug_tint := false:
	set(value):
		debug_tint = value
		if _impostor_material != null:
			_impostor_material.set_shader_parameter("debug_tint", Color(1.0, 0.1, 0.1, 0.6 if value else 0.0))

var _impostor_material: ShaderMaterial
var _chunk_count := 0
var _instance_count := 0


func _process(_delta: float) -> void:
	var camera := get_viewport().get_camera_3d()
	if camera != null:
		LodGlobals.set_camera(camera.global_position)


func _enter_tree() -> void:
	LodGlobals.declare()


## Number of chunks (per variant and layer) and trees, for statistics.
func get_chunk_count() -> int:
	return _chunk_count


func get_instance_count() -> int:
	return _instance_count


## Builds the forest. [param transforms] are world transforms of the trees (relative to this node),
## [param variants] the index into the atlas and [member near_meshes] of each tree.
func build(transforms: Array[Transform3D], variants: PackedInt32Array) -> void:
	for child in get_children():
		child.queue_free()
	_chunk_count = 0
	_instance_count = 0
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
	_impostor_material = atlas.make_material(far_band)
	debug_tint = debug_tint  # applies the setter to the new material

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
	for key: Vector2i in chunks:
		var centre := Vector3((key.x + 0.5) * chunk_size, 0.0, (key.y + 0.5) * chunk_size)
		var by_variant: Dictionary = chunks[key]
		for v: int in by_variant:
			var indices: PackedInt32Array = by_variant[v]
			_add_chunk(centre, transforms, indices, v, quad)
			_chunk_count += 1


## The chunk (a square of [param size] metres on the ground) a point belongs to.
static func chunk_key(point: Vector3, size: float) -> Vector2i:
	return Vector2i(floori(point.x / size), floori(point.z / size))


func _add_chunk(centre: Vector3, transforms: Array[Transform3D], indices: PackedInt32Array, variant: int, quad: Mesh) -> void:
	var info := atlas.variants[variant]
	var height := float(info.get("height", 10.0))
	var radius := float(info.get("radius", 5.0))
	var k_min := 100.0
	var k_max := 0.0
	var lowest := INF
	var highest := -INF
	var max_scale := 0.0
	for i in indices:
		var scale := transforms[i].basis.y.length()
		var k := clampf(height * scale / ImpostorMath.REFERENCE_HEIGHT, 0.35, 1.6)
		k_min = minf(k_min, k)
		k_max = maxf(k_max, k)
		max_scale = maxf(max_scale, scale)
		lowest = minf(lowest, transforms[i].origin.y)
		highest = maxf(highest, transforms[i].origin.y)
	# The engine's visibility range is only a coarse cut: it measures to the chunk, the shaders do the exact work.
	var margin := chunk_size * 0.75 + radius * max_scale

	var near := MultiMeshInstance3D.new()
	near.multimesh = _multimesh(near_meshes[variant], centre, transforms, indices, false, variant)
	near.position = centre
	near.visibility_range_end = switch_end * k_max + margin
	near.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON if near_casts_shadows else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(near)

	var far := MultiMeshInstance3D.new()
	far.multimesh = _multimesh(quad, centre, transforms, indices, true, variant)
	far.material_override = _impostor_material
	far.position = centre
	far.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	far.visibility_range_begin = maxf(switch_start * k_min - margin, 0.0)
	if far_end > 0.0:
		far.visibility_range_end = far_end * k_max + margin
	var extent := chunk_size * 0.5 + radius * max_scale * 2.0
	far.multimesh.custom_aabb = AABB(Vector3(-extent, lowest - centre.y - radius * 2.0, -extent),
			Vector3(extent * 2.0, highest - lowest + radius * 4.0 + height * max_scale, extent * 2.0))
	add_child(far)


func _multimesh(mesh: Mesh, centre: Vector3, transforms: Array[Transform3D], indices: PackedInt32Array, with_variant: bool, variant: int) -> MultiMesh:
	var multimesh := MultiMesh.new()
	multimesh.transform_format = MultiMesh.TRANSFORM_3D
	multimesh.use_custom_data = with_variant
	multimesh.mesh = mesh
	multimesh.instance_count = indices.size()
	for n in indices.size():
		var t := transforms[indices[n]]
		t.origin -= centre
		multimesh.set_instance_transform(n, t)
		if with_variant:
			multimesh.set_instance_custom_data(n, Color(float(variant), 0.0, 0.0, 0.0))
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
## model in metres. Other materials are returned as they are, which means they do not fade.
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
