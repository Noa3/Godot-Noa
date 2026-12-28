@tool
class_name TargetJoint2D
extends Node2D
## Pulls a point of a body towards a target position with a spring, like Unity's TargetJoint2D
## (drag a body with the mouse, make a body follow a moving point).
##
## The spring is critically damped by default and never pulls with more than [member max_force].
## Move [member target] from your code every frame (for example to the mouse position).

## The body that is pulled.
@export var body: NodePath
## Point on the body, in its local space, that is pulled to the target.
@export var anchor := Vector2.ZERO
## World position the anchor is pulled to, in pixels.
@export var target := Vector2.ZERO
## Strongest pull in Unity units (newton); very large = unlimited.
@export var max_force := 10000.0
## How fast the body follows: spring frequency in hertz. Higher = tighter.
@export_range(0.1, 60.0, 0.1, "suffix:Hz") var frequency := 5.0
## 0 = oscillates, 1 = no overshoot.
@export_range(0.0, 2.0, 0.01) var damping_ratio := 1.0
## Turn the pull off without removing the node.
@export var enabled := true

var _body: RigidBody2D


func _ready() -> void:
	_body = get_node_or_null(body) as RigidBody2D


func _physics_process(_delta: float) -> void:
	if Engine.is_editor_hint() or not enabled:
		return
	if _body == null:
		_body = get_node_or_null(body) as RigidBody2D
		if _body == null:
			return
	var ppm := PhysicsUnits.pixels_per_meter()
	var offset := _body.global_transform.basis_xform(anchor)
	var point := _body.global_position + offset
	var velocity := _body.linear_velocity + Vector2(-_body.angular_velocity * offset.y, _body.angular_velocity * offset.x)
	var omega := TAU * frequency
	var mass := _body.mass
	var force := (target - point) * mass * omega * omega - velocity * 2.0 * mass * damping_ratio * omega
	force = force.limit_length(max_force * ppm)
	_body.apply_force(force, offset)
