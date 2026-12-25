extends Area2D
## A collectible gem. It bobs up and down and disappears when the player touches it.
## All gems are in the group "gems"; ui.gd counts them through the signal below.

signal collected

var _start_y := 0.0
var _time := 0.0


func _ready() -> void:
	_start_y = position.y
	_time = randf() * TAU
	body_entered.connect(_on_body_entered)


func _process(delta: float) -> void:
	_time += delta
	position.y = _start_y + sin(_time * 3.0) * 6.0


func _on_body_entered(body: Node2D) -> void:
	if body is CharacterBody2D:
		collected.emit()
		queue_free()
