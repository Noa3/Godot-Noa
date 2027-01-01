extends SceneTree
## BBMesh GPU path in the real renderer: the clusters picked by the compute shader are drawn with an indirect
## count draw. Compares the picture (and the shadow on a floor) with the CPU path, and checks the culling.
##   godot --rendering-driver vulkan --rendering-method forward_plus --path tests/bb_mesh_gpu_draw -s test.gd
## Needs a window and Vulkan (lavapipe is enough). Prints PASS or FAIL (exit code 1).

var failures := 0
var inst: BBMeshInstance
var cam: Camera3D


func check(ok: bool, what: String) -> void:
	print(("ok:   " if ok else "FAIL: ") + what)
	if not ok:
		failures += 1


func _frames(n: int) -> void:
	for i in n:
		await process_frame
	await RenderingServer.frame_post_draw


func _shot() -> Image:
	await _frames(4)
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


func _covered(img: Image, bg: Color) -> int:
	var n := 0
	for y in img.get_height():
		for x in img.get_width():
			var c := img.get_pixel(x, y)
			if absf(c.r - bg.r) + absf(c.g - bg.g) + absf(c.b - bg.b) > 0.1:
				n += 1
	return n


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
	env.ambient_light_color = Color(0.3, 0.3, 0.3)
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-60, 40, 0)
	sun.shadow_enabled = true
	root.add_child(sun)
	var floor_mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(40, 40)
	floor_mesh.mesh = plane
	floor_mesh.position.y = -1.5
	root.add_child(floor_mesh)

	var sphere := SphereMesh.new()
	sphere.radial_segments = 128
	sphere.rings = 64
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.8, 0.3, 0.2)
	sphere.material = mat
	var data := BBMeshData.build_from_mesh(sphere)
	inst = BBMeshInstance.new()
	inst.cluster_data = data
	root.add_child(inst)
	cam = Camera3D.new()
	root.add_child(cam)
	cam.current = true
	cam.look_at_from_position(Vector3(0.0, 0.8, 4.0), Vector3(0, 0, 0))

	# --- GPU path
	ProjectSettings.set_setting("rendering/bb_mesh/gpu", true)
	var gpu_img := await _shot()
	check(inst.is_gpu_active(), "the GPU path is active (rendering/bb_mesh/gpu, Forward+)")
	var all := data.get_full_index_count() / 3
	var drawn := inst.get_gpu_triangle_count()
	var clusters := inst.get_gpu_cluster_count()
	print("clusters %d, triangles drawn %d of %d source triangles (all clusters of all levels: %d)" % [clusters, drawn, sphere.get_faces().size() / 3, all])
	check(clusters > 0, "the compute shader selected clusters")
	check(_covered(gpu_img, Color(0.2, 0.3, 0.5)) > 3000, "the sphere is drawn by the indirect count draw (%d pixels)" % _covered(gpu_img, Color(0.2, 0.3, 0.5)))

	# --- same picture as the CPU path
	ProjectSettings.set_setting("rendering/bb_mesh/gpu", false)
	var cpu_img := await _shot()
	check(not inst.is_gpu_active(), "switching the setting off returns to the CPU path")
	var d := _diff(gpu_img, cpu_img)
	print("pixels that differ between the GPU and the CPU path: %.4f" % d)
	check(d < 0.01, "GPU and CPU path draw the same picture, shadow on the floor included")

	# --- culling counts (a fine threshold gives small clusters, whose normal cones are narrow)
	inst.error_threshold_px = 0.15
	ProjectSettings.set_setting("rendering/bb_mesh/gpu", true)
	await _frames(3)
	var with_cones := inst.get_gpu_triangle_count()
	inst.cone_culling = 2
	await _frames(3)
	var without_cones := inst.get_gpu_triangle_count()
	print("triangles with cone culling %d, without %d" % [with_cones, without_cones])
	check(with_cones > 0 and with_cones < without_cones * 0.92, "back facing clusters are culled (%d of %d triangles)" % [with_cones, without_cones])
	var shot_off := await _shot()
	inst.cone_culling = 0
	var shot_auto := await _shot()
	check(_diff(shot_off, shot_auto) < 0.002, "cone culling does not change the picture")
	cam.look_at_from_position(Vector3(0.0, 0.8, 4.0), Vector3(0, 0, 20))
	await _frames(3)
	check(inst.get_gpu_cluster_count() == 0, "an object outside the view frustum has no clusters selected (%d)" % inst.get_gpu_cluster_count())
	cam.look_at_from_position(Vector3(0.0, 0.8, 4.0), Vector3(0, 0, 0))
	await _frames(3)
	check(inst.get_gpu_cluster_count() > 0, "and they are back when it is in view")
	# --- transforms and cameras where cone (and view) culling must not remove visible clusters
	var ref_shot := await _shot()
	for variant in ["mirrored", "non-uniform", "rotated", "orthogonal"]:
		inst.transform = Transform3D.IDENTITY
		cam.projection = Camera3D.PROJECTION_PERSPECTIVE
		match variant:
			"mirrored":
				inst.scale = Vector3(-1, 1, 1)
			"non-uniform":
				inst.scale = Vector3(1.6, 0.7, 1.0)
			"rotated":
				inst.rotation_degrees = Vector3(30, 50, 10)
			"orthogonal":
				cam.projection = Camera3D.PROJECTION_ORTHOGONAL
				cam.size = 7.0
				inst.position = Vector3(2.2, 0, 0) # Off-axis: radial view rays and parallel ones differ here.
		ProjectSettings.set_setting("rendering/bb_mesh/gpu", true)
		inst.cone_culling = 0
		var on_shot := await _shot()
		check(inst.is_gpu_active(), variant + ": GPU path active")
		var auto_tris := inst.get_gpu_triangle_count()
		inst.cone_culling = 2
		await _frames(3)
		var off_tris := inst.get_gpu_triangle_count()
		inst.cone_culling = 0
		if variant == "rotated":
			check(auto_tris < off_tris, "rotated: cone culling still works (%d < %d triangles)" % [auto_tris, off_tris])
		else:
			check(auto_tris == off_tris, "%s: cone culling is switched off for this transform or camera (%d = %d triangles)" % [variant, auto_tris, off_tris])
		ProjectSettings.set_setting("rendering/bb_mesh/gpu", false)
		var cpu_shot := await _shot()
		var dv := _diff(on_shot, cpu_shot)
		print("%s: pixels that differ between GPU (culling on) and CPU path: %.4f" % [variant, dv])
		check(dv < 0.01, variant + ": nothing visible is culled away")
		ProjectSettings.set_setting("rendering/bb_mesh/gpu", true)
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)
