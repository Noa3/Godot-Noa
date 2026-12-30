extends Node2D

# Paths that are kept in a variable are written as text here, so Leave Out keeps what they name.
var items := [{path = "res://picker/a.tres"}]

func pick(index: int) -> Resource:
	return load(items[index].path)

func _ready() -> void:
	pass
