@tool
class_name DecalVariant
extends Resource
## One look of a decal: the textures of one bullet hole, one blood splat, one footprint. A
## [DecalStyle] holds several variants and picks one at random, so ten shots do not leave ten
## identical holes.

## Colour and alpha. The alpha channel decides where the decal covers the surface.
@export var albedo: Texture2D
## Optional normal map (OpenGL convention, +Y up, like every Godot normal map).
@export var normal: Texture2D
## Optional occlusion (R), roughness (G), metallic (B). Wet blood is smooth, dust is rough.
@export var orm: Texture2D
## Optional light the decal gives off (a glowing scorch mark, a runic circle).
@export var emission: Texture2D
## Size of this variant relative to the style's size (1 = as set in the style).
@export_range(0.1, 10.0, 0.01, "or_greater") var size_scale := 1.0
## Chance of this variant relative to the others of the style.
@export_range(0.0, 100.0, 0.01, "or_greater") var weight := 1.0


## Variant from already made textures, for code that builds its decals itself.
static func from_textures(p_albedo: Texture2D, p_normal: Texture2D = null, p_orm: Texture2D = null, p_emission: Texture2D = null) -> DecalVariant:
	var variant := DecalVariant.new()
	variant.albedo = p_albedo
	variant.normal = p_normal
	variant.orm = p_orm
	variant.emission = p_emission
	return variant
