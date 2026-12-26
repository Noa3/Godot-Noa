@tool
class_name SurfaceEffector2D
extends StaticBody2D
## A conveyor belt: bodies that touch this body are carried along its surface, like Unity's
## SurfaceEffector2D. Add CollisionShape2D children as for any StaticBody2D.
##
## The belt moves along the node's local +x axis, so rotating the node turns the belt.

## Speed of the belt in meters per second (negative runs it backwards).
@export var speed := 2.0:
	set(value):
		speed = value
		_apply()
## Random +/- added to the speed once when the node enters the tree.
@export var speed_variation := 0.0


func _ready() -> void:
	if speed_variation > 0.0 and not Engine.is_editor_hint():
		speed += randf_range(-speed_variation, speed_variation)
	_apply()


func _notification(what: int) -> void:
	if what == NOTIFICATION_TRANSFORM_CHANGED or what == NOTIFICATION_ENTER_TREE:
		_apply()


func _apply() -> void:
	if not is_inside_tree():
		return
	set_notify_transform(true)
	constant_linear_velocity = Vector2.RIGHT.rotated(global_rotation) * speed * PhysicsUnits.pixels_per_meter()
