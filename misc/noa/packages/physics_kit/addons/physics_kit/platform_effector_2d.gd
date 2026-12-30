@tool
class_name PlatformEffector2D
extends StaticBody2D
## A one-way platform: bodies pass through from below and land on top, like Unity's
## PlatformEffector2D. Add CollisionShape2D children as for any StaticBody2D.
##
## "Top" is the node's local -y axis (up when the node is not rotated). The surface arc of
## Unity's effector is not supported (Godot's one-way shapes always use a half plane).

## Collision margin in pixels: how far a body may sink into the platform before it counts as
## standing on it. A bit more than 0 stops fast bodies from being pushed through.
@export_range(0.0, 32.0, 0.1, "suffix:px") var margin := 1.0
## Turn the one-way behavior off (the platform becomes solid).
@export var one_way := true:
	set(value):
		one_way = value
		_apply()


func _ready() -> void:
	_apply()
	child_entered_tree.connect(func(_node: Node) -> void: _apply.call_deferred())


func _apply() -> void:
	for child in get_children():
		var cs := child as CollisionShape2D
		if cs != null:
			cs.one_way_collision = one_way
			cs.one_way_collision_margin = margin
			# The default direction (0, 1) lets bodies in from below and carries them from above.
			cs.one_way_collision_direction = Vector2(0, 1)
