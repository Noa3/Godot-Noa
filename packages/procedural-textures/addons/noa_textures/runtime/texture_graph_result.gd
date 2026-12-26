@tool
class_name TextureGraphResult
extends RefCounted
## The finished textures of one TextureGraph.
##
## Channels: "albedo" (alpha is opacity when the graph has one), "orm" (R = ambient occlusion,
## G = roughness, B = metallic), "emission", "normal", "height" (16 bit), "sss".
## Only channels the graph actually fills exist.

var size : int = 0
var textures : Dictionary = {}   # channel name -> Texture2D (ImageTexture, or an imported texture when baked)
var images : Dictionary = {}     # channel name -> Image (kept for saving and for tests; may be cleared)
var from_cache : bool = false
var from_baked_files : bool = false
var generation_msec : int = 0
## Values of the graph's material node: metallic, roughness, emission_energy, normal, ao,
## depth_scale, albedo_color, sss, flags_transparent.
var material_parameters : Dictionary = {}


func has_channel(channel : String) -> bool:
	return textures.has(channel)

func get_texture(channel : String) -> Texture2D:
	return textures.get(channel)

## Fill a StandardMaterial3D (or ORMMaterial3D) with the textures of this result.
func apply_to(material : BaseMaterial3D) -> void:
	var p : Dictionary = material_parameters
	if has_channel("albedo"):
		material.albedo_texture = textures.albedo
		if p.get("flags_transparent", false):
			material.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	if has_channel("orm"):
		var orm : Texture2D = textures.orm
		material.ao_enabled = true
		material.ao_texture = orm
		material.ao_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_RED
		material.ao_light_affect = 0.0
		material.roughness_texture = orm
		material.roughness_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_GREEN
		material.roughness = 1.0
		material.metallic_texture = orm
		material.metallic_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_BLUE
		material.metallic = 1.0
	if has_channel("emission"):
		material.emission_enabled = true
		material.emission_texture = textures.emission
		material.emission_energy_multiplier = p.get("emission_energy", 1.0)
	if has_channel("normal"):
		material.normal_enabled = true
		material.normal_texture = textures.normal
		material.normal_scale = p.get("normal", 1.0)
	if has_channel("height"):
		material.heightmap_enabled = true
		material.heightmap_texture = textures.height
		material.heightmap_scale = p.get("depth_scale", 0.5) * 5.0
		material.heightmap_deep_parallax = false
	if has_channel("sss"):
		material.subsurf_scatter_enabled = true
		material.subsurf_scatter_texture = textures.sss
		material.subsurf_scatter_strength = p.get("sss", 0.0)

func create_material() -> StandardMaterial3D:
	var material : StandardMaterial3D = StandardMaterial3D.new()
	apply_to(material)
	return material
