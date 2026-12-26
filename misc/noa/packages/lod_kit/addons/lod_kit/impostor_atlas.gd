@tool
class_name ImpostorAtlas
extends Resource
## The baked pictures of one or more objects ("variants") seen from grid x grid directions, plus what
## the impostor shader needs to draw them. Made by [ImpostorBaker]; save it with [method save_to] and
## load it as a normal resource.

## Frames per side: the atlas of one variant is grid x grid pictures.
@export var grid := 8
## Pixels per picture.
@export var frame := 128
## Albedo (sRGB) with coverage in alpha, one layer per variant.
@export var albedo: Texture2DArray
## Object-space normals (n * 0.5 + 0.5), alpha = coverage, one layer per variant.
@export var normal: Texture2DArray
## Per variant: {center: Vector3, radius: float, height: float, through: float}. Center and radius
## are the bounding sphere in model units, height is the model height in metres.
@export var variants: Array[Dictionary] = []

const MAX_VARIANTS := 64
const SHADER := preload("res://addons/lod_kit/impostor.gdshader")


## A ready ShaderMaterial for the impostor quads. [param band] is the distance band of the impostors for
## a 25 m object: fade in over x..y, fade out over z..w.
func make_material(band := Vector4(130.0, 150.0, 5600.0, 6000.0)) -> ShaderMaterial:
	assert(variants.size() <= MAX_VARIANTS, "an impostor atlas holds at most %d variants" % MAX_VARIANTS)
	var info := PackedVector4Array()
	var lod_info := PackedVector4Array()
	info.resize(MAX_VARIANTS)
	lod_info.resize(MAX_VARIANTS)
	for i in variants.size():
		var v := variants[i]
		var c: Vector3 = v.get("center", Vector3.ZERO)
		info[i] = Vector4(c.x, c.y, c.z, float(v.get("radius", 1.0)))
		lod_info[i] = Vector4(float(v.get("height", 10.0)), float(v.get("through", 0.0)), 0.0, 0.0)
	var material := ShaderMaterial.new()
	material.shader = SHADER
	material.set_shader_parameter("albedo_tex", albedo)
	material.set_shader_parameter("normal_tex", normal)
	material.set_shader_parameter("variant_info", info)
	material.set_shader_parameter("variant_lod", lod_info)
	material.set_shader_parameter("grid", float(grid))
	material.set_shader_parameter("band", band)
	return material


## Saves the atlas as a resource (use a .res path: a .tres writes every pixel as text).
func save_to(path: String) -> Error:
	return ResourceSaver.save(self, path)
