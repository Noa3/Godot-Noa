extends Area2D
## The flag at the end of the level. ui.gd shows the end message when it is touched.

signal reached


func _ready() -> void:
	body_entered.connect(_on_body_entered)


func _on_body_entered(body: Node2D) -> void:
	if body is CharacterBody2D:
		reached.emit()
		$Cloth.color = Color(1.0, 0.8, 0.2)
		$Cloth.modulate = Color(1.6, 1.6, 1.6)
