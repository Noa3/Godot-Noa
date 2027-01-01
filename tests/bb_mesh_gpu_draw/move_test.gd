extends SceneTree
## Moving objects with a still camera, orbiting camera and camera cuts, GPU path vs CPU path. Both sequences are
## recorded with the setting held fixed (no toggling in between), then compared step by step.
##   godot --rendering-driver vulkan --rendering-method forward_plus --path tests/bb_mesh_gpu_draw -s move_test.gd
## Env MOVE_OUT=dir saves a PNG of every step of both paths (for looking at differences).

var cam: Camera3D
var insts: Array[BBMeshInstance] = []
var extra: BBMeshInstance
var data: BBMeshData
var sphere_mesh: SphereMesh
var bg := Color(0.2, 0.3, 0.5)
var scenario_names: Array[String] = []
var failures := 0


func _frames(n: int) -> void:
	for i in n:
		await process_frame
	await RenderingServer.frame_post_draw


func _shot() -> Image:
	await _frames(3)
	return root.get_texture().get_image()


func _diff(a: Image, b: Image) -> float:
	var n := 0
	for y in a.get_height():
		for x in a.get_width():
			var ca := a.get_pixel(x, y)
			var cb := b.get_pixel(x, y)
			if absf(ca.r - cb.r) + absf(ca.g - cb.g) + absf(ca.b - cb.b) > 0.12:
				n += 1
	return float(n)


func _covered(img: Image) -> int:
	var n := 0
	for y in img.get_height():
		for x in img.get_width():
			var c := img.get_pixel(x, y)
			if absf(c.r - bg.r) + absf(c.g - bg.g) + absf(c.b - bg.b) > 0.1:
				n += 1
	return n


func _apply(scn: String, step: int) -> void:
	# Deterministic state change per scenario and step.
	match scn:
		"object_moves_camera_still":
			insts[0].position = Vector3(-3.0 + step * 0.2, 0.3 * sin(step * 0.4), 2.0 - step * 0.35)
			insts[0].rotation = Vector3(0.0, step * 0.15, 0.0)
		"object_scales_camera_still":
			insts[1].scale = Vector3.ONE * (0.6 + step * 0.06)
		"two_objects_move_camera_still":
			insts[0].position = Vector3(-2.5 + step * 0.17, 0.0, 1.0 - step * 0.2)
			insts[2].position = Vector3(2.5 - step * 0.17, 0.5, -1.0 + step * 0.25)
			insts[2].rotation = Vector3(step * 0.2, 0.0, 0.0)
		"camera_orbit":
			var a := deg_to_rad(-60.0 + step * 4.0)
			cam.look_at_from_position(Vector3(sin(a) * 7.0, 1.0 + 0.05 * step, cos(a) * 7.0), Vector3(0, 0, -2))
		"camera_cuts":
			var pts := [Vector3(0, 1, 8), Vector3(-9, 2, -3), Vector3(6, 4, -12), Vector3(0, 0.5, 3), Vector3(10, 1, 5), Vector3(-2, 6, 6)]
			cam.look_at_from_position(pts[step % pts.size()], Vector3(0, 0, -2))
		"object_moves_and_camera_moves":
			insts[0].position = Vector3(-3.0 + step * 0.2, 0.0, 2.0 - step * 0.3)
			var b := deg_to_rad(-20.0 + step * 2.0)
			cam.look_at_from_position(Vector3(sin(b) * 8.0, 1.0, cos(b) * 8.0), Vector3(0, 0, -2))
		"threshold_changes":
			for i in insts.size():
				insts[i].error_threshold_px = 0.3 + 0.35 * ((step + i) % 6)
		"visibility_toggles":
			for i in insts.size():
				insts[i].visible = ((step + i) % 3) != 0
		"instance_added_removed":
			if step % 2 == 0:
				if extra == null:
					extra = BBMeshInstance.new()
					extra.cluster_data = data
					extra.position = Vector3(0.0, 0.5, 1.0 + step * 0.1)
					root.add_child(extra)
			else:
				if extra != null:
					extra.queue_free()
					extra = null
		"object_far_then_near":
			insts[3].position = Vector3(1.5, 0.0, -40.0 + step * 2.4)


func _reset() -> void:
	if extra != null:
		extra.queue_free()
		extra = null
	for i in insts.size():
		insts[i].position = Vector3(-3.0 + i * 2.0, 0.0, -1.0 - (i % 3) * 1.5)
		insts[i].rotation = Vector3.ZERO
		insts[i].scale = Vector3.ONE
		insts[i].visible = true
		insts[i].error_threshold_px = 1.0
	cam.look_at_from_position(Vector3(0.0, 1.0, 8.0), Vector3(0, 0, -2))


func _record(scn: String, steps: int, gpu: bool) -> Array[Image]:
	ProjectSettings.set_setting("rendering/bb_mesh/gpu", gpu)
	_reset()
	await _frames(6)
	var out: Array[Image] = []
	for s in steps:
		_apply(scn, s)
		out.append(await _shot())
	return out


func _initialize() -> void:
	if DisplayServer.get_name() == "headless" or RenderingServer.get_rendering_device() == null:
		print("SKIP: needs a window and Vulkan")
		quit(0)
		return
	await process_frame
	root.size = Vector2i(320, 240)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = bg
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.3, 0.3, 0.3)
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-60, 40, 0)
	root.add_child(sun)
	var floor_mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(60, 60)
	floor_mesh.mesh = plane
	floor_mesh.position.y = -1.5
	root.add_child(floor_mesh)
	sphere_mesh = SphereMesh.new()
	sphere_mesh.radial_segments = 96
	sphere_mesh.rings = 48
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.8, 0.3, 0.2)
	sphere_mesh.material = mat
	data = BBMeshData.build_from_mesh(sphere_mesh)
	for i in 6:
		var b := BBMeshInstance.new()
		b.cluster_data = data
		root.add_child(b)
		insts.append(b)
	cam = Camera3D.new()
	root.add_child(cam)
	cam.current = true
	_reset()
	var out_dir := OS.get_environment("MOVE_OUT")
	if out_dir != "":
		DirAccess.make_dir_recursive_absolute(out_dir)
	var scenarios := ["object_moves_camera_still", "object_scales_camera_still", "two_objects_move_camera_still", "camera_orbit", "camera_cuts", "object_moves_and_camera_moves", "threshold_changes", "visibility_toggles", "instance_added_removed", "object_far_then_near"]
	var steps := 24
	for scn in scenarios:
		var g := await _record(scn, steps, true)
		var c := await _record(scn, steps, false)
		var worst := 0.0
		var worst_step := -1
		var sum := 0.0
		var missing := 0.0 # pixels the CPU path covers that the GPU path leaves as background
		var worst_missing := 0.0
		var changed_steps := 0
		for s in steps:
			var d := _diff(g[s], c[s])
			sum += d
			if d > worst:
				worst = d
				worst_step = s
			var m := float(_covered(c[s]) - _covered(g[s]))
			worst_missing = maxf(worst_missing, m)
			if s > 0 and _diff(c[s], c[s - 1]) > 0.0:
				changed_steps += 1
			if out_dir != "":
				g[s].save_png("%s/%s_gpu_%02d.png" % [out_dir, scn, s])
				c[s].save_png("%s/%s_cpu_%02d.png" % [out_dir, scn, s])
		var ok := worst <= 0.003 * 320.0 * 240.0
		if not ok:
			failures += 1
		print("%s %-32s steps %d (picture changes in %d), differing pixels vs CPU path: mean %.1f worst %.0f (step %d), most pixels missing on the GPU path %.0f of %d" % ["ok:  " if ok else "FAIL:", scn, steps, changed_steps, sum / steps, worst, worst_step, worst_missing, 320 * 240])
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)
