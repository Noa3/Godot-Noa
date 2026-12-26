extends Node3D

# Black dielectric spheres (only specular is left) under a constant sky of brightness 0.5. The ambient colour energy goes down from left to right.
# The reflection of the sky should not depend on how bright the ambient colour is.
# Prints "SPECOCC <setting> e=<energy>:<mean sphere brightness> ...".
# With --ao=<value> the spheres get an ambient occlusion texture of that value (the reflection must stay reduced, by the same amount at every energy).
#
# User arguments (after "--"): --out=<file.png>  --frames=<n>  --ao=<0..1>  --metal (white metal spheres instead of black dielectric ones)

const ENERGIES := [1.0, 0.3, 0.1, 0.03, 0.01]

func _ready() -> void:
	var out := ""
	var frames := 20
	var ao_value := 1.0
	var metal := false
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out = arg.substr(6)
		elif arg == "--metal":
			metal = true
		elif arg.begins_with("--ao="):
			ao_value = float(arg.substr(5))
		elif arg.begins_with("--frames="):
			frames = int(arg.substr(9))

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
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 5.0
	cam.position = Vector3(0, 0, 6)
	add_child(cam)

	var mesh := SphereMesh.new()
	mesh.radius = 0.4
	mesh.height = 0.8
	for i in ENERGIES.size():
		var m := StandardMaterial3D.new()
		m.albedo_color = Color(0, 0, 0)
		m.roughness = 0.3
		m.metallic_specular = 0.5
		if metal:
			m.albedo_color = Color(1, 1, 1)
			m.metallic = 1.0
		if ao_value < 1.0:
			var ao_image := Image.create(4, 4, false, Image.FORMAT_RGBA8)
			ao_image.fill(Color(ao_value, ao_value, ao_value, 1))
			m.ao_enabled = true
			m.ao_texture = ImageTexture.create_from_image(ao_image)
			m.ao_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_RED
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.material_override = m
		mi.position = Vector3((i - 2) * 0.95, 0, 0)
		add_child(mi)

	var results := []
	var img: Image
	for e in ENERGIES.size():
		env.ambient_light_energy = ENERGIES[e]
		for i in frames:
			await get_tree().process_frame
		await RenderingServer.frame_post_draw
		img = get_viewport().get_texture().get_image()
		var w := img.get_width()
		var h := img.get_height()
		var px := h / cam.size
		var cx := int(w / 2.0 + (e - 2) * 0.95 * px)
		var cy := int(h / 2.0)
		var r := int(0.25 * px)
		var sum := 0.0
		var n := 0
		for y in range(cy - r, cy + r):
			for x in range(cx - r, cx + r):
				sum += img.get_pixel(x, y).srgb_to_linear().r
				n += 1
		results.append(sum / n)
		if out != "" and e == ENERGIES.size() - 1:
			img.save_png(out)
	var setting := bool(ProjectSettings.get_setting("rendering/reflections/specular_occlusion/relative_to_environment", false))
	var line := "SPECOCC relative=%s" % setting
	for e in ENERGIES.size():
		line += " e=%s:%.4f" % [ENERGIES[e], results[e]]
	print(line)
	get_tree().quit()
