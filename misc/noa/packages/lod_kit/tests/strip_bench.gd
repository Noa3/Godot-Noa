extends SceneTree
## Cost of tight impostor strips on a real GPU: a forest of impostors seen from a hill, drawn with the full
## quad, with strips, and with strips plus the parallax cut-off for small impostors. Prints, per mode, the
## rasterized pixels (show_area pass), the GPU and CPU time of the viewport and the picture difference to the
## full quad (strips must be 0).
##   godot --rendering-method forward_plus --path misc/noa/packages/lod_kit -s tests/strip_bench.gd -- --trees=20000 --size=1920x1080
## tests/run_strip_bench.sh runs it in Forward+, Mobile and Compatibility.

const Models := preload("res://tests/strip_models.gd")
const AREA := 1600.0
const BACKGROUND := Color(0.45, 0.55, 0.75)


func _initialize() -> void:
	if DisplayServer.get_name() == "headless":
		print("SKIP: needs a renderer")
		quit(0)
		return
	var trees := 20000
	var size := Vector2i(1280, 720)
	var near_switch := 60.0
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--trees="):
			trees = int(arg.trim_prefix("--trees="))
		elif arg.begins_with("--size="):
			var parts := arg.trim_prefix("--size=").split("x")
			size = Vector2i(int(parts[0]), int(parts[1]))
		elif arg.begins_with("--switch="):
			near_switch = float(arg.trim_prefix("--switch="))
	await process_frame
	LodGlobals.declare()
	var models: Array[Node3D] = [Models.make_pine(), Models.make_leafy()]
	for m in models:
		root.add_child(m)
	var atlas: ImpostorAtlas = await ImpostorBaker.bake(root, models, 8, 128, 2, Callable(), {"page_frames": 8, "depth": true})
	for m in models:
		m.queue_free()
	await process_frame
	var near: Array[Mesh] = []
	for i in 2:
		near.append(LodForest.convert_mesh(ArrayMesh.new(), 10.0))
	var rng := RandomNumberGenerator.new()
	rng.seed = 21
	var transforms: Array[Transform3D] = []
	var variants := PackedInt32Array()
	for i in trees:
		var scale := rng.randf_range(0.8, 1.6)
		transforms.append(Transform3D(Basis.from_euler(Vector3(0, rng.randf() * TAU, 0)).scaled(Vector3.ONE * scale),
				Vector3(rng.randf() * AREA, 0, rng.randf() * AREA)))
		variants.append(rng.randi() % 2)
	var camera_at := Vector3(AREA * 0.5, 40.0, -80.0)
	var look_at := Vector3(AREA * 0.5, 10.0, AREA * 0.6)
	var reference: Image
	for mode in ["full quad", "strips", "strips + parallax 40 px"]:
		var viewport := SubViewport.new()
		viewport.size = size
		viewport.world_3d = World3D.new()
		viewport.msaa_3d = Viewport.MSAA_DISABLED
		viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
		RenderingServer.viewport_set_measure_render_time(viewport.get_viewport_rid(), true)
		var env := Environment.new()
		env.background_mode = Environment.BG_COLOR
		env.background_color = BACKGROUND
		env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
		viewport.world_3d.environment = env
		var camera := Camera3D.new()
		camera.far = 6000.0
		viewport.add_child(camera)
		var sun := DirectionalLight3D.new()
		sun.rotation_degrees = Vector3(-50, 30, 0)
		viewport.add_child(sun)
		var forest := LodForest.new()
		forest.atlas = atlas
		forest.near_meshes = near
		forest.switch_start = near_switch
		forest.switch_end = near_switch + 20.0
		forest.far_start = 0.0
		forest.far_end = 0.0
		forest.near_casts_shadows = false
		forest.tight_impostors = mode != "full quad"
		forest.parallax_min_pixels = 40.0 if mode.ends_with("px") else 0.0
		viewport.add_child(forest)
		root.add_child(viewport)
		forest.build(transforms, variants)
		camera.look_at_from_position(camera_at, look_at)
		LodGlobals.set_camera(camera_at)
		for i in 8:
			await RenderingServer.frame_post_draw
		var rid := viewport.get_viewport_rid()
		var gpu := 0.0
		var cpu := 0.0
		var frames := 20
		for i in frames:
			await RenderingServer.frame_post_draw
			gpu += RenderingServer.viewport_get_measured_render_time_gpu(rid)
			cpu += RenderingServer.viewport_get_measured_render_time_cpu(rid)
		var image := viewport.get_texture().get_image()
		var diff := 0
		if reference == null:
			reference = image
		else:
			for y in image.get_height():
				for x in image.get_width():
					var a := image.get_pixel(x, y)
					var b := reference.get_pixel(x, y)
					if absf(a.r - b.r) + absf(a.g - b.g) + absf(a.b - b.b) > 0.02:
						diff += 1
		# the rasterized area: the same view once more with show_area
		forest.get_impostor_material().set_shader_parameter("show_area", 1.0)
		env.background_color = Color(0, 0, 0)
		for i in 4:
			await RenderingServer.frame_post_draw
		var area_image := viewport.get_texture().get_image()
		var area := 0
		for y in area_image.get_height():
			for x in area_image.get_width():
				if area_image.get_pixel(x, y).r > 0.5:
					area += 1
		print("RESULT %s | %-24s | trees %6d | %dx%d | rasterized %8d px | GPU %6.2f ms | CPU %6.2f ms | pixels different from the full quad: %d" % [
				RenderingServer.get_current_rendering_method(), mode, trees, size.x, size.y, area, gpu / frames, cpu / frames, diff])
		viewport.queue_free()
		await process_frame
	quit(0)
