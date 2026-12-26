extends Node3D
# The scene ShaderWarmupScreen opens when it is done.
func _ready() -> void:
	print("SCREEN next scene opened, ticks_s=", Time.get_ticks_msec() / 1000.0)
	get_tree().quit()
