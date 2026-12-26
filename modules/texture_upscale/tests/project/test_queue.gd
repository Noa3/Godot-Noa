extends Node3D
## Run: godot --headless --path modules/texture_upscale/tests/project res://test_queue.tscn
## A quad with a 128 pixel texture; the camera comes close, goes away, and the queue must follow.

var failures := 0
var quad: MeshInstance3D
var camera: Camera3D
var queue: TextureUpscaleQueue
var vp: SubViewport
const PATH := "user://queue_tex.png"


func check(ok: bool, what: String) -> void:
	print(("PASS  " if ok else "FAIL  ") + what)
	if not ok:
		failures += 1


func make_texture(path: String, seed_value: int) -> Texture2D:
	var img := Image.create(128, 128, false, Image.FORMAT_RGBA8)
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	for y in 128:
		for x in 128:
			img.set_pixel(x, y, Color(0.5 + 0.4 * sin(x * 0.3) + rng.randf() * 0.05, 0.4 + 0.3 * cos(y * 0.2) + rng.randf() * 0.05, 0.3 + rng.randf() * 0.2))
	img.save_png(path)
	var tex := ImageTexture.create_from_image(img)
	tex.take_over_path(path)
	return tex


func wait_for(cond: Callable, seconds: float) -> bool:
	var t := 0.0
	while t < seconds:
		if cond.call():
			return true
		await get_tree().create_timer(0.05).timeout
		t += 0.05
	return cond.call()


func _ready() -> void:
	# The window of a headless run is tiny, so the scene lives in a viewport of a normal size.
	vp = SubViewport.new()
	vp.size = Vector2i(1152, 648)
	add_child(vp)
	var tex := make_texture(PATH, 1)
	var mat := StandardMaterial3D.new()
	mat.albedo_texture = tex
	quad = MeshInstance3D.new()
	var mesh := QuadMesh.new()
	mesh.size = Vector2(2, 2)
	quad.mesh = mesh
	quad.material_override = mat
	vp.add_child(quad)
	camera = Camera3D.new()
	vp.add_child(camera)
	camera.position = Vector3(0, 0, 50)
	camera.current = true

	queue = TextureUpscaleQueue.new()
	queue.scan_interval = 0.05
	queue.release_delay = 0.3
	queue.get_upscaler().use_cache = false
	vp.add_child(queue)
	print("budget bytes: ", queue.get_budget_bytes())

	# Far away: nothing to do.
	await get_tree().create_timer(0.4).timeout
	check(queue.get_upscaled_count() == 0 and mat.albedo_texture == tex, "far away: the original stays")

	# Behind the camera: not looked at, even when close.
	camera.position = Vector3(0, 0, 1.2)
	camera.rotation = Vector3(0, PI, 0)
	await get_tree().create_timer(0.5).timeout
	check(queue.get_upscaled_count() == 0, "quad behind the camera is left alone")
	camera.rotation = Vector3.ZERO

	# Middle distance: 2x.
	camera.position = Vector3(0, 0, 3)
	var got2 := await wait_for(func(): return queue.get_scale_for_path(PATH) == 2, 15.0)
	check(got2 and mat.albedo_texture != tex and mat.albedo_texture.get_width() == 256, "middle distance: 2x texture in the material")
	check(queue.get_used_bytes() > 0 and queue.get_used_bytes() <= queue.get_budget_bytes(), "used bytes %d inside the budget" % queue.get_used_bytes())

	# Very close: 4x.
	camera.position = Vector3(0, 0, 1.2)
	var got4 := await wait_for(func(): return queue.get_scale_for_path(PATH) == 4, 20.0)
	check(got4 and mat.albedo_texture.get_width() == 512, "close: 4x texture")

	# Away again: the original comes back and the memory is freed.
	camera.position = Vector3(0, 0, 50)
	var back := await wait_for(func(): return queue.get_upscaled_count() == 0 and mat.albedo_texture == tex, 10.0)
	check(back, "far away again: original restored")
	check(queue.get_used_bytes() == 0, "memory given back (%d)" % queue.get_used_bytes())

	# A budget that is too small: nothing is upscaled and nothing breaks.
	queue.release_all()
	queue.memory_budget_mb = 1
	var big_img := Image.create(1024, 1024, false, Image.FORMAT_RGBA8)
	var rng := RandomNumberGenerator.new()
	for y in 1024:
		for x in 1024:
			big_img.set_pixel(x, y, Color(rng.randf(), rng.randf(), rng.randf()))
	big_img.save_png("user://queue_big.png")
	var big_tex := ImageTexture.create_from_image(big_img)
	big_tex.take_over_path("user://queue_big.png")
	mat.albedo_texture = big_tex
	camera.position = Vector3(0, 0, 0.3)
	await get_tree().create_timer(1.5).timeout
	check(queue.get_scale_for_path("user://queue_big.png") == 1 and mat.albedo_texture == big_tex, "result that cannot fit the budget is not made")
	check(queue.get_used_bytes() <= queue.get_budget_bytes(), "still inside the budget")

	# Leaving the tree gives the textures back.
	queue.memory_budget_mb = 0
	mat.albedo_texture = tex
	queue.release_all()
	camera.position = Vector3(0, 0, 3)
	await wait_for(func(): return queue.get_scale_for_path(PATH) == 2, 15.0)
	vp.remove_child(queue)
	check(mat.albedo_texture == tex, "removing the queue restores the original")
	queue.free()

	print("DONE, failures: ", failures)
	get_tree().quit(1 if failures > 0 else 0)
