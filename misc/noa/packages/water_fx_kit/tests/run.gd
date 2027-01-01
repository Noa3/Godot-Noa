extends SceneTree
## Water FX Kit checks. Run in the package folder:
##   godot --path . --rendering-method forward_plus --rendering-driver vulkan -s tests/run.gd
## (the GPU parts are skipped without a RenderingDevice; --headless only checks the fallback)

var failures := 0


func check(ok: bool, what: String) -> void:
	if ok:
		print("ok:   ", what)
	else:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	Engine.max_physics_steps_per_frame = 1
	await run_all()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(1 if failures > 0 else 0)


func run_all() -> void:
	var gpu := RenderingServer.get_rendering_device() != null
	if not ClassDB.class_exists("BBWater"):
		print("skip: this build has no BBWater (module water)")
		return
	await test_waves()
	if not gpu:
		await test_fallback()
		return
	if RenderingServer.get_current_rendering_method() == "mobile":
		await test_mobile()
		return
	await test_map()
	await test_picture()
	await test_place_and_shadow()


func make_scene(amplitude: float, quality: int) -> Dictionary:
	var scene := Node3D.new()
	root.add_child(scene)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.5, 0.6, 0.75)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.4, 0.45, 0.5)
	env.ambient_light_energy = 0.5
	var we := WorldEnvironment.new()
	we.environment = env
	scene.add_child(we)
	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 80.0
	sun.rotation_degrees = Vector3(-55, 30, 0)
	scene.add_child(sun)
	var cam := Camera3D.new()
	scene.add_child(cam)
	cam.look_at_from_position(Vector3(0, 9, 14), Vector3(0, -3, 0))
	var floor_body := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(200, 1, 200)
	shape.shape = box
	floor_body.add_child(shape)
	floor_body.position = Vector3(0, -3.5, 0)
	var mesh := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = box.size
	mesh.mesh = bm
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.75, 0.7, 0.6)
	mesh.material_override = mat
	floor_body.add_child(mesh)
	scene.add_child(floor_body)
	var water := ClassDB.instantiate("BBWater") as Node3D
	water.set("size", Vector2(120, 120))
	water.set("subdivisions", 128)
	water.set("wave_amplitude", amplitude)
	if amplitude == 0.0:
		water.set("detail_strength", 0.0)
	scene.add_child(water)
	var caustics := WaterCaustics3D.new()
	caustics.quality = quality
	caustics.window_size = 40.0
	caustics.strength = 1.0
	water.add_child(caustics)
	return {"scene": scene, "water": water, "caustics": caustics, "cam": cam, "sun": sun}


func test_waves() -> void:
	var water := ClassDB.instantiate("BBWater") as Node3D
	water.set("size", Vector2(200, 200))
	water.position = Vector3(3, 0.5, -2)
	root.add_child(water)
	await process_frame
	await process_frame
	var waves := WaterFxWaves.new()
	waves.read(water)
	var worst := 0.0
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for i in 80:
		var p := Vector3(rng.randf_range(-40, 40), 0, rng.randf_range(-40, 40))
		waves.time = float(water.get("wave_time"))
		var a: float = water.call("get_height_at", p)
		var b := waves.height_at(Vector2(p.x, p.z))
		worst = maxf(worst, absf(a - b))
	check(worst < 0.002, "the wave table gives BBWater's height (largest difference %.5f m)" % worst)
	check(waves.max_height() > 0.5, "sum of the amplitudes is %.2f m" % waves.max_height())
	water.queue_free()
	await process_frame


func test_fallback() -> void:
	var s := make_scene(0.3, WaterCaustics3D.Quality.LOW)
	await process_frame
	await process_frame
	var c: WaterCaustics3D = s["caustics"]
	check(c.status.begins_with("unsupported"), "without a RenderingDevice the node says why it does nothing (%s)" % c.status)
	(s["scene"] as Node).queue_free()
	await process_frame


func test_mobile() -> void:
	# The Mobile renderer's colour buffer cannot be written by compute shaders: the node must say so and stay off.
	var s := make_scene(0.3, WaterCaustics3D.Quality.LOW)
	for i in 30:
		await process_frame
	var c: WaterCaustics3D = s["caustics"]
	check(c.status.begins_with("unsupported"), "Mobile renderer: the node stays off and says why (%s)" % c.status)
	(s["scene"] as Node).queue_free()
	await process_frame


func map_stats(map: PackedFloat32Array, cells: int) -> Dictionary:
	# Statistics over the middle of the map, away from the faded edge.
	var lo := int(cells * 0.25)
	var hi := int(cells * 0.75)
	var sum := 0.0
	var sum2 := 0.0
	var n := 0
	var mx := 0.0
	var mn := 1e9
	for z in range(lo, hi):
		for x in range(lo, hi):
			var v := map[z * cells + x]
			sum += v
			sum2 += v * v
			n += 1
			mx = maxf(mx, v)
			mn = minf(mn, v)
	var mean := sum / n
	return {"mean": mean, "std": sqrt(maxf(sum2 / n - mean * mean, 0.0)), "max": mx, "min": mn}


func test_map() -> void:
	# Flat water: the map equals its own reference everywhere.
	var s := make_scene(0.0, WaterCaustics3D.Quality.MEDIUM)
	for i in 40:
		await process_frame
	var c: WaterCaustics3D = s["caustics"]
	check(c.status == "GPU", "status is GPU (%s)" % c.status)
	var gpu := c.get_gpu()
	check(gpu != null and gpu.ready_on_gpu and gpu.updates > 3, "the compute shaders ran (%d updates)" % (gpu.updates if gpu != null else -1))
	var cells := c.get_map_cells()
	var st := map_stats(gpu.read_map(), cells)
	check(absf(st["mean"] - 1.0) < 0.05 and st["std"] < 0.08, "flat water: ratio 1 everywhere (mean %.3f, spread %.3f)" % [st["mean"], st["std"]])
	(s["scene"] as Node).queue_free()
	await process_frame
	await process_frame

	# Waves: light is moved, not made. The mean stays near 1, the spread is large, lines reach several times flat water.
	s = make_scene(0.35, WaterCaustics3D.Quality.MEDIUM)
	for i in 40:
		await process_frame
	c = s["caustics"]
	gpu = c.get_gpu()
	st = map_stats(gpu.read_map(), c.get_map_cells())
	print("      waves: mean %.3f spread %.3f min %.3f max %.3f" % [st["mean"], st["std"], st["min"], st["max"]])
	check(st["mean"] > 0.75 and st["mean"] < 1.25, "waves: the mean light is about that of flat water (%.3f)" % st["mean"])
	check(st["std"] > 0.25, "waves: the floor is unevenly lit (spread %.3f)" % st["std"])
	check(st["max"] > 2.0, "waves: the lines focus the light (peak %.2f times flat water)" % st["max"])
	# The pattern moves with the waves.
	var first := gpu.read_map()
	for i in 30:
		await process_frame
	var second := gpu.read_map()
	var diff := 0.0
	for i in first.size():
		diff += absf(first[i] - second[i])
	check(diff / first.size() > 0.02, "the pattern moves over time (mean change %.3f)" % (diff / first.size()))
	(s["scene"] as Node).queue_free()
	await process_frame
	await process_frame


func region_mean(img: Image, r: Rect2i) -> float:
	var sum := 0.0
	var n := 0
	for y in range(r.position.y, r.end.y):
		for x in range(r.position.x, r.end.x):
			var col := img.get_pixel(x, y)
			sum += (col.r + col.g + col.b) / 3.0
			n += 1
	return sum / n


## Mean brightness on and off over a rectangle without the pixels that are clipped in either picture, and the
## mean absolute change.
func compare_region(on_img: Image, off_img: Image, r: Rect2i) -> Dictionary:
	var sum_on := 0.0
	var sum_off := 0.0
	var diff := 0.0
	var n := 0
	for y in range(r.position.y, r.end.y):
		for x in range(r.position.x, r.end.x):
			var a := on_img.get_pixel(x, y)
			var b := off_img.get_pixel(x, y)
			if maxf(maxf(a.r, a.g), a.b) > 0.97 or maxf(maxf(b.r, b.g), b.b) > 0.97:
				continue
			var la := (a.r + a.g + a.b) / 3.0
			var lb := (b.r + b.g + b.b) / 3.0
			sum_on += la
			sum_off += lb
			diff += absf(la - lb)
			n += 1
	return {"on": sum_on / maxi(n, 1), "off": sum_off / maxi(n, 1), "diff": diff / maxi(n, 1), "n": n}


func test_picture() -> void:
	var s := make_scene(0.35, WaterCaustics3D.Quality.HIGH)
	var c: WaterCaustics3D = s["caustics"]
	for i in 60:
		await process_frame
	var eff := c.get_effect()
	check(eff != null and eff.frames_drawn > 5, "the compositor effect draws (%d frames)" % (eff.frames_drawn if eff != null else -1))
	var size := root.get_visible_rect().size
	var area := Rect2i(int(size.x * 0.3), int(size.y * 0.55), int(size.x * 0.4), int(size.y * 0.3))
	var on_img := root.get_texture().get_image()
	DirAccess.make_dir_recursive_absolute("/tmp/wfx")
	on_img.save_png("/tmp/wfx/on.png")
	eff.enabled = false
	for i in 2:
		await process_frame
	var off_img := root.get_texture().get_image()
	off_img.save_png("/tmp/wfx/off.png")
	var st := compare_region(on_img, off_img, area)
	print("      floor under the water: mean %.4f on, %.4f off, mean change per pixel %.4f (%d pixels)" % [st["on"], st["off"], st["diff"], st["n"]])
	check(absf(st["on"] / st["off"] - 1.0) < 0.06, "light is moved, not made: the mean brightness stays within 6%% (%.3f)" % (st["on"] / st["off"]))
	check(st["diff"] > 0.008, "the pattern is visible (mean change %.4f)" % st["diff"])
	var sky := Rect2i(0, 0, int(size.x), int(size.y * 0.12))
	check(absf(region_mean(on_img, sky) - region_mean(off_img, sky)) < 0.01, "the sky is not touched")
	(s["scene"] as Node).queue_free()
	await process_frame
	await process_frame


func ratio_at(on_img: Image, off_img: Image, cam: Camera3D, world: Vector3) -> float:
	var px := cam.unproject_position(world)
	var r := Rect2i(int(px.x) - 10, int(px.y) - 10, 20, 20)
	return region_mean(on_img, r) / maxf(region_mean(off_img, r), 0.001)


func diff_at(on_img: Image, off_img: Image, cam: Camera3D, world: Vector3) -> float:
	var px := cam.unproject_position(world)
	return compare_region(on_img, off_img, Rect2i(int(px.x) - 10, int(px.y) - 10, 20, 20))["diff"]


func test_place_and_shadow() -> void:
	var s := make_scene(0.35, WaterCaustics3D.Quality.HIGH)
	var c: WaterCaustics3D = s["caustics"]
	var cam: Camera3D = s["cam"]
	var sun: DirectionalLight3D = s["sun"]
	c.window_size = 16.0
	var anchor := Node3D.new()
	(s["scene"] as Node).add_child(anchor)
	c.target = anchor
	# A platform above the water throws a shadow on the floor under it.
	var plate := MeshInstance3D.new()
	var pm := BoxMesh.new()
	pm.size = Vector3(5, 0.3, 5)
	plate.mesh = pm
	plate.position = Vector3(0, 3.0, 0)
	(s["scene"] as Node).add_child(plate)
	for i in 60:
		await process_frame
	var on_img := root.get_texture().get_image()
	c.get_effect().enabled = false
	for i in 2:
		await process_frame
	var off_img := root.get_texture().get_image()
	on_img.save_png("/tmp/wfx/shadow_on.png")
	off_img.save_png("/tmp/wfx/shadow_off.png")
	var toward := sun.global_basis.z.normalized()
	var shadow_pt := Vector3(0, 3.0, 0) - toward * ((3.0 + 3.0) / toward.y)
	var lit_pt := shadow_pt + Vector3(-4.5, 0, 3.0)
	var outside_pt := Vector3(22, -3, -6)
	# The shadow is dark, so compare the change in brightness, not the ratio.
	var shadow_gain := diff_at(on_img, off_img, cam, shadow_pt)
	var lit_gain := diff_at(on_img, off_img, cam, lit_pt)
	var outside_gain := diff_at(on_img, off_img, cam, outside_pt)
	print("      gains: lit %.3f shadow %.3f outside the window %.3f" % [lit_gain, shadow_gain, outside_gain])
	check(lit_gain > 0.01, "inside the window the lit floor is brightened (+%.3f)" % lit_gain)
	check(absf(outside_gain) < 0.004, "outside the window nothing changes (%.4f)" % outside_gain)
	check(shadow_gain < lit_gain * 0.5, "the floor in the shadow of the platform gets far less (%.3f against %.3f)" % [shadow_gain, lit_gain])
	(s["scene"] as Node).queue_free()
	await process_frame
	await process_frame
