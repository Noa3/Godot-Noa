@tool
class_name RibbonStyle
extends Resource
## The look of a ribbon of marks on the ground: a tyre track, a skid mark, a drag mark, a painted line.
## The textures run across the ribbon in U (0 = left edge, 1 = right edge) and along it in V. Along the ribbon they
## have to tile (the same at the top and the bottom), because the ribbon repeats them every [member tile_length] meters.

@export_group("Look")
## Tread or marking. Alpha = coverage. Has to tile along V.
@export var albedo: Texture2D
@export var normal: Texture2D
## Occlusion (R), roughness (G), metallic (B).
@export var orm: Texture2D
@export var tint := Color.WHITE
## Meters of ribbon that one repeat of the textures covers.
@export_range(0.05, 50.0, 0.05, "or_greater", "suffix:m") var tile_length := 1.0
@export_range(0.0, 4.0, 0.01) var normal_strength := 1.0
## How much a skid darkens the mark (0 = not at all).
@export_range(0.0, 1.0, 0.01) var skid_darkening := 0.55

@export_group("Shape")
## Width of one track in meters, before load changes it.
@export_range(0.02, 20.0, 0.01, "or_greater", "suffix:m") var width := 0.25
## The wheel's weight changes the width by this much (0.15 = 15 % wider with double load).
@export_range(0.0, 1.0, 0.01) var load_width := 0.15
## Fraction of the width over which the edges fade out.
@export_range(0.0, 0.5, 0.01) var edge_softness := 0.18
## Raised edge that soft ground (mud, snow) is pushed to the sides: 0 = none, 1 = strong. Shown through the normal map.
@export_range(0.0, 1.0, 0.01) var berm := 0.0
## Share of the width that the raised edge takes up on each side.
@export_range(0.05, 0.45, 0.01) var berm_width := 0.2
## Opacity of the mark at full strength.
@export_range(0.0, 1.0, 0.01) var strength := 0.85

## How deep the track is pressed into soft ground: the two walls of the groove catch the light on one side and
## fall into shadow on the other, and the floor is a little darker.
@export_range(0.0, 1.0, 0.01) var depth := 0.0
## Wet shine in the track (0 = matt, 1 = glossy, in streaks). Mud after rain.
@export_range(0.0, 1.0, 0.01) var gloss := 0.0
## How uneven the two borders are (0 = straight).
@export_range(0.0, 1.0, 0.01) var edge_irregularity := 0.3
## Rolling leaves only a soft smooth mark; the tread shows only while the wheel slips (rubber on asphalt).
@export var tread_when_slipping := false

@export_group("Life")
## Seconds until the mark has gone (0 = stays until the budget needs it).
@export_range(0.0, 3600.0, 0.5, "or_greater", "suffix:s") var lifetime := 90.0
@export_range(0.0, 600.0, 0.5, "suffix:s") var fade_out := 20.0
## The mark grows in over this length at its start and fades out over this length at its end.
@export_range(0.0, 20.0, 0.05, "suffix:m") var fade_in_length := 0.8
@export_range(0.0, 20.0, 0.05, "suffix:m") var fade_out_length := 1.5

@export_group("Mesh")
## Distance between two samples while driving.
@export_range(0.05, 2.0, 0.01, "suffix:m") var sample_spacing := 0.5
## Points across the ribbon minus one. More follow bumpy ground better (each costs a ray per row).
@export_range(1, 6, 1) var cross_segments := 2
## A ray for each vertex across the ribbon (follows ground that slopes sideways) instead of one per row (the sides lie in the
## plane of the ground at the middle). Costs two to three times more rays: only for wide ribbons.
@export var ground_per_vertex := false
## The ribbon floats this far above the ground, plus a little more the farther it is from the camera. Hides z-fighting.
@export_range(0.0, 0.2, 0.001, "suffix:m") var lift := 0.012
## Most sections of a ribbon; the oldest are removed first.
@export_range(2, 1000, 1) var max_sections := 80

@export_group("Weather")
## How much wet ground darkens the mark.
@export_range(0.0, 1.0, 0.01) var wet_darkening := 0.0


func is_usable() -> bool:
	return albedo != null
