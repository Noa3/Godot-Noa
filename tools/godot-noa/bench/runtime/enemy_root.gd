extends Node2D

var hp := 10
@onready var body: Sprite2D = $Body


func _ready() -> void:
	body.modulate = Color.WHITE
