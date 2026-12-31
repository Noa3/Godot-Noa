extends Node

var acquired := 0
var released := 0

func _pool_acquire() -> void:
	acquired += 1

func _pool_release() -> void:
	released += 1
