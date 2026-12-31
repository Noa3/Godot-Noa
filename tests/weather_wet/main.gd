extends Node3D

# SurfaceWeather wet darkening: a flat light ground seen from above, dry and with wetness 1 (no puddles, no snow). The wet overlay
# is a dark layer blended over the ground, so the ratio wet / dry must be the same in all renderers (Compatibility blends in sRGB and
# needs the alpha brought into linear terms). Prints "WET ratio=<wet / dry> (wet_darkening=<d>)".
# User arguments (after "--"): --frames=N

func _frames(n: int) -> void:
	for i in n:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw

func _mean(img: Image) -> float:
	var s := 0.0
	var n := 0
	for y in range(img.get_height() / 2 - 40, img.get_height() / 2 + 40, 4):
		for x in range(img.get_width() / 2 - 60, img.get_width() / 2 + 60, 4):
			s += img.get_pixel(x, y).srgb_to_linear().get_luminance()
			n += 1
	return s / n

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
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-60, 40, 0)
	sun.light_energy = 0.6
	add_child(sun)
	var world := Node3D.new()
	world.name = "World"
	add_child(world)
	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(20, 20)
	ground.mesh = plane
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(0.8, 0.8, 0.8).linear_to_srgb()
	m.roughness = 0.9
	ground.material_override = m
	world.add_child(ground)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 6, 0)
	cam.rotation_degrees = Vector3(-90, 0, 0)
	cam.fov = 30
	add_child(cam)
	cam.current = true
	await _frames(frames)
	var dry := _mean(get_viewport().get_texture().get_image())
	var w = ClassDB.instantiate("SurfaceWeather")
	w.target = NodePath("../World")
	w.puddles = 0.0
	add_child(w)
	w.wetness = 1.0
	await _frames(frames)
	var wet := _mean(get_viewport().get_texture().get_image())
	# Forward+ and Mobile give 0.38; without the Compatibility fix Compatibility gave 0.15.
	print("WET dry=%.4f wet=%.4f ratio=%.3f (wet_darkening=%.2f) ok=%s" % [dry, wet, wet / dry, w.wet_darkening, str(absf(wet / dry - 0.384) < 0.03)])
	get_tree().quit()
