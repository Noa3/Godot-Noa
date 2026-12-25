extends Camera3D
## Free camera for the sample scene. Hold the right mouse button to look around.

@export var speed := 6.0
@export var boost := 3.0
@export var mouse_sensitivity := 0.003


func _unhandled_input(event: InputEvent) -> void:
	var motion := event as InputEventMouseMotion
	if motion and Input.is_mouse_button_pressed(MOUSE_BUTTON_RIGHT):
		rotation.y -= motion.relative.x * mouse_sensitivity
		rotation.x = clampf(rotation.x - motion.relative.y * mouse_sensitivity, -1.5, 1.5)


func _process(delta: float) -> void:
	var direction := Vector3.ZERO
	if Input.is_physical_key_pressed(KEY_W):
		direction -= global_transform.basis.z
	if Input.is_physical_key_pressed(KEY_S):
		direction += global_transform.basis.z
	if Input.is_physical_key_pressed(KEY_A):
		direction -= global_transform.basis.x
	if Input.is_physical_key_pressed(KEY_D):
		direction += global_transform.basis.x
	if Input.is_physical_key_pressed(KEY_E):
		direction += Vector3.UP
	if Input.is_physical_key_pressed(KEY_Q):
		direction += Vector3.DOWN
	var factor := speed * (boost if Input.is_physical_key_pressed(KEY_SHIFT) else 1.0)
	global_position += direction.normalized() * factor * delta
