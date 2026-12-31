@tool
class_name FluidDrain3D
extends FluidCollider3D
## A place where the liquid disappears: a plughole, a pipe, a river mouth. Same shapes as FluidCollider3D.


func _init() -> void:
	role = Role.DRAIN
	shape = Shape.BOX
	box_size = Vector3(0.2, 0.05, 0.2)
