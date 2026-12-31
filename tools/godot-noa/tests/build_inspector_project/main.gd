extends Node2D

# Refers to a texture by preload: the inspector should count the script as a user of it.
const RAW := preload("res://tex_raw.png")

func _ready() -> void:
	print("hello", RAW)
