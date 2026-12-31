extends Area2D
## A flag. When the player touches it, it lights up and becomes the new place to restart from.

@onready var cloth: Polygon2D = $Cloth


func _ready() -> void:
	body_entered.connect(_on_body_entered)


func _on_body_entered(body: Node2D) -> void:
	if body.has_method("set_checkpoint"):
		body.set_checkpoint(global_position + Vector2(0, -40))
		cloth.color = Color(0.3, 0.95, 0.5)
		cloth.modulate = Color(1.6, 1.6, 1.6)  # a value above 1 makes it glow
