extends Control
## Main scene. It references many ".slow" files (see slow_loader.gd), so loading it takes seconds.

@export var parts: Array[Resource] = []


func _ready() -> void:
	printerr("PROBE main _ready at %d ms, %d slow parts" % [Time.get_ticks_msec(), parts.size()])
	var quit_after := OS.get_environment("BOOT_SPLASH_QUIT_AFTER_MSEC")
	if quit_after != "":
		await get_tree().create_timer(quit_after.to_float() / 1000.0).timeout
		get_tree().quit()
