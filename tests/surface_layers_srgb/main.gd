extends Node3D

# SurfaceLayerMaterial: where the layer lies depends on the brightness of its albedo texture (height_blend). That brightness is a linear
# value in Forward+/Mobile and an sRGB value in Compatibility unless the shader decodes it. A plane tilted by 45 degrees, a mid gray
# layer texture (sRGB 0.5), coverage 0.17, sharpness 32, no noise: with the brightness read correctly the layer does not reach this plane in any renderer
# (mean = the dark ground only, about 0.014); with the sRGB value it covers the whole plane in Compatibility. Prints "LAYER mean=<r g b> layer=<yes/no>".
# User arguments (after "--"): --frames=N

func _ready() -> void:
	var frames := 20
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--frames="):
			frames = int(a.substr(9))
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 0.5
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-30, 0, 0)
	add_child(light)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 4)
	cam.fov = 20
	add_child(cam)
	var plane := MeshInstance3D.new()
	var mesh := QuadMesh.new()
	mesh.size = Vector2(2, 2)
	plane.mesh = mesh
	plane.rotation_degrees = Vector3(-45, 0, 0)   # the normal points up and towards the camera
	var ground := StandardMaterial3D.new()
	ground.albedo_color = Color(0.02, 0.02, 0.02)
	plane.material_override = ground
	var img := Image.create(8, 8, false, Image.FORMAT_RGB8)
	img.fill(Color(0.5, 0.5, 0.5))
	var layer := SurfaceLayerMaterial.new()
	layer.albedo = Color(1, 1, 1)
	layer.albedo_texture = ImageTexture.create_from_image(img)
	layer.coverage = 0.17
	layer.noise_strength = 0.0
	layer.height_blend = 0.3
	layer.sharpness = 32.0
	layer.world_space = true
	plane.material_overlay = layer
	add_child(plane)
	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var im := get_viewport().get_texture().get_image()
	var c := Vector3()
	var n := 0
	for dy in range(-30, 31, 3):
		for dx in range(-30, 31, 3):
			var p := im.get_pixel(im.get_width() / 2 + dx, im.get_height() / 2 + dy).srgb_to_linear()
			c += Vector3(p.r, p.g, p.b)
			n += 1
	c /= n
	print("LAYER mean=%.4f %.4f %.4f layer=%s" % [c.x, c.y, c.z, "yes" if c.x > 0.03 else "no"])
	get_tree().quit()
