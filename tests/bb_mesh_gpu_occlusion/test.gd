extends SceneTree
## Two-pass Hi-Z occlusion culling of BBMesh clusters: a wall hides most of a field of spheres. The picture must be the
## same as without occlusion culling (and as the CPU path) while the camera moves, and the hidden spheres must not be
## drawn.
##   godot --rendering-driver vulkan --rendering-method forward_plus --path tests/bb_mesh_gpu_occlusion -s test.gd
## Needs a window and Vulkan (lavapipe is enough). Prints PASS or FAIL (exit code 1).

var failures := 0
var cam: Camera3D
var spheres: Array[BBMeshInstance] = []


func check(ok: bool, what: String) -> void:
	print(("ok:   " if ok else "FAIL: ") + what)
	if not ok:
		failures += 1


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
	return float(n) / float(a.get_width() * a.get_height())


func _triangles() -> int:
	var n := 0
	for s in spheres:
		n += s.get_gpu_triangle_count()
	return n


func _triangles_in(set_index: int) -> int:
	var n := 0
	for s in spheres:
		n += s.get_gpu_triangle_count(set_index)
	return n


func _mode(gpu: bool, occlusion: bool) -> void:
	ProjectSettings.set_setting("rendering/bb_mesh/gpu", gpu)
	ProjectSettings.set_setting("rendering/bb_mesh/gpu_occlusion", occlusion)


func _initialize() -> void:
	if DisplayServer.get_name() == "headless" or RenderingServer.get_rendering_device() == null:
		print("SKIP: needs a window and Vulkan")
		quit(0)
		return
	await process_frame
	root.size = Vector2i(320, 240)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.3, 0.5)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.4, 0.4, 0.4)
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	root.add_child(sun)

	var wall := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = Vector3(9, 6, 0.5)
	wall.mesh = box
	root.add_child(wall)

	var sphere := SphereMesh.new()
	sphere.radial_segments = 96
	sphere.rings = 48
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.8, 0.3, 0.2)
	sphere.material = mat
	var data := BBMeshData.build_from_mesh(sphere)
	for ix in 7:
		for iz in 3:
			var inst := BBMeshInstance.new()
			inst.cluster_data = data
			inst.error_threshold_px = 0.3
			inst.position = Vector3((ix - 3) * 1.4, -1.0 + (iz % 2) * 1.6, -3.0 - iz * 2.0)
			root.add_child(inst)
			spheres.append(inst)
	cam = Camera3D.new()
	root.add_child(cam)
	cam.current = true
	cam.look_at_from_position(Vector3(0.0, 0.5, 9.0), Vector3(0, 0, 0))

	# Without occlusion culling: every sphere in the frustum is drawn.
	_mode(true, false)
	var shot_plain := await _shot()
	check(spheres[0].is_gpu_active(), "the GPU path is active")
	var tris_plain := _triangles()
	# With it: the wall hides most of them, from the first frame on.
	_mode(true, true)
	var shot_hiz := await _shot()
	var tris_hiz := _triangles()
	print("triangles drawn: without occlusion culling %d, with %d" % [tris_plain, tris_hiz])
	check(tris_hiz < tris_plain * 0.6, "the spheres behind the wall are not drawn")
	var d := _diff(shot_plain, shot_hiz)
	print("pixels that differ with and without occlusion culling: %.4f" % d)
	check(d < 0.002, "the picture is the same")

	# Steady state: what is visible is in set A (drawn by the first depth pre-pass), set B is nearly empty.
	await _frames(4)
	var in_a := _triangles_in(0)
	var in_b := _triangles_in(2)
	print("steady state: %d triangles in set A (visible last frame), %d in set B (turned visible)" % [in_a, in_b])
	check(in_a > 0 and in_b * 20 <= in_a, "after a few frames the visible clusters are drawn by the first pass")

	# The camera moves around the wall: spheres appear from behind it. Compare with the CPU path every step.
	var worst := 0.0
	for step in 24:
		var a := deg_to_rad(-40.0 + step * 3.5)
		cam.look_at_from_position(Vector3(sin(a) * 9.0, 0.5 + step * 0.05, cos(a) * 9.0), Vector3(0, 0, -2))
		_mode(true, true)
		var on := await _shot()
		_mode(false, false)
		var cpu := await _shot()
		worst = maxf(worst, _diff(on, cpu))
	print("worst difference to the CPU path while the camera moves: %.4f" % worst)
	check(worst < 0.003, "nothing that becomes visible is missing while the camera moves")
	# A camera cut (no history): still right.
	_mode(true, true)
	cam.look_at_from_position(Vector3(-12, 3, -12), Vector3(0, 0, -3))
	var cut_on := await _shot()
	_mode(false, false)
	var cut_cpu := await _shot()
	check(_diff(cut_on, cut_cpu) < 0.003, "a camera cut shows everything")
	# A frame without a pyramid (forced here; MSAA, reflection probes and multiview do the same): the plain set is
	# drawn, nothing is left out, the picture is right, and no occlusion state is kept.
	ProjectSettings.set_setting("rendering/bb_mesh/gpu_occlusion_plain_only", true)
	cam.look_at_from_position(Vector3(0.0, 0.5, 9.0), Vector3(0, 0, 0))
	_mode(true, true)
	var plain_on := await _shot()
	var plain_tris := _triangles_in(3)
	check(plain_tris >= tris_plain * 0.95, "without a pyramid nothing is left out (%d of %d triangles)" % [plain_tris, tris_plain])
	_mode(false, false)
	var plain_cpu := await _shot()
	check(_diff(plain_on, plain_cpu) < 0.002, "and the picture is right")
	ProjectSettings.set_setting("rendering/bb_mesh/gpu_occlusion_plain_only", false)
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)
