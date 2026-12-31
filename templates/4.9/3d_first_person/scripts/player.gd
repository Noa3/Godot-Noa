extends CharacterBody3D
## First person character.
## Move: W A S D / arrow keys / left stick. Look: mouse / right stick. Jump: Space / A button.
## Sprint: Shift / left stick click. Flashlight: F / Y button.

@export var walk_speed := 4.0
@export var sprint_speed := 7.0
@export var jump_velocity := 6.5
@export var acceleration := 14.0
@export var gravity_scale := 2.0   ## Stronger gravity feels better for jumping than the real one.
@export var coyote_time := 0.1     ## You can still jump this long after walking off an edge.
@export var mouse_sensitivity := 0.0022
@export var stick_sensitivity := 3.0
@export var bob_amount := 0.04     ## How much the view bobs while walking. Set to 0 to turn it off.

@onready var head: Node3D = $Head
@onready var flashlight: SpotLight3D = $Head/Camera3D/Flashlight

var _gravity: float = ProjectSettings.get_setting("physics/3d/default_gravity")
var _spawn_position: Vector3
var _coyote := 0.0
var _pitch := 0.0
var _bob_time := 0.0
var _head_height := 0.0


func _ready() -> void:
	_spawn_position = global_position
	_head_height = head.position.y
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func _unhandled_input(event: InputEvent) -> void:
	var motion := event as InputEventMouseMotion
	if motion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		_look(-motion.relative.x * mouse_sensitivity, -motion.relative.y * mouse_sensitivity)
	if event.is_action_pressed("flashlight"):
		flashlight.visible = not flashlight.visible


func _look(yaw: float, pitch: float) -> void:
	# Turning left and right turns the whole body, looking up and down only tilts the head.
	rotate_y(yaw)
	_pitch = clampf(_pitch + pitch, deg_to_rad(-89.0), deg_to_rad(89.0))
	head.rotation.x = _pitch


func _physics_process(delta: float) -> void:
	var stick := Input.get_vector("look_left", "look_right", "look_up", "look_down")
	if stick != Vector2.ZERO:
		_look(-stick.x * stick_sensitivity * delta, -stick.y * stick_sensitivity * delta)

	if is_on_floor():
		_coyote = coyote_time
	else:
		_coyote -= delta
		velocity.y -= _gravity * gravity_scale * delta

	if Input.is_action_just_pressed("jump") and _coyote > 0.0:
		velocity.y = jump_velocity
		_coyote = 0.0

	# Movement is relative to where the body faces.
	var input := Input.get_vector("move_left", "move_right", "move_forward", "move_back")
	var direction := transform.basis * Vector3(input.x, 0.0, input.y)
	var speed := sprint_speed if Input.is_action_pressed("sprint") else walk_speed
	var target := direction * speed
	velocity.x = move_toward(velocity.x, target.x, acceleration * delta)
	velocity.z = move_toward(velocity.z, target.z, acceleration * delta)

	move_and_slide()
	_head_bob(delta)

	# Fell off the world: start again.
	if global_position.y < -20.0:
		global_position = _spawn_position
		velocity = Vector3.ZERO


func _head_bob(delta: float) -> void:
	var horizontal_speed := Vector2(velocity.x, velocity.z).length()
	if is_on_floor() and horizontal_speed > 0.5:
		_bob_time += delta * horizontal_speed * 2.2
		head.position.y = _head_height + sin(_bob_time) * bob_amount
	else:
		head.position.y = lerpf(head.position.y, _head_height, 10.0 * delta)
