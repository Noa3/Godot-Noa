@tool
class_name WindBinding
extends Resource
## Copies one value of the wind into a property of another node or resource each frame: for
## things that have their own wind setting and cannot read the global shader parameters (a cloud
## layer's [code]wind_speed[/code], a water body's wave direction, a particle system, ...).
##
## The result is [code]value * scale + offset[/code]. Set [member target] for a node (path relative
## to the [WindSystem]) or [member target_resource] for a resource.

enum Source {
	DIRECTION_VECTOR2,  ## Vector2 (x, z) the wind moves to, unit length.
	DIRECTION_VECTOR3,  ## Vector3 (x, 0, z) the wind moves to, unit length.
	BEARING_TO_DEGREES,  ## Compass bearing the wind blows towards in degrees: 0 = north (-z), 90 = east (+x).
	STRENGTH,  ## Strength ("wind feel", roughly m/s).
	TURBULENCE,
	GUSTINESS,
	GUST_SPEED,
}

@export var target: NodePath
@export var target_resource: Resource
@export var property: StringName
@export var source: Source = Source.STRENGTH
@export var scale := 1.0
@export var offset := 0.0


## Pushes the wind into the target. [param from] is the node the path is relative to.
func apply(from: Node, state: WindState) -> void:
	var obj: Object = target_resource
	if obj == null and not target.is_empty() and from != null:
		obj = from.get_node_or_null(target)
	if obj == null or property == &"" or not (property in obj):
		return
	match source:
		Source.DIRECTION_VECTOR2:
			obj.set(property, state.direction)
		Source.DIRECTION_VECTOR3:
			obj.set(property, state.direction3())
		Source.BEARING_TO_DEGREES:
			obj.set(property, state.bearing_to_degrees() * scale + offset)
		Source.STRENGTH:
			obj.set(property, state.strength * scale + offset)
		Source.TURBULENCE:
			obj.set(property, state.turbulence * scale + offset)
		Source.GUSTINESS:
			obj.set(property, state.gustiness * scale + offset)
		Source.GUST_SPEED:
			obj.set(property, state.gust_speed * scale + offset)
