class_name PhysicsUnits
extends RefCounted
## Unit conversion shared by the Physics Kit nodes.
##
## Godot 2D works in pixels, Unity in meters. The kit takes forces, speeds and densities in
## Unity's meter based units and converts them with the project setting
## "physics_kit/pixels_per_meter" (default 100, the same value Unity's Pixels Per Unit uses for
## sprites). Set it to 1 if your game already works in meters.

const SETTING := "physics_kit/pixels_per_meter"
const DEFAULT_PIXELS_PER_METER := 100.0


static func pixels_per_meter() -> float:
	return maxf(float(ProjectSettings.get_setting(SETTING, DEFAULT_PIXELS_PER_METER)), 0.0001)


## The world's gravity in pixels per second squared, pointing down (the direction objects fall).
static func gravity(world: World2D = null) -> Vector2:
	if world != null:
		var space := world.space
		var g: float = PhysicsServer2D.area_get_param(space, PhysicsServer2D.AREA_PARAM_GRAVITY)
		var v: Vector2 = PhysicsServer2D.area_get_param(space, PhysicsServer2D.AREA_PARAM_GRAVITY_VECTOR)
		return v * g
	return (ProjectSettings.get_setting("physics/2d/default_gravity_vector", Vector2.DOWN) as Vector2) * float(ProjectSettings.get_setting("physics/2d/default_gravity", 980.0))
