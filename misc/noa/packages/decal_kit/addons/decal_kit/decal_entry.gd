@tool
class_name DecalEntry
extends Resource
## One line of a [DecalLibrary]: for this kind of decal on this surface in this weather, use this style.

enum Weather {
	ANY,
	DRY,
	WET,
	SNOW,
}

## What happened: "bullet", "blood", "scorch", "footprint", "tyre" ... free text, matched exactly.
@export var kind: StringName = &""
## What was hit: "wood", "metal", "flesh", "stone" ... Empty = any surface. See [DecalSurface] for how a surface gets its name.
@export var surface: StringName = &""
@export var weather := Weather.ANY
@export var style: DecalStyle
