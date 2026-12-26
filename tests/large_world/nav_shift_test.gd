extends SceneTree
# Checks a NavigationAgent3D that is walking while the world is shifted by a FloatingOrigin: it must keep going
# to its target. Run: godot --headless --path tests/large_world -s nav_shift_test.gd   (exit code 0 = all good)

const BASE := 1500.0

var failures := 0

func check(ok: bool, text: String) -> void:
	print(("ok   " if ok else "FAIL ") + text)
	if not ok:
		failures += 1

func _initialize() -> void:
	await _run(true)
	await _run(false)
	print("")
	print("%d failure(s)" % failures)
	quit(1 if failures > 0 else 0)

func _run(do_shift: bool) -> void:
	var world := Node3D.new()
	world.name = "World"
	root.add_child(world)
	var origin := FloatingOrigin.new()
	origin.enabled = false
	world.add_child(origin)
	var region := NavigationRegion3D.new()
	var nm := NavigationMesh.new()
	nm.vertices = PackedVector3Array([Vector3(-60, 0, -60), Vector3(60, 0, -60), Vector3(60, 0, 60), Vector3(-60, 0, 60)])
	nm.add_polygon(PackedInt32Array([0, 1, 2, 3]))
	region.navigation_mesh = nm
	region.position = Vector3(BASE, 0, 0)
	world.add_child(region)
	var walker := Node3D.new()
	walker.position = Vector3(BASE - 40, 0, 0)
	world.add_child(walker)
	var agent := NavigationAgent3D.new()
	agent.path_desired_distance = 0.5
	agent.target_desired_distance = 1.0
	walker.add_child(agent)
	for i in 4:
		await physics_frame
	var target_abs := Vector3(BASE + 40, 0, 10)
	agent.target_position = target_abs
	var shifted := false
	var shift_x := 0.0
	var frames := 0
	var reached := false
	while frames < 600 and not reached:
		await physics_frame
		frames += 1
		if agent.is_navigation_finished():
			reached = true
			break
		var next := agent.get_next_path_position()
		var dir := next - walker.global_position
		dir.y = 0
		if dir.length() > 0.01:
			walker.global_position += dir.normalized() * minf(0.2, dir.length())
		if do_shift and not shifted and walker.global_position.x > BASE:
			origin.shift_by_cells(Vector3i(1, 0, 0))
			shifted = true
			shift_x = -1024.0
			check(agent.target_position.is_equal_approx(target_abs + Vector3(shift_x, 0, 0)), "the agent's target moved with the world (%s)" % [agent.target_position])
	var goal := target_abs + Vector3(shift_x, 0, 0)
	var dist := walker.global_position.distance_to(goal)
	var tag := "with shift" if do_shift else "without shift"
	check(reached and dist < 1.5, "NavigationAgent3D reaches its target %s (%.2f m away, %d frames, shifted %s)" % [tag, dist, frames, shifted])
	world.queue_free()
	await process_frame
