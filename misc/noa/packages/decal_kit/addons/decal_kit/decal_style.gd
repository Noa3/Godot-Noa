@tool
class_name DecalStyle
extends Resource
## Everything that makes one kind of decal: which textures, how big, how long it stays, how it fades,
## which surfaces take it. One style is one entry of a [DecalLibrary], for example "bullet hole in wood".

enum Mode {
	## The manager picks: a projected decal, or a mesh decal when the spot is crowded or the
	## renderer has few decal slots left.
	AUTO,
	## Always a [Decal] node. Follows curved and moving surfaces, costs a cluster slot while in view.
	PROJECTED,
	## Always a mesh cut from the surface. Cheap in large numbers, works in every renderer,
	## but does not follow animated meshes.
	MESH,
}

@export_group("Look")
## The variants the manager picks from. At least one needs an albedo texture.
@export var variants: Array[DecalVariant] = []
## Random colour between these two for every decal (white = textures as they are).
@export var tint_a := Color.WHITE
@export var tint_b := Color.WHITE
## 0 shows only the normal and ORM textures of the decal, 1 shows its colour.
@export_range(0.0, 1.0, 0.01) var albedo_mix := 1.0
@export_range(0.0, 16.0, 0.01, "or_greater") var emission_energy := 1.0

@export_group("Size")
## Width in meters. Every decal gets a random width between the two.
@export_range(0.01, 100.0, 0.01, "or_greater") var size_min := 0.25
@export_range(0.01, 100.0, 0.01, "or_greater") var size_max := 0.35
## Length divided by width. Above 1 stretches the decal along its up direction (blood smears, tyre tracks).
@export_range(0.1, 20.0, 0.01, "or_greater") var aspect := 1.0
## How far the decal reaches into the surface, relative to its width. Higher covers bumpier ground.
@export_range(0.05, 4.0, 0.01, "or_greater") var depth_factor := 0.6

@export_group("Orientation")
## Turn every decal by a random angle around the surface normal.
@export var random_rotation := true
## Used when [member random_rotation] is off: random turn of up to this many degrees either way.
@export_range(0.0, 180.0, 1.0, "degrees") var rotation_jitter := 0.0

@export_group("Life")
## Seconds until the decal fades away. 0 keeps it until the budget needs its slot.
@export_range(0.0, 3600.0, 0.1, "or_greater", "suffix:s") var lifetime := 0.0
@export_range(0.0, 30.0, 0.05, "suffix:s") var fade_in := 0.0
@export_range(0.0, 60.0, 0.05, "suffix:s") var fade_out := 3.0
## Decals with a higher priority stay when the budget is full (a quest marker over a footprint).
@export_range(0.1, 100.0, 0.1, "or_greater") var priority := 1.0

@export_group("Surface")
## Which render layers the decal paints on (cull mask of the [Decal]).
@export_flags_3d_render var affect_layers := 1048575
@export_range(0.0, 1.0, 0.01) var upper_fade := 0.3
@export_range(0.0, 1.0, 0.01) var lower_fade := 0.3
## Fade out where the surface turns away from the projection. 0 projects at any angle.
@export_range(0.0, 1.0, 0.01) var normal_fade := 0.3
## Meters from the camera where the decal starts to fade, and over how many meters.
@export_range(0.0, 1000.0, 0.5, "or_greater", "suffix:m") var distance_fade_begin := 40.0
@export_range(0.0, 1000.0, 0.5, "or_greater", "suffix:m") var distance_fade_length := 10.0

@export_group("Technique")
@export var mode := Mode.AUTO
## Stick to the skeleton when the decal lands on a character (follows the animation).
@export var follow_skeleton := true
## How far a mesh decal floats above the surface, in meters (hides z-fighting).
@export_range(0.0, 0.1, 0.0005, "suffix:m") var mesh_offset := 0.002
## Steepest surface (degrees from the projection) a mesh decal still covers.
@export_range(10.0, 90.0, 1.0, "degrees") var mesh_max_angle := 75.0

@export_group("Weather")
## How much wet ground darkens this decal (0 = not at all, 1 = to half brightness at full wetness).
@export_range(0.0, 1.0, 0.01) var wet_darkening := 0.0
## Fade the decal away when snow covers the ground (snow value above 0.5 starts, 0.9 hides).
@export var hidden_by_snow := false


## Variant by weight. [param pick] is a random number from 0 to 1.
func pick_variant(pick: float) -> DecalVariant:
	var total := 0.0
	for variant in variants:
		if variant != null and variant.albedo != null:
			total += variant.weight
	if total <= 0.0:
		return null
	var at := pick * total
	var last: DecalVariant = null
	for variant in variants:
		if variant == null or variant.albedo == null:
			continue
		last = variant
		at -= variant.weight
		if at <= 0.0:
			return variant
	return last


## The usable variant at [param index] (counting only variants with an albedo texture). Wraps around.
func variant_at(index: int) -> DecalVariant:
	var usable: Array[DecalVariant] = []
	for variant in variants:
		if variant != null and variant.albedo != null:
			usable.append(variant)
	if usable.is_empty():
		return null
	return usable[posmod(index, usable.size())]


func is_usable() -> bool:
	return pick_variant(0.0) != null
