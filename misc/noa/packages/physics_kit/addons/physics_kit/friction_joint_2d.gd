@tool
class_name FrictionJoint2D
extends Node2D
## Slows the relative movement of two bodies (or of one body against the world) like dry
## friction, like Unity's FrictionJoint2D: top-down objects that should come to rest on their own.
##
## The slowing never exceeds [member max_force] and [member max_torque], so a strong push still
## moves the body.

## First body.
@export var node_a: NodePath
## Second body. Empty = friction against the world.
@export var node_b: NodePath
## Strongest slowing force in Unity units (newton).
@export var max_force := 1.0
## Strongest slowing torque.
@export var max_torque := 1.0
## Turn the friction off without removing the node.
@export var enabled := true

var _a: RigidBody2D
var _b: RigidBody2D


func _ready() -> void:
	_a = get_node_or_null(node_a) as RigidBody2D
	_b = get_node_or_null(node_b) as RigidBody2D


func _physics_process(delta: float) -> void:
	if Engine.is_editor_hint() or not enabled or delta <= 0.0:
		return
	if _a == null:
		_a = get_node_or_null(node_a) as RigidBody2D
		_b = get_node_or_null(node_b) as RigidBody2D
		if _a == null:
			return
	var ppm := PhysicsUnits.pixels_per_meter()
	var other_velocity := _b.linear_velocity if _b != null else Vector2.ZERO
	var relative := _a.linear_velocity - other_velocity
	if relative.length_squared() > 0.0:
		var inv_mass := 1.0 / _a.mass + (1.0 / _b.mass if _b != null else 0.0)
		# The force that would stop the relative movement within this step, capped at max_force.
		var stop_force := relative.length() / (delta * inv_mass)
		var force := relative.normalized() * minf(stop_force, max_force * ppm)
		_a.apply_central_force(-force)
		if _b != null:
			_b.apply_central_force(force)
	var other_spin := _b.angular_velocity if _b != null else 0.0
	var relative_spin := _a.angular_velocity - other_spin
	if absf(relative_spin) > 0.0:
		var inertia_a := PhysicsServer2D.body_get_param(_a.get_rid(), PhysicsServer2D.BODY_PARAM_INERTIA)
		var torque := signf(relative_spin) * minf(absf(relative_spin) * float(inertia_a) / delta, max_torque * ppm * ppm)
		_a.apply_torque(-torque)
		if _b != null:
			_b.apply_torque(torque)
