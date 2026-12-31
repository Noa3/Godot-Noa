extends SceneTree
## WaterShore3D checks (spray, foam, bubbles, wet rock). Run in the package folder:
##   godot --path . --rendering-method forward_plus --rendering-driver vulkan -s tests/shore.gd
## (needs a build with BBWater and, for the wetness part, SurfaceStateMap; --headless only checks the fallback)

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
	if not ClassDB.class_exists("BBWater"):
		print("skip: this build has no BBWater (module water)")
		return
	await test_scene(0.45, "rough")
	await test_scene(0.0, "calm")
	await test_budget()


## A rock (box) standing in the water over a sea floor, a camera that looks at it, the sun, a state map, and the node.
func make_scene(amplitude: float, quality: int) -> Dictionary:
	var scene := Node3D.new()
	root.add_child(scene)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.5, 0.6, 0.75)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.45, 0.5, 0.55)
	env.ambient_light_energy = 0.6
	var we := WorldEnvironment.new()
	we.environment = env
	scene.add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	scene.add_child(sun)
	var cam := Camera3D.new()
	scene.add_child(cam)
	cam.look_at_from_position(Vector3(-4.5, 2.2, 5.0), Vector3(-1.5, 0.3, 0))
	var sea_floor := StaticBody3D.new()
	var fshape := CollisionShape3D.new()
	var fbox := BoxShape3D.new()
	fbox.size = Vector3(200, 1, 200)
	fshape.shape = fbox
	sea_floor.add_child(fshape)
	sea_floor.position = Vector3(0, -6.5, 0)
	scene.add_child(sea_floor)
	var rock := StaticBody3D.new()
	var rshape := CollisionShape3D.new()
	var rbox := BoxShape3D.new()
	rbox.size = Vector3(4, 5, 3)
	rshape.shape = rbox
	rock.add_child(rshape)
	rock.position = Vector3(0, 0.0, 0)
	var rmesh := MeshInstance3D.new()
	var rbm := BoxMesh.new()
	rbm.size = rbox.size
	rmesh.mesh = rbm
	var rmat := StandardMaterial3D.new()
	rmat.albedo_color = Color(0.42, 0.4, 0.38)
	rmesh.material_override = rmat
	rock.add_child(rmesh)
	scene.add_child(rock)
	var water := ClassDB.instantiate("BBWater") as Node3D
	water.set("size", Vector2(120, 120))
	water.set("subdivisions", 128)
	water.set("wave_amplitude", amplitude)
	water.set("wave_length", 9.0)
	water.set("wave_count", 3)
	scene.add_child(water)
	var map: Node = null
	if ClassDB.class_exists(&"SurfaceStateMap"):
		map = ClassDB.instantiate(&"SurfaceStateMap")
		map.set("auto_advance", false)
		scene.add_child(map)
	var shore := WaterShore3D.new()
	shore.quality = quality
	shore.target = rock
	water.add_child(shore)
	return {"scene": scene, "water": water, "shore": shore, "cam": cam, "rock": rock, "map": map}


func wait_frames(n: int) -> void:
	for i in n:
		await process_frame


func moisture_near_rock(map: Node) -> float:
	map.call("flush")
	var img: Image = map.call("get_state_image", 0, 0)
	var cell: float = map.call("get_level_cell", 0)
	var size: int = map.call("get_level_size", 0)
	var center: Vector2 = map.call("get_level_centre", 0)
	var best := 0.0
	# Around the rock (a 4 x 3 box): the ring one meter outside.
	for x in range(-4, 5):
		for z in range(-4, 5):
			var wx := x * 0.5
			var wz := z * 0.5
			if absf(wx) < 2.0 and absf(wz) < 1.5:
				continue
			var ix := int(floor((wx - center.x) / cell)) % size
			var iz := int(floor((wz - center.y) / cell)) % size
			best = maxf(best, img.get_pixel(posmod(ix, size), posmod(iz, size)).g)
	return best


func test_scene(amplitude: float, label: String) -> void:
	var s := make_scene(amplitude, WaterShore3D.Quality.MEDIUM)
	var shore: WaterShore3D = s["shore"]
	var gpu := RenderingServer.get_rendering_device() != null
	await wait_frames(4)
	if not gpu:
		check(shore.status.begins_with("wetness only"), "%s: without compute shaders the status says wetness only (%s)" % [label, shore.status])
		var m: Node = s["map"]
		if m != null and amplitude > 0.0:
			for i in 200:
				await process_frame
			var w := moisture_near_rock(m)
			print("      %s: sites %d, moisture near the rock %.3f (backend %s)" % [label, shore.site_count, w, m.call("get_backend")])
			check(shore.site_count > 10 and w > 0.02, "%s: the rock still gets wet without compute shaders (%.3f)" % [label, w])
		(s["scene"] as Node).queue_free()
		await process_frame
		return
	var map: Node = s["map"]
	var max_alive := [0, 0, 0]
	var wet := 0.0
	for i in 420:
		await process_frame
		if i % 30 == 29 and shore.get_gpu() != null:
			var c := shore.get_gpu().count_tracers()
			for k in 3:
				max_alive[k] = maxi(max_alive[k], c[k])
	if map != null:
		wet = moisture_near_rock(map)
	print("      %s: sites %d, most alive: spray %d, foam %d, bubbles %d, moisture near the rock %.3f" % [label, shore.site_count, max_alive[0], max_alive[1], max_alive[2], wet])
	check(shore.status == "GPU", "%s: status is GPU (%s)" % [label, shore.status])
	check(shore.site_count > 10, "%s: sites found around the rock (%d)" % [label, shore.site_count])
	if amplitude > 0.0:
		check(max_alive[0] > 3, "rough: waves hitting the rock throw spray (%d)" % max_alive[0])
		check(max_alive[1] > 3, "rough: foam stays on the water (%d)" % max_alive[1])
		if map != null:
			check(wet > 0.02, "rough: the rock's surroundings are wet in the state map (%.3f)" % wet)
		await shot(s, "/tmp/wfx/shore_rough.png")
	else:
		check(max_alive[0] + max_alive[1] + max_alive[2] == 0, "calm: no tracers (%d)" % (max_alive[0] + max_alive[1] + max_alive[2]))
		if map != null:
			check(wet < 0.04, "calm: only the waterline is damp (%.4f)" % wet)
	(s["scene"] as Node).queue_free()
	await wait_frames(2)


func shot(s: Dictionary, path: String) -> void:
	DirAccess.make_dir_recursive_absolute("/tmp/wfx")
	await wait_frames(3)
	root.get_texture().get_image().save_png(path)


## The pool never grows past its size and the node is cheap with splash_energy 0.
func test_budget() -> void:
	if RenderingServer.get_rendering_device() == null:
		return
	var s := make_scene(0.6, WaterShore3D.Quality.LOW)
	var shore: WaterShore3D = s["shore"]
	await wait_frames(300)
	var c := shore.get_gpu().count_tracers()
	var total: int = c[0] + c[1] + c[2]
	check(total <= shore.get_gpu().capacity, "low quality: tracers %d stay within the pool of %d" % [total, shore.get_gpu().capacity])
	check(shore.site_count <= WaterShore3D.SITES[0], "low quality: sites %d stay within the limit of %d" % [shore.site_count, WaterShore3D.SITES[0]])
	shore.splash_energy = 0.0
	await wait_frames(360)
	c = shore.get_gpu().count_tracers()
	check(c[0] + c[1] + c[2] == 0, "splash_energy 0: everything dies out (%d left)" % (c[0] + c[1] + c[2]))
	(s["scene"] as Node).queue_free()
	await wait_frames(2)
