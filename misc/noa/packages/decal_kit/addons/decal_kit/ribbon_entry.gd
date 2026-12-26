@tool
class_name RibbonEntry
extends Resource
## A line of a [DecalLibrary] for ribbons: for this kind of mark on this surface in this weather, use this style.

@export var kind: StringName = &""
@export var surface: StringName = &""
@export var weather := DecalEntry.Weather.ANY
@export var style: RibbonStyle
