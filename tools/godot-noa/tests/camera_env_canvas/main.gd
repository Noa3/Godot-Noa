extends Node

var failures := 0

func check(what: String, ok: bool, extra := "") -> void:
	if not ok:
		failures += 1
	print(("ok   " if ok else "FAIL ") + what + "  " + extra)

func frames(n := 4) -> void:
	for i in n:
		await get_tree().process_frame

func _ready() -> void:
	# A transparent viewport that shows a 3D camera whose OWN environment uses the canvas as background, and no canvas items:
	# the target must be cleared (transparent) before it is copied as the background.
	var host := SubViewport.new()
	host.size = Vector2i(64, 64)
	host.transparent_bg = true
	host.own_world_3d = true
	host.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(host)
	var cam := Camera3D.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_CANVAS
	cam.environment = env
	host.add_child(cam)
	cam.current = true
	# Dirty the target first: an opaque magenta canvas item for a few frames.
	var dirt := ColorRect.new()
	dirt.color = Color(1, 0, 1, 1)
	dirt.size = Vector2(64, 64)
	host.add_child(dirt)
	await frames(5)
	var img := host.get_texture().get_image()
	check("dirty target shows the magenta canvas item", img.get_pixel(32, 32).is_equal_approx(Color(1, 0, 1, 1)), str(img.get_pixel(32, 32)))
	dirt.queue_free()
	await frames(5)
	img = host.get_texture().get_image()
	var px := img.get_pixel(32, 32)
	check("camera environment with canvas background: the target was cleared first (transparent)", px.a < 0.01, str(px))
	print("RESULT ", "PASS" if failures == 0 else "FAIL")
	get_tree().quit(1 if failures else 0)
