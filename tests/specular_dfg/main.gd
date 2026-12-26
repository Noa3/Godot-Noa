extends Node3D

# Flat black dielectric squares (only specular is left) under a constant sky of 0.5 linear, tilted so the view angle NdotV is 1.0, 0.5, 0.2 and 0.1.
# Each row is one roughness. Prints "DFG <setting> r=<roughness> <NdotV>:<mean brightness> ...".
# The value is sky * (f0 * (B - A) + A) * (1 + f0 * (1 / B - 1)) with A and B from the table integral (see docs/godot-noa/SPECULAR_DFG.md).
#
# User arguments (after "--"): --out=<file.png>  --frames=<n>

const ROUGHNESS := [0.3, 0.5, 0.8, 1.0]
const NDOTV := [1.0, 0.5, 0.2, 0.1]

func _ready() -> void:
	var out := ""
	var frames := 20
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out = arg.substr(6)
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
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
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

	var quad := QuadMesh.new()
	quad.size = Vector2(0.8, 0.8)
	for row in ROUGHNESS.size():
		for col in NDOTV.size():
			var m := StandardMaterial3D.new()
			m.albedo_color = Color(0, 0, 0)
			m.roughness = ROUGHNESS[row]
			m.metallic_specular = 0.5
			var mi := MeshInstance3D.new()
			mi.mesh = quad
			mi.material_override = m
			mi.position = Vector3((col - 1.5) * 1.1, (1.5 - row) * 1.1, 0)
			mi.rotation = Vector3(acos(NDOTV[col]), 0, 0)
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
	var setting := bool(ProjectSettings.get_setting("rendering/reflections/specular_dfg/height_correlated", false))
	for row in ROUGHNESS.size():
		var line := "DFG height_correlated=%s r=%s" % [setting, ROUGHNESS[row]]
		for col in NDOTV.size():
			var cx := int(w / 2.0 + (col - 1.5) * 1.1 * px)
			var cy := int(h / 2.0 + (row - 1.5) * 1.1 * px)
			var half_h := int(0.3 * px * NDOTV[col])
			var half_w := int(0.3 * px)
			var sum := 0.0
			var n := 0
			for y in range(cy - maxi(half_h, 1), cy + maxi(half_h, 1)):
				for x in range(cx - half_w, cx + half_w):
					sum += img.get_pixel(x, y).srgb_to_linear().r
					n += 1
			line += " %s:%.4f" % [NDOTV[col], sum / n]
		print(line)
	get_tree().quit()
