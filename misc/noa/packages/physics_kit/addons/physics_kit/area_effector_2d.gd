@tool
class_name AreaEffector2D
extends Effector2D
## Pushes the bodies inside the area in one direction, like Unity's AreaEffector2D (wind tunnel,
## conveyor air, a current).
##
## Angles use Godot's 2D convention: 0 = +x (right), 90 = +y (down on the screen), in degrees.
## Unity's angle runs counter-clockwise with y up, so a Unity value a becomes -a here.

## Direction of the force, in degrees.
@export_range(-360.0, 360.0, 0.5, "degrees") var force_angle := 0.0
## Strength of the force in Unity units (newtons with 1 mass unit = 1 kg and 1 m = pixels_per_meter px).
@export var force_magnitude := 10.0
## Random +/- added to the magnitude every frame.
@export var force_variation := 0.0
## Linear drag inside the area: force = -drag * velocity.
@export var drag := 0.0
## Angular drag inside the area: torque = -angular_drag * angular velocity.
@export var angular_drag := 0.0
## If true the force is applied at the body's center of mass (no spin), else at its origin.
@export var apply_at_center_of_mass := true


func _affect(body: RigidBody2D, _delta: float) -> void:
	var ppm := PhysicsUnits.pixels_per_meter()
	var direction := Vector2.RIGHT.rotated(deg_to_rad(force_angle) + global_rotation)
	var force := direction * _varied(force_magnitude, force_variation) * ppm
	force -= body.linear_velocity * drag
	if apply_at_center_of_mass:
		body.apply_central_force(force)
	else:
		body.apply_force(force, Vector2.ZERO)
	if angular_drag != 0.0:
		body.apply_torque(-body.angular_velocity * angular_drag)
