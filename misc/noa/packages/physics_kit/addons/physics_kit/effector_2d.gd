@tool
class_name Effector2D
extends Area2D
## Base class of the area based effectors (AreaEffector2D, PointEffector2D, BuoyancyEffector2D).
## Every physics frame it calls [method _affect] for each RigidBody2D that overlaps the area.
## Give the node one or more CollisionShape2D children like any Area2D.

## Only bodies on these layers are affected (the area's own collision mask decides what it
## detects; this is an extra filter, 0 = no filter).
@export_flags_2d_physics var affected_layers := 0
## Switch the effect off without removing the node.
@export var enabled := true


func _ready() -> void:
	monitoring = true


func _physics_process(delta: float) -> void:
	if Engine.is_editor_hint() or not enabled:
		return
	for body in get_overlapping_bodies():
		var rigid := body as RigidBody2D
		if rigid == null or rigid.freeze:
			continue
		if affected_layers != 0 and (rigid.collision_layer & affected_layers) == 0:
			continue
		_affect(rigid, delta)


## Override in the subclass.
func _affect(_body: RigidBody2D, _delta: float) -> void:
	pass


## A random factor so that a "variation" of v gives magnitude + randf_range(-v, v).
func _varied(magnitude: float, variation: float) -> float:
	if variation <= 0.0:
		return magnitude
	return magnitude + randf_range(-variation, variation)
