extends CharacterBody3D
## Third person character.
## Move: W A S D / arrow keys / left stick. Jump: Space / A button. Sprint: Shift / left stick click.
## The camera is a child node ("CameraPivot"), see camera_rig.gd.

@export var walk_speed := 4.5
@export var sprint_speed := 8.0
@export var jump_velocity := 7.0
@export var acceleration := 16.0   ## How fast the character reaches its speed (higher is snappier).
@export var turn_speed := 12.0     ## How fast the figure turns towards the direction it walks.
@export var gravity_scale := 2.0   ## Stronger gravity feels better for jumping than the real one.
@export var coyote_time := 0.12    ## You can still jump this long after walking off an edge.

@onready var model: Node3D = $Model
@onready var camera_pivot: Node3D = $CameraPivot

var _gravity: float = ProjectSettings.get_setting("physics/3d/default_gravity")
var _spawn_position: Vector3
var _coyote := 0.0
var _walk_phase := 0.0


func _ready() -> void:
	_spawn_position = global_position


func _physics_process(delta: float) -> void:
	# Gravity, and a short grace period after leaving the ground.
	if is_on_floor():
		_coyote = coyote_time
	else:
		_coyote -= delta
		velocity.y -= _gravity * gravity_scale * delta

	if Input.is_action_just_pressed("jump") and _coyote > 0.0:
		velocity.y = jump_velocity
		_coyote = 0.0

	# "Forward" is where the camera looks, so we only use the camera's turn around the up axis.
	var input := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
	var camera_yaw := Basis(Vector3.UP, camera_pivot.global_rotation.y)
	var direction := camera_yaw * Vector3(input.x, 0.0, input.y)

	var speed := sprint_speed if Input.is_action_pressed("sprint") else walk_speed
	var target := direction * speed
	velocity.x = move_toward(velocity.x, target.x, acceleration * delta)
	velocity.z = move_toward(velocity.z, target.z, acceleration * delta)

	# Turn the figure (not the camera) towards the direction of travel.
	if direction.length() > 0.1:
		var target_yaw := atan2(-direction.x, -direction.z)
		model.rotation.y = lerp_angle(model.rotation.y, target_yaw, turn_speed * delta)

	move_and_slide()
	_animate(delta)

	# Fell off the world: start again.
	if global_position.y < -20.0:
		global_position = _spawn_position
		velocity = Vector3.ZERO


## Swings arms and legs while walking. A real game would use an AnimationPlayer or AnimationTree here.
func _animate(delta: float) -> void:
	var horizontal_speed := Vector2(velocity.x, velocity.z).length()
	_walk_phase += horizontal_speed * delta * 1.8
	var swing := sin(_walk_phase) * 0.9 * clampf(horizontal_speed / walk_speed, 0.0, 1.4)
	if not is_on_floor():
		swing = 0.0
	$Model/LegL.rotation.x = swing
	$Model/LegR.rotation.x = -swing
	var arm_swing := -swing
	var arm_raise := 0.0 if is_on_floor() else 2.4  # arms up while in the air
	$Model/ArmL.rotation.x = arm_swing - arm_raise
	$Model/ArmR.rotation.x = -arm_swing - arm_raise
