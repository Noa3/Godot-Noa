extends Node
# Small script with a mix of typed and untyped code, used to sanity check
# `--gdscript-typing-report`: the report must show some dynamic calls here.

var typed_value: int = 0
var untyped_value = 0


func typed_function(p_other: Node2D) -> void:
	typed_value += 1
	p_other.position = Vector2.ONE


func untyped_function(p_other):
	untyped_value += 1
	p_other.position = Vector2.ONE
	return p_other.get_child_count()
