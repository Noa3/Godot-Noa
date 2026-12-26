extends Node2D

func _box(pos: Vector2, color: Color) -> Sprite2D:
	var img := Image.create(60, 60, false, Image.FORMAT_RGBA8)
	img.fill(color)
	var s := Sprite2D.new()
	s.texture = ImageTexture.create_from_image(img)
	s.position = pos
	add_child(s)
	return s

func _color_at(img: Image, p: Vector2i) -> String:
	var c := img.get_pixelv(p)
	return "red" if c.r > 0.8 and c.g < 0.2 else ("green" if c.g > 0.8 and c.r < 0.2 else ("blue" if c.b > 0.8 and c.r < 0.2 else "other"))

func _ready() -> void:
	print("layers: ", CanvasItem.get_sorting_layer_names())
	# Case 1: red created FIRST but on a higher layer than green: red must be on top.
	var red := _box(Vector2(50, 50), Color.RED)
	red.sorting_layer = &"Characters"
	var green := _box(Vector2(80, 50), Color.GREEN)
	green.sorting_layer = &"Background"
	# Case 2: same layer, order decides: blue (order 5) on top of red2 (order 1) although created earlier.
	var blue := _box(Vector2(200, 50), Color.BLUE)
	blue.sorting_layer = &"UI"
	blue.order_in_layer = 5
	var red2 := _box(Vector2(230, 50), Color.RED)
	red2.sorting_layer = &"UI"
	red2.order_in_layer = 1
	# Case 3: no layer, plain z_index scene: green z=1 above red z=0 even though green is first.
	var green3 := _box(Vector2(50, 140), Color.GREEN)
	green3.z_index = 1
	var red3 := _box(Vector2(80, 140), Color.RED)
	# Case 4: unlayered node (z 0) vs layer Default: later one wins (tree order); vs Characters layer: layer wins.
	var blue4 := _box(Vector2(200, 140), Color.BLUE)
	blue4.sorting_layer = &"Characters"
	var red4 := _box(Vector2(230, 140), Color.RED)
	for i in range(4):
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	var checks := {
		"layer beats tree order (Characters over Background)": [_color_at(img, Vector2i(65, 50)), "red"],
		"order_in_layer decides inside a layer": [_color_at(img, Vector2i(215, 50)), "blue"],
		"z_index scene unchanged (z=1 over z=0)": [_color_at(img, Vector2i(65, 140)), "green"],
		"unlayered node under a higher layer": [_color_at(img, Vector2i(215, 140)), "blue"],
	}
	var ok := true
	for k in checks:
		var pass_: bool = checks[k][0] == checks[k][1]
		ok = ok and pass_
		print("%s: %s (got %s)" % [k, "OK" if pass_ else "FAIL", checks[k][0]])
	# Changing the layer list must re-sort live: put Background after Characters.
	ProjectSettings.set_setting("rendering/2d/sorting/layers", PackedStringArray(["Characters", "Default", "Background", "UI"]))
	for i in range(3):
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	img = get_viewport().get_texture().get_image()
	var after := _color_at(img, Vector2i(65, 50))
	print("after reordering the list (Background above Characters): ", after, " -> ", "OK" if after == "green" else "FAIL (settings_changed is only emitted by the editor)")
	print("RESULT ", "PASS" if ok else "FAIL")
	img.save_png(OS.get_user_data_dir().path_join("sort.png"))
	get_tree().quit()
