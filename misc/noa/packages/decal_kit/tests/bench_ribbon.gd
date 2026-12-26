extends SceneTree
## Cost of the ribbons per physics step: four wheels at 15 m/s over flat ground, 1500 steps.
##   godot --headless --path misc/noa/packages/decal_kit -s tests/bench_ribbon.gd
## Prints the time of the ribbons' own _physics_process, in microseconds per step and per wheel (without the physics engine).

func _initialize() -> void:
	await process_frame
	var root3d := Node3D.new()
	root.add_child(root3d)
	var manager := DecalManager.new()
	manager.library = DecalExamples.library()
	manager.follow_surface_weather = false
	root3d.add_child(manager)
	var ground := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(4000, 1, 4000)
	shape.shape = box
	shape.position.y = -0.5
	ground.add_child(shape)
	root3d.add_child(ground)
	var car := Node3D.new()
	root3d.add_child(car)
	car.position.y = 0.3
	var ribbons: Array[DecalRibbon3D] = []
	for corner in [Vector3(-0.8, 0, -1.2), Vector3(0.8, 0, -1.2), Vector3(-0.8, 0, 1.2), Vector3(0.8, 0, 1.2)]:
		var ribbon := DecalRibbon3D.new()
		ribbon.position = corner
		ribbon.max_sections = 150
		car.add_child(ribbon)
		ribbons.append(ribbon)
	await physics_frame
	await physics_frame
	for ribbon in ribbons:
		ribbon.set_physics_process(false)
	var dt := 1.0 / 60.0
	var total := 0
	var steps := 1500
	var time := 0.0
	for i in range(steps):
		time += dt
		car.position.x = time * 15.0
		car.position.z = sin(time * 0.6) * 4.0
		var start := Time.get_ticks_usec()
		for ribbon in ribbons:
			ribbon._physics_process(dt)
		total += Time.get_ticks_usec() - start
	var sections := 0
	var rays := 0
	for ribbon in ribbons:
		sections += ribbon.get_section_count()
	print("ribbon step: %.1f us per wheel (%d steps, %d sections)" % [float(total) / steps / ribbons.size(), steps, sections])
	quit()
