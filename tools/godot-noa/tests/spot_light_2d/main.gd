extends Node2D

func _ready() -> void:
	var img := Image.create(32, 32, false, Image.FORMAT_RGBA8)
	for y in 32:
		for x in 32:
			img.set_pixel(x, y, Color(0.8, 0.8, 0.8) if (x / 8 + y / 8) % 2 == 0 else Color(0.5, 0.55, 0.6))
	var tex := ImageTexture.create_from_image(img)
	for gx in 38:
		for gy in 13:
			var s := Sprite2D.new()
			s.texture = tex
			s.position = Vector2(gx * 32 + 16, gy * 32 + 16)
			add_child(s)
	var mod := CanvasModulate.new()
	mod.color = Color(0.08, 0.08, 0.12)
	add_child(mod)
	var setups := [
		{"pos": Vector2(60, 200), "rot": 0.0, "cone": 60.0, "inner": 30.0, "fall": 1.0, "ir": 0.0},
		{"pos": Vector2(360, 200), "rot": 0.0, "cone": 90.0, "inner": 0.0, "fall": 2.0, "ir": 0.0},
		{"pos": Vector2(600, 100), "rot": deg_to_rad(60), "cone": 50.0, "inner": 45.0, "fall": 0.6, "ir": 0.3},
		{"pos": Vector2(900, 200), "rot": 0.0, "cone": 360.0, "inner": 360.0, "fall": 1.0, "ir": 0.2},
	]
	for st in setups:
		var l := SpotLight2D.new()
		l.position = st.pos
		l.rotation = st.rot
		l.cone_angle = st.cone
		l.inner_cone_angle = st.inner
		l.falloff = st.fall
		l.inner_radius = st.ir
		l.texture_scale = 1.4
		l.energy = 1.4
		add_child(l)
	for i in 6:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	print("screenshot: ", OS.get_user_data_dir().path_join("spot.png"))
	get_viewport().get_texture().get_image().save_png(OS.get_user_data_dir().path_join("spot.png"))
	get_tree().quit()
