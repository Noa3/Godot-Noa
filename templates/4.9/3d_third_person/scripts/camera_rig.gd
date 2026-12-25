extends Node3D
## Orbit camera for the third person character.
## Mouse or right stick turns the camera. A SpringArm3D below this node pulls the camera in
## when a wall is in the way, so the view is never blocked.

@export var mouse_sensitivity := 0.0025
@export var stick_sensitivity := 3.0
@export var min_pitch := -70.0   ## Degrees. Negative is looking down.
@export var max_pitch := 50.0

@onready var _spring_arm: SpringArm3D = $SpringArm3D

var _pitch := -15.0


func _ready() -> void:
	# The camera must not collide with the player itself.
	_spring_arm.add_excluded_object(get_parent().get_rid())
	_spring_arm.rotation_degrees.x = _pitch
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func _unhandled_input(event: InputEvent) -> void:
	var motion := event as InputEventMouseMotion
	if motion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		_turn(-motion.relative.x * mouse_sensitivity, -motion.relative.y * mouse_sensitivity)


func _process(delta: float) -> void:
	var stick := Input.get_vector("look_left", "look_right", "look_up", "look_down")
	if stick != Vector2.ZERO:
		_turn(-stick.x * stick_sensitivity * delta, -stick.y * stick_sensitivity * delta)


func _turn(yaw: float, pitch: float) -> void:
	rotate_y(yaw)
	_pitch = clampf(_pitch + rad_to_deg(pitch), min_pitch, max_pitch)
	_spring_arm.rotation_degrees.x = _pitch
