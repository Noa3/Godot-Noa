extends Node
# Smoke test for an engine built with disable_3d=yes: the camera stack has to exist and draw a 2D overlay (no 3D type is used here).
# Prints "RESULT PASS" or "RESULT FAIL" and quits.

var failures := 0


func check(name: String, ok: bool, detail := "") -> void:
	print(("ok   " if ok else "FAIL ") + name + ("  " + detail if detail != "" else ""))
	if not ok:
		failures += 1


func _ready() -> void:
	check("CameraStack class exists", ClassDB.class_exists("CameraStack"))
	check("no 3D in this build (Camera3D missing)", not ClassDB.class_exists("Camera3D"))
	RenderingServer.set_default_clear_color(Color(0.2, 0.2, 0.2))
	var host := SubViewport.new()
	host.size = Vector2i(320, 180)
	host.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(host)
	var world := Node2D.new()
	world.visibility_layer = 0xFFFFF
	host.add_child(world)
	var base := Camera2D.new()
	world.add_child(base)
	var over := Camera2D.new()
	over.enabled = true
	world.add_child(over)
	base.make_current()
	var poly := Polygon2D.new()
	poly.polygon = PackedVector2Array([Vector2(-20, -20), Vector2(20, -20), Vector2(20, 20), Vector2(-20, 20)])
	poly.color = Color(0, 0, 1)
	poly.visibility_layer = 2
	world.add_child(poly)
	var stack := CameraStack.new()
	base.add_child(stack)
	var ov := stack.add_overlay(stack.get_path_to(over))
	ov.canvas_cull_mask = 2
	stack.base_canvas_cull_mask = 1
	for i in 6:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	check("overlay is active", stack.is_overlay_active(0))
	var img := host.get_texture().get_image()
	var c := img.get_pixel(160, 90)
	check("overlay draws the layer-2 square (the base does not see layer 2)", c.b > 0.9 and c.r < 0.1, str(c))
	var corner := img.get_pixel(8, 8)
	check("base shows the clear colour elsewhere", absf(corner.r - 0.2) < 0.07, str(corner))
	print("RESULT " + ("PASS" if failures == 0 else "FAIL (%d)" % failures))
	get_tree().quit(1 if failures else 0)
