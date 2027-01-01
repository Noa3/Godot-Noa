extends SceneTree
## How much does the parallax fade for small impostors (LodForest.parallax_min_pixels) change the picture?
## One pine and one leafy tree are drawn with the plain quad (no strips) at fixed sizes on the screen, from
## random directions, once with full parallax (the reference) and once per threshold. Prints, per size and
## threshold, the share of drawn pixels that differ by more than 0.1 and the mean difference over the drawn
## pixels. The size is the side of the impostor quad in pixels, as the shader measures it.
##   godot --rendering-driver vulkan --path misc/noa/packages/lod_kit -s tests/parallax_cutoff.gd -- [--out=/tmp/par]
## Needs a renderer (software Vulkan is enough), and a one-time "--headless --import" first.

const Models := preload("res://tests/strip_models.gd")
const SIZE := 256
const FOV := 35.0
const BACKGROUND := Color(0.45, 0.55, 0.75)
const SIZES := [16.0, 24.0, 32.0, 48.0, 64.0, 96.0, 128.0]
const THRESHOLDS := [0.0, 24.0, 40.0, 64.0, 96.0]  # 0 = full parallax (the reference)
const POSES := 12


func _view(atlas: ImpostorAtlas, near: Array[Mesh], transforms: Array[Transform3D], variants: PackedInt32Array, threshold: float) -> Dictionary:
	var viewport := SubViewport.new()
	viewport.size = Vector2i(SIZE, SIZE)
	viewport.world_3d = World3D.new()
	viewport.msaa_3d = Viewport.MSAA_DISABLED
	viewport.screen_space_aa = Viewport.SCREEN_SPACE_AA_DISABLED
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = BACKGROUND
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.5, 0.5, 0.5)
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	viewport.world_3d.environment = env
	var camera := Camera3D.new()
	camera.fov = FOV
	viewport.add_child(camera)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	viewport.add_child(sun)
	var forest := LodForest.new()
	forest.atlas = atlas
	forest.near_meshes = near
	forest.switch_start = 0.0
	forest.switch_end = 0.0
	forest.far_start = 0.0
	forest.far_end = 0.0
	forest.near_casts_shadows = false
	forest.tight_impostors = false
	forest.parallax_min_pixels = threshold
	viewport.add_child(forest)
	root.add_child(viewport)
	forest.build(transforms, variants)
	return {"viewport": viewport, "camera": camera}


func _initialize() -> void:
	if DisplayServer.get_name() == "headless":
		print("SKIP: needs a renderer")
		quit(0)
		return
	var out_dir := ""
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out_dir = arg.trim_prefix("--out=")
	await process_frame
	LodGlobals.declare()
	var models: Array[Node3D] = [Models.make_pine(), Models.make_leafy()]
	for m in models:
		root.add_child(m)
	var atlas: ImpostorAtlas = await ImpostorBaker.bake(root, models, 8, 128, 2, Callable(), {"page_frames": 8, "depth": true})
	for m in models:
		m.queue_free()
	await process_frame
	print("renderer: ", RenderingServer.get_current_rendering_method())
	var near: Array[Mesh] = []
	for i in 2:
		near.append(LodForest.convert_mesh(ArrayMesh.new(), 10.0))
	var transforms: Array[Transform3D] = [Transform3D(Basis.IDENTITY, Vector3.ZERO), Transform3D(Basis.IDENTITY, Vector3(400, 0, 0))]
	var variants := PackedInt32Array([0, 1])
	var views: Array[Dictionary] = []
	for threshold: float in THRESHOLDS:
		views.append(_view(atlas, near, transforms, variants, threshold))
	var focal := 0.5 * SIZE / tan(deg_to_rad(FOV * 0.5))
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var step := 0
	for size: float in SIZES:
		var share := []  # per threshold: drawn pixels that differ by more than 0.1
		var mean := []
		var drawn_total := 0
		for t in THRESHOLDS.size():
			share.append(0)
			mean.append(0.0)
		for i in 2:
			var center: Vector3 = transforms[i] * (atlas.variants[i].center as Vector3)
			var dist := 2.0 * float(atlas.variants[i].radius) * focal / size
			for p in POSES:
				var elev := deg_to_rad(rng.randf_range(5.0, 80.0))
				var azim := rng.randf() * TAU
				var at := center + Vector3(cos(elev) * cos(azim), sin(elev), cos(elev) * sin(azim)) * dist
				for view in views:
					(view.camera as Camera3D).look_at_from_position(at, center)
				LodGlobals.set_camera(at)
				for f in 3:
					await RenderingServer.frame_post_draw
				var reference: Image = views[0].viewport.get_texture().get_image()
				var mask := []
				var drawn := 0
				for y in SIZE:
					for x in SIZE:
						var c := reference.get_pixel(x, y)
						var on := absf(c.r - BACKGROUND.r) + absf(c.g - BACKGROUND.g) + absf(c.b - BACKGROUND.b) > 0.05
						mask.append(on)
						if on:
							drawn += 1
				drawn_total += drawn
				for t in range(1, THRESHOLDS.size()):
					var image: Image = views[t].viewport.get_texture().get_image()
					var k := 0
					for y in SIZE:
						for x in SIZE:
							var a := reference.get_pixel(x, y)
							var b := image.get_pixel(x, y)
							var d := maxf(absf(a.r - b.r), maxf(absf(a.g - b.g), absf(a.b - b.b)))
							if d > 0.1:
								share[t] += 1
							if mask[k]:
								mean[t] += d
							k += 1
					if out_dir != "" and p == 0 and t == 2:
						DirAccess.make_dir_recursive_absolute(out_dir)
						reference.save_png("%s/p%02d_%dpx_full.png" % [out_dir, i, int(size)])
						image.save_png("%s/p%02d_%dpx_fade40.png" % [out_dir, i, int(size)])
				step += 1
		var line := "RESULT %s | quad %3d px | drawn pixels/view %5d" % [RenderingServer.get_current_rendering_method(), int(size), drawn_total / (2 * POSES)]
		for t in range(1, THRESHOLDS.size()):
			line += " | fade %3d px: %5.2f %% differ >0.1, mean %.4f" % [int(THRESHOLDS[t]), 100.0 * share[t] / maxf(drawn_total, 1.0), mean[t] / maxf(drawn_total, 1.0)]
		print(line)
	quit(0)
