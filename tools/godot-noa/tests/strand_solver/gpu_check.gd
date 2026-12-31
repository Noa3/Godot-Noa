# GPU against CPU: the same strands, the same obstacles, the positions must agree.
# Needs a Vulkan device: xvfb-run -a godot --rendering-driver vulkan --path <this folder> -s gpu_check.gd
# (with Mesa's lavapipe in the cloud, see docs/godot-noa/STRAND_SOLVER.md). Add `-- bench` on a real GPU to time it.
extends SceneTree


func _initialize() -> void:
	var rd := RenderingServer.create_local_rendering_device()
	if rd == null:
		print("RESULT: SKIP (no RenderingDevice; run with a window and a Vulkan driver)")
		quit(0)
		return
	if "bench" in OS.get_cmdline_user_args():
		_bench(rd)
	else:
		_check(rd)
	quit(0)


func _make(strands: int, points: int, bend: bool) -> Dictionary:
	var pos := PackedVector3Array()
	var inv := PackedFloat32Array()
	var offsets := PackedInt32Array([0])
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	for s in strands:
		var root := Vector3(rng.randf_range(-3, 3), rng.randf_range(0.5, 2.5), rng.randf_range(-3, 3))
		# Keep the roots (and the first points) clear of the obstacles: a strand that starts inside one is a stress test of its own.
		while root.distance_to(Vector3(0, 1.0, 0)) < 1.2 or Vector2(root.x - 1.5, root.y - 0.3).length() < 1.0:
			root = Vector3(rng.randf_range(-3, 3), rng.randf_range(0.5, 2.5), rng.randf_range(-3, 3))
		var dir := Vector3(rng.randf_range(-1, 1), rng.randf_range(-0.3, 0.3), rng.randf_range(-1, 1)).normalized()
		for i in points:
			pos.append(root + dir * (0.05 * i))
			inv.append(0.0 if i == 0 else 1.0)
		offsets.append(pos.size())
	return {"pos": pos, "inv": inv, "offsets": offsets}


func _cpu(d: Dictionary, bend: bool, frames: int) -> StrandSolver:
	var s := StrandSolver.new()
	var off: PackedInt32Array = d["offsets"]
	for k in off.size() - 1:
		s.add_strand(d["pos"].slice(off[k], off[k + 1]), d["inv"].slice(off[k], off[k + 1]))
	s.substeps = 4
	s.bending = bend
	s.bend_compliance = 1e-4
	s.set_obstacles(true, 0.0, PackedVector3Array([Vector3(0, 1.0, 0)]), PackedFloat32Array([0.5]))
	s.set_capsules(PackedVector3Array([Vector3(1.5, 0.3, -1)]), PackedVector3Array([Vector3(1.5, 0.3, 1)]), PackedFloat32Array([0.3]))
	s.friction = 0.4
	s.thickness = 0.01
	s.set_wind(Vector3(1, 0, 0.5), 0.5)
	return s


func _gpu(rd: RenderingDevice, d: Dictionary, bend: bool) -> StrandGPU:
	var g := StrandGPU.new()
	assert(g.setup(rd, "res://gpu/strand_solver.glsl", d["pos"], d["inv"], d["offsets"]))
	g.substeps = 4
	g.bend_sweeps = 0
	g.has_ground = true
	g.friction = 0.4
	g.thickness = 0.01
	g.wind = Vector3(1, 0, 0.5)
	g.drag = 0.5
	g.set_obstacles(PackedVector3Array([Vector3(0, 1.0, 0)]), PackedFloat32Array([0.5]), PackedVector3Array([Vector3(1.5, 0.3, -1)]), PackedVector3Array([Vector3(1.5, 0.3, 1)]), PackedFloat32Array([0.3]))
	return g


func _check(rd: RenderingDevice) -> void:
	var d := _make(500, 12, false)
	var cpu := _cpu(d, false, 0)
	var gpu := _gpu(rd, d, false)
	for f in 120:
		cpu.step(1.0 / 60.0)
		gpu.step(1.0 / 60.0)
	gpu.sync_gpu()
	var a := cpu.get_positions()
	var b := gpu.get_positions()
	var worst := 0.0
	var sum := 0.0
	for i in a.size():
		var e := a[i].distance_to(b[i])
		worst = maxf(worst, e)
		sum += e
	print("difference CPU against GPU after 120 frames: max ", worst, " m, mean ", sum / a.size(), " m, strain ", cpu.get_strain())
	print("RESULT: ", "PASS" if worst < 0.01 else "FAIL")


func _bench(rd: RenderingDevice) -> void:
	for strands in [1000, 10000, 100000]:
		var d := _make(strands, 16, false)
		var cpu := _cpu(d, false, 0)
		var t_cpu := 0.0
		for f in 30:
			cpu.step(1.0 / 60.0)
			if f >= 10:
				t_cpu += cpu.get_last_step_time_usec()
		cpu.threaded = false
		var t_one := 0.0
		for f in 10:
			cpu.step(1.0 / 60.0)
			t_one += cpu.get_last_step_time_usec()
		var gpu := _gpu(rd, d, false)
		var t0 := Time.get_ticks_usec()
		for f in 30:
			gpu.step(1.0 / 60.0)
			gpu.sync_gpu()
		var t_gpu := float(Time.get_ticks_usec() - t0) / 30.0
		var t1 := Time.get_ticks_usec()
		for f in 10:
			gpu.step(1.0 / 60.0)
			gpu.sync_gpu()
			gpu.get_positions()
		var t_read := float(Time.get_ticks_usec() - t1) / 10.0
		print("RESULT gpu_bench strands=%d points=16 cpu_threads_us=%.0f cpu_one_thread_us=%.0f gpu_us=%.0f gpu_with_readback_us=%.0f" % [strands, t_cpu / 20.0, t_one / 10.0, t_gpu, t_read])
