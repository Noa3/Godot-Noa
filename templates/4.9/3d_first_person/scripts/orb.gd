extends Area3D
## A collectible. It floats, spins and disappears when the player touches it.
## The UI counts the orbs: every orb is in the group "orbs" and sends the signal below.

signal collected

var _start_y := 0.0
var _time := 0.0


func _ready() -> void:
	_start_y = position.y
	_time = randf() * TAU
	body_entered.connect(_on_body_entered)


func _process(delta: float) -> void:
	_time += delta
	rotate_y(delta * 1.5)
	position.y = _start_y + sin(_time * 2.0) * 0.15


func _on_body_entered(body: Node3D) -> void:
	if body is CharacterBody3D:
		collected.emit()
		queue_free()
