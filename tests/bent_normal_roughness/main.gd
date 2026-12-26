extends Node3D

# A mirror sphere (roughness 0) with a bent normal map that tilts away from parts of the reflection, ambient occlusion 1.
# There the specular occlusion divides 0 by the roughness. The sphere is drawn with roughness 0 and again with 0.005, which looks the same.
# Prints "BENT roughness0 bad_pixels=<count of pixels that differ by more than 0.07> max_diff=<largest difference> nan=<pixels that are not finite>".
# The limit is 0.07 because a mirror of roughness 0 and one of 0.005 are not exactly the same picture even where nothing is wrong:
# Forward+ (which this change does not touch) shows up to three pixels on the silhouette of the sphere that differ by up to 0.055,
# on a real GPU as well as in software. The error this test is for gave 0.10 in Mobile and 0.62 in Compatibility (289 and 263 pixels
# over 0.05).
#
# User arguments (after "--"): --out=<file.png>  --frames=<n>  --glow (turn on glow: a NaN pixel then spreads)

func _ready() -> void:
	var out := ""
	var frames := 20
	var with_glow := false
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out = arg.substr(6)
		elif arg == "--glow":
			with_glow = true
		elif arg.begins_with("--frames="):
			frames = int(arg.substr(9))

	var sky_shader := Shader.new()
	# Colors are linear in the Forward renderers and sRGB in Compatibility; a gradient is fine for both.
	sky_shader.code = "shader_type sky;\nvoid sky() { COLOR = vec3(0.2) + vec3(0.5, 0.4, 0.3) * clamp(EYEDIR.y * 0.5 + 0.5, 0.0, 1.0) + vec3(0.3) * step(0.0, EYEDIR.x); }"
	var sky_material := ShaderMaterial.new()
	sky_material.shader = sky_shader
	var sky := Sky.new()
	sky.sky_material = sky_material
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	if with_glow:
		# A single pixel that is not a number spreads over its neighbors in the glow blur.
		env.glow_enabled = true
		env.glow_intensity = 0.5
		env.glow_bloom = 0.2
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 2.5
	cam.position = Vector3(0, 0, 100)
	cam.far = 200.0
	add_child(cam)

	# Bent normal map: a constant direction tilted 70 degrees from the surface normal towards +x.
	var bent := Vector3(sin(deg_to_rad(70.0)), 0.0, cos(deg_to_rad(70.0)))
	var bent_image := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	bent_image.fill(Color(bent.x * 0.5 + 0.5, bent.y * 0.5 + 0.5, bent.z * 0.5 + 0.5, 1))
	var bent_texture := ImageTexture.create_from_image(bent_image)

	var m := StandardMaterial3D.new()
	m.albedo_color = Color(0.8, 0.8, 0.8)
	m.metallic = 1.0
	m.roughness = 0.0
	m.bent_normal_enabled = true
	m.bent_normal_texture = bent_texture
	var mesh := SphereMesh.new()
	mesh.radius = 0.8
	mesh.height = 1.6
	var mi := MeshInstance3D.new()
	mi.mesh = mesh
	mi.material_override = m
	add_child(mi)

	var images := []
	for roughness in [0.0, 0.005]:
		m.roughness = roughness
		for i in frames:
			await get_tree().process_frame
		await RenderingServer.frame_post_draw
		images.append(get_viewport().get_texture().get_image())
	if out != "":
		images[0].save_png(out)
	var a: Image = images[0]
	var b: Image = images[1]
	var bad := 0
	var max_diff := 0.0
	var nan := 0
	for y in a.get_height():
		for x in a.get_width():
			var ca := a.get_pixel(x, y)
			var cb := b.get_pixel(x, y)
			if not (is_finite(ca.r) and is_finite(ca.g) and is_finite(ca.b)):
				nan += 1
				continue
			var d := maxf(absf(ca.r - cb.r), maxf(absf(ca.g - cb.g), absf(ca.b - cb.b)))
			max_diff = maxf(max_diff, d)
			if d > 0.07:
				bad += 1
	print("BENT roughness0 bad_pixels=%d max_diff=%.3f nan=%d" % [bad, max_diff, nan])
	get_tree().quit()
