extends CharacterBody2D
## Simple platformer movement for the sample scene. A / D or left / right to move, Space or W to jump.

const SPEED := 420.0
const JUMP_VELOCITY := -760.0

var gravity: float = ProjectSettings.get_setting("physics/2d/default_gravity")


func _physics_process(delta: float) -> void:
	if not is_on_floor():
		velocity.y += gravity * delta
	var jump := Input.is_physical_key_pressed(KEY_SPACE) or Input.is_physical_key_pressed(KEY_W) or Input.is_physical_key_pressed(KEY_UP)
	if jump and is_on_floor():
		velocity.y = JUMP_VELOCITY
	var direction := 0.0
	if Input.is_physical_key_pressed(KEY_A) or Input.is_physical_key_pressed(KEY_LEFT):
		direction -= 1.0
	if Input.is_physical_key_pressed(KEY_D) or Input.is_physical_key_pressed(KEY_RIGHT):
		direction += 1.0
	velocity.x = move_toward(velocity.x, direction * SPEED, SPEED * 8.0 * delta)
	move_and_slide()
