extends SceneTree
## Draw calls and frame cost of impostor crowds: one MultiMesh per (cell, model) as LodForest builds them,
## against one MultiMesh per cell shared by all models (the model is INSTANCE_CUSTOM.x).
##   godot --rendering-method forward_plus --path misc/noa/packages/lod_kit -s tests/batch_test.gd -- --models=50 --instances=100000
## Prints draw calls, CPU and GPU time of the viewport, and an overdraw index. tests/run_gpu_bench.sh runs
## it for 10 and 50 models in Forward+, Mobile and Compatibility. On software Vulkan the frame time is CPU
## rasterization, so only the draw calls are meaningful there; run it on a GPU for real numbers.

const AREA := 1536.0
const CELL := 128.0


func _tree(height: float, color: Color) -> Node3D:
	var n := Node3D.new()
	var trunk := MeshInstance3D.new()
	var t := CylinderMesh.new()
	t.top_radius = 0.2
	t.bottom_radius = 0.3
	t.height = height * 0.4
	trunk.mesh = t
	var tm := StandardMaterial3D.new()
	tm.albedo_color = Color(0.4, 0.25, 0.12)
	t.material = tm
	trunk.position.y = height * 0.2
	n.add_child(trunk)
	var crown := MeshInstance3D.new()
	var c := CylinderMesh.new()
	c.top_radius = 0.0
	c.bottom_radius = height * 0.25
	c.height = height * 0.7
	crown.mesh = c
	var cm := StandardMaterial3D.new()
	cm.albedo_color = color
	c.material = cm
	crown.position.y = height * 0.65
	n.add_child(crown)
	return n


func _initialize() -> void:
	if DisplayServer.get_name() == "headless":
		print("SKIP: needs a renderer")
		quit(0)
		return
	var models := 10
	var instances := 10000
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--models="):
			models = int(arg.trim_prefix("--models="))
		elif arg.begins_with("--instances="):
			instances = int(arg.trim_prefix("--instances="))
	await process_frame
	LodGlobals.declare()
	var roots: Array[Node3D] = [_tree(10.0, Color(0.1, 0.45, 0.15)), _tree(14.0, Color(0.2, 0.5, 0.1)), _tree(8.0, Color(0.5, 0.45, 0.1))]
	for r in roots:
		root.add_child(r)
	var atlas: ImpostorAtlas = await ImpostorBaker.bake(root, roots, 4, 32, 1, Callable(), {"depth": false, "page_frames": 8})
	# More variants than baked pictures: variants share frames, which is fine for counting draw calls.
	var base := atlas.variants.duplicate()
	atlas.variants.clear()
	for i in models:
		atlas.variants.append(base[i % base.size()].duplicate())
	var material := atlas.make_material(Vector4(0, 0, 0, 0))
	var rng := RandomNumberGenerator.new()
	rng.seed = 11
	var points: Array[Vector3] = []
	var kinds := PackedInt32Array()
	for i in instances:
		points.append(Vector3(rng.randf() * AREA, 0.0, 300.0 + rng.randf() * AREA))
		kinds.append(rng.randi() % models)
	var quad := QuadMesh.new()
	quad.size = Vector2.ONE
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	root.add_child(sun)
	for mode in ["per cell and model", "per cell, shared"]:
		var holder := Node3D.new()
		root.add_child(holder)
		var groups := {}
		for i in instances:
			var key := Vector2i(int(points[i].x / CELL), int((points[i].z - 300.0) / CELL))
			if mode == "per cell and model":
				var k2 := Vector3i(key.x, key.y, kinds[i])
				if not groups.has(k2):
					groups[k2] = []
				groups[k2].append(i)
			else:
				var k3 := Vector3i(key.x, key.y, 0)
				if not groups.has(k3):
					groups[k3] = []
				groups[k3].append(i)
		for key: Vector3i in groups:
			var list: Array = groups[key]
			var multi := MultiMesh.new()
			multi.transform_format = MultiMesh.TRANSFORM_3D
			multi.use_custom_data = true
			multi.mesh = quad
			multi.instance_count = list.size()
			for n in list.size():
				multi.set_instance_transform(n, Transform3D(Basis.IDENTITY, points[list[n]]))
				multi.set_instance_custom_data(n, Color(float(kinds[list[n]]), 0, 0, 0))
			var instance := MultiMeshInstance3D.new()
			instance.multimesh = multi
			instance.material_override = material
			instance.custom_aabb = AABB(Vector3(key.x * CELL - 20, -20, 300.0 + key.y * CELL - 20), Vector3(CELL + 40, 60, CELL + 40))
			holder.add_child(instance)
		var viewport := SubViewport.new()
		viewport.size = Vector2i(640, 360)
		var env := Environment.new()
		env.background_mode = Environment.BG_COLOR
		env.background_color = Color(0, 0, 0)
		viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
		RenderingServer.viewport_set_measure_render_time(viewport.get_viewport_rid(), true)
		var camera := Camera3D.new()
		camera.environment = env
		camera.far = 6000.0
		viewport.add_child(camera)
		root.add_child(viewport)
		camera.look_at_from_position(Vector3(AREA * 0.5, 60.0, 0.0), Vector3(AREA * 0.5, 0.0, 800.0))
		LodGlobals.set_camera(camera.global_position)
		for i in 5:
			await RenderingServer.frame_post_draw
		var t0 := Time.get_ticks_usec()
		var frames := 8
		for i in frames:
			await RenderingServer.frame_post_draw
		var ms := float(Time.get_ticks_usec() - t0) / 1000.0 / frames
		var calls := RenderingServer.viewport_get_render_info(viewport.get_viewport_rid(), RenderingServer.VIEWPORT_RENDER_INFO_TYPE_VISIBLE, RenderingServer.VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME)
		var rid := viewport.get_viewport_rid()
		var gpu_ms := RenderingServer.viewport_get_measured_render_time_gpu(rid)
		var cpu_ms := RenderingServer.viewport_get_measured_render_time_cpu(rid)
		# Overdraw: projected area of all quads in the view divided by the pixels that are really covered (the
		# drawn trees are thinner than their quads, so this is an upper bound of the layers per covered pixel).
		var covered := 0
		var image := viewport.get_texture().get_image()
		for y in image.get_height():
			for x in image.get_width():
				var px := image.get_pixel(x, y)
				if px.r + px.g + px.b > 0.03:
					covered += 1
		var focal := viewport.size.y / (2.0 * tan(deg_to_rad(camera.fov) * 0.5))
		var quad_pixels := 0.0
		for i in instances:
			var to_point := points[i] - camera.global_position
			var depth := to_point.dot(-camera.global_transform.basis.z)
			if depth > 1.0 and camera.is_position_in_frustum(points[i]):
				var side := 2.0 * float(atlas.variants[kinds[i]].radius) / depth * focal
				quad_pixels += side * side
		var overdraw := Vector2(float(covered) / float(viewport.size.x * viewport.size.y), quad_pixels / maxf(covered, 1.0))
		print("RESULT %s | %-19s | models %2d | instances %6d | MultiMeshes %5d | draw calls %5d | frame %7.1f ms | viewport CPU %6.2f ms | GPU %6.2f ms | covered %.4f, quad area per covered pixel %.2f" % [
				RenderingServer.get_current_rendering_method(), mode, models, instances, groups.size(), calls, ms, cpu_ms, gpu_ms, overdraw.x, overdraw.y])
		if overdraw.x <= 0.0:
			print("FAIL: nothing is drawn (%s renderer, %s)" % [RenderingServer.get_current_rendering_method(), mode])
			quit(1)
			return
		viewport.queue_free()
		holder.queue_free()
		await process_frame
	quit(0)
