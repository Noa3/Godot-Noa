@tool
class_name FixedJoint2D
extends Node2D
## Welds two bodies together, like Unity's FixedJoint2D: no relative movement and no relative
## rotation. Godot's built-in pin joint only fixes a point, so this node uses two pin joints a
## little apart, which also fixes the rotation.
##
## Put the node on the weld point. [member span] is the distance of the two pins; the larger it
## is, the stiffer the weld against twisting. It works best with the project setting
## physics/2d/solver/stable_joints switched on.

## First body.
@export var node_a: NodePath
## Second body. Empty = welded to the world.
@export var node_b: NodePath
## Distance of the two pins in pixels, along the node's x axis.
@export_range(1.0, 1000.0, 1.0, "or_greater", "suffix:px") var span := 40.0
## Let the two bodies collide with each other.
@export var collide_connected := false


func _ready() -> void:
	if Engine.is_editor_hint():
		return
	_build.call_deferred()


func _build() -> void:
	var a := get_node_or_null(node_a) as PhysicsBody2D
	var b := get_node_or_null(node_b) as PhysicsBody2D
	if a == null:
		push_warning("FixedJoint2D '%s': node_a is not a physics body." % name)
		return
	var along := Vector2.RIGHT.rotated(global_rotation) * span * 0.5
	for sign_value in [-1.0, 1.0]:
		var pin := PinJoint2D.new()
		pin.name = "Pin%s" % ("A" if sign_value < 0.0 else "B")
		pin.top_level = true
		pin.disable_collision = not collide_connected
		add_child(pin)
		pin.global_position = global_position + along * sign_value
		pin.node_a = pin.get_path_to(a)
		if b != null:
			pin.node_b = pin.get_path_to(b)
