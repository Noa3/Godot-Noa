extends "res://tests/shore.gd"
## Closes the program while the shore tracers are running: must exit cleanly, without leak warnings.
func _initialize() -> void:
	Engine.max_physics_steps_per_frame = 1
	var s: Dictionary = make_scene(0.5, WaterShore3D.Quality.HIGH)
	await wait_frames(150)
	print("quitting while ", s["shore"].get_gpu().updates, " updates have run, status ", s["shore"].status)
	quit()
