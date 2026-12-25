extends Area2D
## Spikes and other dangers: whoever touches them is sent back to the last flag.


func _ready() -> void:
	body_entered.connect(_on_body_entered)


func _on_body_entered(body: Node2D) -> void:
	if body.has_method("die"):
		# Wait a moment: physics must not be changed while it is still being processed.
		body.call_deferred("die")
