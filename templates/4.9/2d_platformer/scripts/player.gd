extends CharacterBody2D
## Platformer character.
## Move: A / D / arrow keys / left stick. Jump: Space / W / Up / A button.
## Hold the jump button for a high jump, tap it for a short hop.

@export var speed := 480.0
@export var acceleration := 3600.0
@export var friction := 4200.0
@export var jump_velocity := -820.0
@export var gravity_scale := 1.15
@export var coyote_time := 0.1        ## You can still jump this long after walking off an edge.
@export var jump_buffer_time := 0.12  ## A jump pressed just before landing still counts.
@export var jump_cut := 0.45          ## Letting go of jump early multiplies the upward speed by this.

@onready var visual: Node2D = $Visual

var _gravity: float = ProjectSettings.get_setting("physics/2d/default_gravity")
var _spawn_position: Vector2
var _coyote := 0.0
var _jump_buffer := 0.0
var _was_on_floor := true
var _facing := 1.0
var _squash := 0.0


func _ready() -> void:
	_spawn_position = global_position


func _physics_process(delta: float) -> void:
	# Gravity, and a short grace period after leaving the ground.
	if is_on_floor():
		_coyote = coyote_time
	else:
		_coyote -= delta
		velocity.y += _gravity * gravity_scale * delta

	# Jump, with a small buffer so that the button feels forgiving.
	if Input.is_action_just_pressed("jump"):
		_jump_buffer = jump_buffer_time
	else:
		_jump_buffer -= delta
	if _jump_buffer > 0.0 and _coyote > 0.0:
		velocity.y = jump_velocity
		_jump_buffer = 0.0
		_coyote = 0.0
	if Input.is_action_just_released("jump") and velocity.y < 0.0:
		velocity.y *= jump_cut

	# Run: speed up in the pressed direction, slow down when nothing is pressed.
	var direction := Input.get_axis("move_left", "move_right")
	if direction != 0.0:
		velocity.x = move_toward(velocity.x, direction * speed, acceleration * delta)
		_facing = signf(direction)
	else:
		velocity.x = move_toward(velocity.x, 0.0, friction * delta)

	move_and_slide()
	_animate(delta)

	# Fell into a gap: back to the last flag.
	if global_position.y > 1400.0:
		die()


## Called by spikes and when falling down. Moves the character to the last flag.
func die() -> void:
	global_position = _spawn_position
	velocity = Vector2.ZERO


## Called by the flags. The character comes back here after dying.
func set_checkpoint(position_in_world: Vector2) -> void:
	_spawn_position = position_in_world


# Stretch the figure while it moves up or down and squash it when it lands.
func _animate(delta: float) -> void:
	var target := clampf(absf(velocity.y) / 2200.0, 0.0, 0.25)
	if is_on_floor() and not _was_on_floor:
		_squash = -0.3
	_squash = lerpf(_squash, target, 12.0 * delta)
	visual.scale = Vector2(_facing * (1.0 - _squash * 0.6), 1.0 + _squash)
	_was_on_floor = is_on_floor()
