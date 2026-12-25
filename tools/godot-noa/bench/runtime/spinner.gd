extends Node2D
# Typical small gameplay script: a bit of per-frame math.

var speed := 1.0


func _process(delta: float) -> void:
	rotation += speed * delta
	position.x += sin(rotation) * delta
