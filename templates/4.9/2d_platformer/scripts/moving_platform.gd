extends AnimatableBody2D
## A platform that moves back and forth and carries the player with it.
## Change "distance" and "duration" in the Inspector.

@export var distance := Vector2(400, 0)
@export var duration := 2.5   ## Seconds for one way.


func _ready() -> void:
	var tween := create_tween().set_loops()
	tween.tween_property(self, "position", position + distance, duration).set_trans(Tween.TRANS_SINE).set_ease(Tween.EASE_IN_OUT)
	tween.tween_property(self, "position", position, duration).set_trans(Tween.TRANS_SINE).set_ease(Tween.EASE_IN_OUT)
