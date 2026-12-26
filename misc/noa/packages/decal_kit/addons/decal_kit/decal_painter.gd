@tool
class_name DecalPainter
extends RefCounted
## What the manager and the editor tool share: setting up a [Decal] from a [DecalStyle], and the material of
## a mesh decal. Nothing here keeps state of its own (except the material cache).

# variant instance id -> StandardMaterial3D
static var _materials := {}


## Sets every property of [param decal] from the style and variant.
static func configure(decal: Decal, style: DecalStyle, variant: DecalVariant, size: Vector3) -> void:
	decal.size = size
	decal.texture_albedo = variant.albedo
	decal.texture_normal = variant.normal
	decal.texture_orm = variant.orm
	decal.texture_emission = variant.emission
	decal.albedo_mix = style.albedo_mix
	decal.emission_energy = style.emission_energy
	decal.upper_fade = style.upper_fade
	decal.lower_fade = style.lower_fade
	decal.normal_fade = style.normal_fade
	decal.cull_mask = style.affect_layers
	decal.distance_fade_enabled = style.distance_fade_begin > 0.0 or style.distance_fade_length > 0.0
	decal.distance_fade_begin = style.distance_fade_begin
	decal.distance_fade_length = maxf(style.distance_fade_length, 0.01)
	decal.modulate = Color.WHITE
	decal.visible = true


## The box of a decal for a width, length and the style's depth factor: (width, depth, length).
static func box_size(style: DecalStyle, width: float, length: float) -> Vector3:
	return Vector3(width, maxf(maxf(width, length * 0.5) * style.depth_factor, 0.05), length)


## Material shared by all mesh decals of one variant.
static func mesh_material(style: DecalStyle, variant: DecalVariant) -> StandardMaterial3D:
	var key := variant.get_instance_id()
	if _materials.has(key) and is_instance_valid(_materials[key]):
		return _materials[key]
	var material := StandardMaterial3D.new()
	material.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	material.vertex_color_use_as_albedo = true
	material.albedo_texture = variant.albedo
	material.cull_mode = BaseMaterial3D.CULL_BACK
	material.shading_mode = BaseMaterial3D.SHADING_MODE_PER_PIXEL
	material.depth_draw_mode = BaseMaterial3D.DEPTH_DRAW_DISABLED
	material.render_priority = 1
	material.roughness = 1.0
	if variant.normal != null:
		material.normal_enabled = true
		material.normal_texture = variant.normal
	if variant.orm != null:
		material.ao_enabled = true
		material.ao_texture = variant.orm
		material.ao_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_RED
		material.roughness_texture = variant.orm
		material.roughness_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_GREEN
		material.metallic_texture = variant.orm
		material.metallic_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_BLUE
		material.metallic = 1.0
	if variant.emission != null:
		material.emission_enabled = true
		material.emission_texture = variant.emission
		material.emission_energy_multiplier = style.emission_energy
	_materials[key] = material
	return material


## A mesh decal node cut from [param meshes] (MeshInstance3D). Null when nothing was hit.
static func make_mesh_decal(meshes: Array, xf: Transform3D, size: Vector3, style: DecalStyle, variant: DecalVariant, tint: Color = Color.WHITE, triangle_limit: int = 60000) -> MeshInstance3D:
	var params := {
		"max_angle": style.mesh_max_angle,
		"offset": style.mesh_offset + size.x * 0.0015,
		"tint": Color(tint.r, tint.g, tint.b, 1.0),
		"upper_fade": style.upper_fade,
		"lower_fade": style.lower_fade,
		"normal_fade": style.normal_fade,
		"triangle_limit": triangle_limit,
	}
	var mesh := DecalMeshBuilder.build(meshes, xf, size, params)
	if mesh == null:
		return null
	var instance := MeshInstance3D.new()
	instance.mesh = mesh
	instance.material_override = mesh_material(style, variant)
	instance.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	instance.layers = style.affect_layers
	if style.distance_fade_begin > 0.0:
		# A plain cut at the far end: the fading of visibility ranges only exists in Forward+.
		instance.visibility_range_end = style.distance_fade_begin + style.distance_fade_length
	return instance


## The transform of a decal on a surface: y = [param up], the top of the texture toward [param forward]
## (or turned by [param angle] around the normal when forward is zero).
static func surface_transform(position: Vector3, up: Vector3, forward: Vector3 = Vector3.ZERO, angle: float = 0.0) -> Transform3D:
	up = up.normalized()
	var z_axis: Vector3
	if forward.length_squared() > 1e-8 and absf(forward.normalized().dot(up)) < 0.999:
		z_axis = -(forward - up * up.dot(forward)).normalized()
	else:
		var reference := Vector3.FORWARD if absf(up.dot(Vector3.FORWARD)) < 0.95 else Vector3.RIGHT
		z_axis = (reference - up * up.dot(reference)).normalized().rotated(up, angle)
	var x_axis := up.cross(z_axis).normalized()
	return Transform3D(Basis(x_axis, up, x_axis.cross(up).normalized()), position)
