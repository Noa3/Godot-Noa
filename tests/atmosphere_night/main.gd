extends Node3D

# The night sky texture of AtmosphereSkyMaterial without a sun: a flat texture of the sRGB value 0.2 (linear 0.0331) must show the same
# in Forward+, Mobile and Compatibility. Prints "NIGHT sky=<mean linear value> (expected 0.0331)".
# User arguments (after "--"): --frames=N

func _ready() -> void:
	var frames := 20
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--frames="):
			frames = int(a.substr(9))
	var img := Image.create(8, 4, false, Image.FORMAT_RGB8)
	img.fill(Color(0.2, 0.2, 0.2))
	var mat := AtmosphereSkyMaterial.new()
	mat.night_sky = ImageTexture.create_from_image(img)
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = Sky.new()
	env.sky.sky_material = mat
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.rotation_degrees = Vector3(30, 0, 0)
	add_child(cam)
	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var im := get_viewport().get_texture().get_image()
	var c := im.get_pixel(im.get_width() / 2, im.get_height() / 2).srgb_to_linear()
	print("NIGHT sky=%.4f (expected 0.0331) ok=%s" % [c.r, str(absf(c.r - 0.0331) < 0.004)])
	get_tree().quit()
