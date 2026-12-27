extends SceneTree
## Measures the back light of the grass and tree shaders with a light behind a quad: the mean linear colour must be the same in
## Forward+, Mobile and Compatibility. Needs a window (xvfb in the cloud):
##   godot --path misc/noa/packages/wind_kit --rendering-method gl_compatibility -s tests/measure_backlight.gd
## Prints "BACKLIGHT grass r g b" and "BACKLIGHT tree r g b". Before the fix Compatibility gave 2.7 times the green of Forward+ (0.0273 against 0.0103), now both 0.0103.

func _initialize() -> void:
	# The shaders include wind_global.gdshaderinc, which reads these global parameters (WindSystem declares them in a game).
	for name in ["wind_strength", "wind_time", "wind_turbulence", "wind_gust_wavelength", "wind_gust_speed", "wind_gustiness"]:
		RenderingServer.global_shader_parameter_add(name, RenderingServer.GLOBAL_VAR_TYPE_FLOAT, 0.0)
	RenderingServer.global_shader_parameter_add("wind_direction", RenderingServer.GLOBAL_VAR_TYPE_VEC3, Vector3(1, 0, 0))
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0.3, 3)
	cam.fov = 20
	root.add_child(cam)
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(0, 180, 0)   # shines from behind the quad towards the camera
	root.add_child(light)
	var quad := MeshInstance3D.new()
	var mesh := QuadMesh.new()
	mesh.size = Vector2(1.0, 0.6)
	mesh.center_offset = Vector3(0, 0.3, 0)
	quad.mesh = mesh
	root.add_child(quad)
	var shaders := {
		"grass": "res://addons/wind_kit/wind_grass.gdshader",
		"tree": "res://addons/wind_kit/wind_tree.gdshader",
	}
	for k in shaders:
		var m := ShaderMaterial.new()
		m.shader = load(shaders[k])
		m.set_shader_parameter("blade_height", 0.6)
		m.set_shader_parameter("amplitude", 0.0)
		# One colour for the whole blade, so that the mix between root and tip colour (done in sRGB in Compatibility) does not play a part.
		m.set_shader_parameter("base_color", Color(0.3, 0.45, 0.2))
		m.set_shader_parameter("tip_color", Color(0.3, 0.45, 0.2))
		m.set_shader_parameter("albedo", Color(0.3, 0.45, 0.2))
		quad.material_override = m
		for i in 12:
			await process_frame
		await RenderingServer.frame_post_draw
		var img := root.get_texture().get_image()
		var c := Vector3()
		var n := 0
		var cx := img.get_width() / 2
		var cy := img.get_height() / 2
		for dy in range(-8, 9, 2):
			for dx in range(-8, 9, 2):
				var p := img.get_pixel(cx + dx, cy + dy).srgb_to_linear()
				c += Vector3(p.r, p.g, p.b)
				n += 1
		c /= n
		print("BACKLIGHT %s %.4f %.4f %.4f" % [k, c.x, c.y, c.z])
	quit()
