extends Node3D

# Flat matte squares with an ambient occlusion texture of 0.3 under a constant sky of 0.5 linear (ambient light from the sky).
# Albedo (sRGB) 0.1, 0.3, 0.5, 0.7, 0.9 from left to right. Prints "MBAO multi_bounce=<setting> <albedo>:<mean brightness> ..." in linear.
# Without the setting the ambient light is albedo * ao * sky. With it, bright albedo gets back part of the occluded light.
#
# User arguments (after "--"): --out=<file.png>  --frames=<n>  --ao=<0..1>

const ALBEDO := [0.1, 0.3, 0.5, 0.7, 0.9]

func _ready() -> void:
	var out := ""
	var frames := 20
	var ao_value := 0.3
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out = arg.substr(6)
		elif arg.begins_with("--frames="):
			frames = int(arg.substr(9))
		elif arg.begins_with("--ao="):
			ao_value = float(arg.substr(5))

	var sky_shader := Shader.new()
	# The Compatibility renderer reads the colour of a sky shader as sRGB, the other renderers as linear. 0.7354 is 0.5 linear in sRGB.
	var sky_value := 0.7354 if RenderingServer.get_current_rendering_method() == "gl_compatibility" else 0.5
	sky_shader.code = "shader_type sky;\nvoid sky() { COLOR = vec3(%f); }" % sky_value
	var sky_material := ShaderMaterial.new()
	sky_material.shader = sky_shader
	var sky := Sky.new()
	sky.sky_material = sky_material
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 5.0
	cam.position = Vector3(0, 0, 200) # far away: the view vector of the shader is taken from the position, also in orthogonal projection
	cam.far = 400.0
	add_child(cam)

	var ao_image := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	ao_image.fill(Color(ao_value, ao_value, ao_value, 1))
	var ao_texture := ImageTexture.create_from_image(ao_image)
	var quad := QuadMesh.new()
	quad.size = Vector2(0.8, 0.8)
	for i in ALBEDO.size():
		var m := StandardMaterial3D.new()
		m.albedo_color = Color(ALBEDO[i], ALBEDO[i], ALBEDO[i])
		m.roughness = 1.0
		m.metallic_specular = 0.0
		m.ao_enabled = true
		m.ao_texture = ao_texture
		m.ao_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_RED
		var mi := MeshInstance3D.new()
		mi.mesh = quad
		mi.material_override = m
		mi.position = Vector3((i - 2) * 1.0, 0, 0)
		add_child(mi)

	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	if out != "":
		img.save_png(out)
	var w := img.get_width()
	var h := img.get_height()
	var px := h / cam.size
	var setting := bool(ProjectSettings.get_setting("rendering/lights_and_shadows/multi_bounce_occlusion/enabled", false))
	var line := "MBAO multi_bounce=%s ao=%s" % [setting, ao_value]
	for i in ALBEDO.size():
		var cx := int(w / 2.0 + (i - 2) * px)
		var cy := int(h / 2.0)
		var r := int(0.3 * px)
		var sum := 0.0
		var n := 0
		for y in range(cy - r, cy + r):
			for x in range(cx - r, cx + r):
				sum += img.get_pixel(x, y).srgb_to_linear().r
				n += 1
		line += " %s:%.4f" % [ALBEDO[i], sum / n]
	print(line)
	get_tree().quit()
