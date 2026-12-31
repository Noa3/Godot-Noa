extends SceneTree
## Quits while the caustics are being computed and drawn, and prints what the engine reports about left-over resources.
##   godot --path . --rendering-method forward_plus -s tests/quit_midway.gd

func _initialize() -> void:
	var scene := Node3D.new()
	root.add_child(scene)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-55, 30, 0)
	scene.add_child(sun)
	var cam := Camera3D.new()
	scene.add_child(cam)
	cam.look_at_from_position(Vector3(0, 9, 14), Vector3(0, -3, 0))
	var water := ClassDB.instantiate("BBWater") as Node3D
	scene.add_child(water)
	var c := WaterCaustics3D.new()
	c.quality = WaterCaustics3D.Quality.ULTRA
	water.add_child(c)
	for i in 40:
		await process_frame
	print("quitting while ", c.get_gpu().updates, " updates have run, status ", c.status)
	quit(0)
