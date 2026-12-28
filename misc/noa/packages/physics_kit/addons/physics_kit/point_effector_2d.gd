@tool
class_name PointEffector2D
extends Effector2D
## Pushes bodies away from (or pulls them towards) the center of the area, like Unity's
## PointEffector2D (explosion, gravity well, magnet).
##
## A positive magnitude pushes away, a negative one attracts. This is how Unity's effector
## behaves as far as we know; Unity's public documentation does not state the sign, so check it
## with one Unity test scene if it matters for your game.

enum ForceMode {
	CONSTANT, ## The force does not depend on the distance.
	INVERSE_LINEAR, ## The force falls off with distance (1 / d).
	INVERSE_SQUARED, ## The force falls off with distance squared (1 / d^2).
}

## Strength of the force in Unity units (see AreaEffector2D). Positive pushes away, negative attracts.
@export var force_magnitude := 10.0
## Random +/- added to the magnitude every frame.
@export var force_variation := 0.0
## How the force changes with the distance.
@export var force_mode := ForceMode.CONSTANT
## Distance (in meters) is multiplied by this before the fall-off is applied.
@export var distance_scale := 1.0
## Linear drag inside the area: force = -drag * velocity.
@export var drag := 0.0
## Angular drag inside the area.
@export var angular_drag := 0.0


func _affect(body: RigidBody2D, _delta: float) -> void:
	var ppm := PhysicsUnits.pixels_per_meter()
	var to_center := global_position - body.global_position
	var distance_m := to_center.length() / ppm * distance_scale
	if distance_m <= 0.0001:
		return
	var strength := _varied(force_magnitude, force_variation)
	match force_mode:
		ForceMode.INVERSE_LINEAR:
			strength /= maxf(distance_m, 0.01)
		ForceMode.INVERSE_SQUARED:
			strength /= maxf(distance_m * distance_m, 0.0001)
	# to_center points at the effector; a positive strength pushes the other way.
	var force := -to_center.normalized() * strength * ppm
	force -= body.linear_velocity * drag
	body.apply_central_force(force)
	if angular_drag != 0.0:
		body.apply_torque(-body.angular_velocity * angular_drag)
