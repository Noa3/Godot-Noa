@tool
class_name FluidDrain2D
extends FluidCollider2D
## A place where the liquid disappears (2D). Same shapes as FluidCollider2D.


func _init() -> void:
	role = Role.DRAIN
	shape = Shape.RECTANGLE
	rect_size = Vector2(48.0, 12.0)
