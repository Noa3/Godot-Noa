extends Node
# The scene that gets replaced. The measuring node lives under the root so it survives the scene change.

func _ready() -> void:
	var r: Node = load("res://main.gd").new()
	r.scene_node = self
	get_tree().root.add_child.call_deferred(r)
