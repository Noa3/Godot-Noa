extends CharacterBody2D
## Platformer movement for the sample scene. A / D or left / right to move, Space or W to jump.
## The character squashes and stretches a little, which makes jumping and landing feel better.

const SPEED := 460.0
const JUMP_VELOCITY := -820.0

var gravity: float = ProjectSettings.get_setting("physics/2d/default_gravity")
var _was_on_floor := true
var _facing := 1.0
var _squash := 0.0

@onready var visual: Node2D = $Visual


func _physics_process(delta: float) -> void:
	if not is_on_floor():
		velocity.y += gravity * 1.15 * delta
	var jump := Input.is_physical_key_pressed(KEY_SPACE) or Input.is_physical_key_pressed(KEY_W) or Input.is_physical_key_pressed(KEY_UP)
	if jump and is_on_floor():
		velocity.y = JUMP_VELOCITY
	var direction := 0.0
	if Input.is_physical_key_pressed(KEY_A) or Input.is_physical_key_pressed(KEY_LEFT):
		direction -= 1.0
	if Input.is_physical_key_pressed(KEY_D) or Input.is_physical_key_pressed(KEY_RIGHT):
		direction += 1.0
	velocity.x = move_toward(velocity.x, direction * SPEED, SPEED * 9.0 * delta)
	move_and_slide()

	if direction != 0.0:
		_facing = signf(direction)
	# Stretched while moving up or down, squashed when landing.
	var target := clampf(absf(velocity.y) / 2200.0, 0.0, 0.25)
	if is_on_floor() and not _was_on_floor:
		_squash = -0.3
	_squash = lerpf(_squash, target, 12.0 * delta)
	visual.scale = Vector2(_facing * (1.0 - _squash * 0.6), 1.0 + _squash)
	_was_on_floor = is_on_floor()
