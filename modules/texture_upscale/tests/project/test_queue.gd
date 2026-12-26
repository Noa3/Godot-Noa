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


## Copies the imported small_fixture.png and changes the size in its header to 256, like the exporter does.
## Returns "" (and the check is skipped) if the fixture was not made, see make_fixture.gd.
func make_small_export() -> String:
	var cfg := ConfigFile.new()
	if cfg.load("res://small_fixture.png.import") != OK or not cfg.has_section_key("remap", "path"):
		print("SKIP  exported smaller: run make_fixture.gd and --import first")
		return ""
	var bytes := FileAccess.get_file_as_bytes(cfg.get_value("remap", "path"))
	if bytes.size() < 44:
		print("SKIP  exported smaller: imported file not found")
		return ""
	bytes.encode_u32(8, 256)
	bytes.encode_u32(12, 256)
	var out := FileAccess.open("user://small_export.ctex", FileAccess.WRITE)
	out.store_buffer(bytes)
	out.close()
	return "user://small_export.ctex"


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

	# A texture that was exported at a lower resolution: the file is 64 pixels, the header says 256. The queue must go by
	# the 64 stored pixels (a quad of 2 units at distance 3 shows 140 pixels per unit; 32 texels per unit are blown up
	# 4.4 times, while the reported 128 per unit would give only 1.1 and nothing would happen).
	queue.release_all()
	var small_path := make_small_export()
	if small_path != "":
		var small_tex: Texture2D = load(small_path)
		check(small_tex != null and small_tex.get_width() == 256 and small_tex.get_image().get_width() == 64, "fixture: reports 256, stores 64")
		mat.albedo_texture = small_tex
		camera.position = Vector3(0, 0, 3)
		var got_small := await wait_for(func(): return queue.get_scale_for_path(small_path) == 4, 20.0)
		check(got_small and mat.albedo_texture != small_tex and mat.albedo_texture.get_width() == 256 and mat.albedo_texture.get_image().get_width() == 256, "exported smaller: sharpened by the stored size, back to 256 pixels")
		camera.position = Vector3(0, 0, 50)
		var small_back := await wait_for(func(): return mat.albedo_texture == small_tex, 10.0)
		check(small_back, "exported smaller: the small file comes back when far away")
	mat.albedo_texture = tex

	# The shared memory budget (godot_noa/memory/budget/vram_mb): the queue is one of its consumers.
	queue.release_all()
	queue.memory_budget_mb = 0
	var budget_img := Image.create(512, 512, false, Image.FORMAT_RGBA8)
	var budget_rng := RandomNumberGenerator.new()
	budget_rng.seed = 5
	for y in 512:
		for x in 512:
			budget_img.set_pixel(x, y, Color(budget_rng.randf(), budget_rng.randf(), budget_rng.randf()))
	budget_img.save_png("user://queue_budget.png")
	var budget_tex := ImageTexture.create_from_image(budget_img)
	budget_tex.take_over_path("user://queue_budget.png")
	mat.albedo_texture = budget_tex
	camera.position = Vector3(0, 0, 0.5)
	var got_budget := await wait_for(func(): return queue.get_scale_for_path("user://queue_budget.png") == 4, 90.0)
	check(got_budget and queue.get_used_bytes() > 1000000, "budget test: a 2048 pixel texture is held (%d bytes)" % queue.get_used_bytes())
	ProjectSettings.set_setting("godot_noa/memory/budget/vram_mb", 1)
	await get_tree().create_timer(1.0).timeout
	check(queue.get_scale_for_path("user://queue_budget.png") == 4, "over the shared budget, but quality loss is not allowed: nothing is taken back")
	ProjectSettings.set_setting("godot_noa/memory/budget/allow_quality_loss", true)
	var gave_back := await wait_for(func(): return queue.get_scale_for_path("user://queue_budget.png") == 1 and mat.albedo_texture == budget_tex, 10.0)
	check(gave_back and queue.get_used_bytes() == 0, "quality loss allowed: the registry takes the enlarged texture back")
	await get_tree().create_timer(1.5).timeout
	check(queue.get_scale_for_path("user://queue_budget.png") == 1, "and the queue does not make it again while the room is too small")
	ProjectSettings.set_setting("godot_noa/memory/budget/vram_mb", 0)
	ProjectSettings.set_setting("godot_noa/memory/budget/allow_quality_loss", false)
	mat.albedo_texture = tex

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
