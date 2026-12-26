extends Node3D

# White furnace test for specular energy conservation.
# A white metal sphere (f0 = 1) in a uniform world should look exactly as bright as the world (printed value 1.000),
# at every roughness. Single scattering alone loses energy on rough spheres. Forward+ compensates it already,
# Mobile and Compatibility do it when "rendering/lights_and_shadows/multiscatter_specular/enabled" is on.
#
# User arguments (after "--"):
#   --out=<file.png>   save a screenshot
#   --light            add a directional light and a black world (direct light only) instead of the furnace
#   --frames=<n>       frames to wait (default 8)
#
# Prints the mean brightness of the 10 spheres (roughness 0.1 ... 1.0, left to right), relative to the world, as "FURNACE <renderer> ...".
# With --light the values are plain linear brightness (no reference).

const COUNT := 10

func _ready() -> void:
	var out := ""
	var light := false
	var frames := 8
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
		elif a == "--light":
			light = true
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))

	var env := Environment.new()
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	if light:
		env.background_mode = Environment.BG_COLOR
		env.background_color = Color(0, 0, 0)
		env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
		env.ambient_light_color = Color(0, 0, 0)
		env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
		var sun := DirectionalLight3D.new()
		sun.rotation_degrees = Vector3(-30.0, 0.0, 0.0)
		sun.light_energy = 1.5 # not too bright, so that nothing clips at 1.0
		sun.shadow_enabled = false
		add_child(sun)
	else:
		# A sky of one constant color: it is background, ambient light and reflection at once. The Compatibility renderer
		# needs a sky for reflections. Half bright, so that an energy surplus does not clip at 1.0.
		var sky_shader := Shader.new()
		sky_shader.code = "shader_type sky;\nvoid sky() { COLOR = vec3(0.5); }"
		var sky_material := ShaderMaterial.new()
		sky_material.shader = sky_shader
		var sky := Sky.new()
		sky.sky_material = sky_material
		sky.radiance_size = Sky.RADIANCE_SIZE_64
		env.background_mode = Environment.BG_SKY
		env.sky = sky
		env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
		env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = COUNT * 1.2
	cam.position = Vector3(0, 0, 10)
	add_child(cam)

	var mesh := SphereMesh.new()
	mesh.radius = 0.5
	mesh.height = 1.0
	mesh.radial_segments = 64
	mesh.rings = 32
	for i in COUNT:
		var mat := StandardMaterial3D.new()
		mat.albedo_color = Color(1, 1, 1)
		mat.metallic = 1.0
		mat.roughness = 0.1 * (i + 1)
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.material_override = mat
		mi.position = Vector3((i - (COUNT - 1) / 2.0) * 1.2, 0, 0)
		add_child(mi)

	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	if out != "":
		img.save_png(out)
	var w := img.get_width()
	var h := img.get_height()
	var px_per_unit := h / cam.size
	# The world brightness as it appears on screen (linear), sphere values are divided by it.
	var corner := img.get_pixel(2, 2).srgb_to_linear()
	var reference := (corner.r + corner.g + corner.b) / 3.0
	if light:
		reference = 1.0
	var values := PackedStringArray()
	for i in COUNT:
		var cx := w / 2.0 + (i - (COUNT - 1) / 2.0) * 1.2 * px_per_unit
		var cy := h / 2.0
		# Mean over the inner 60 % of the sphere's disc, weighted by nothing: the whole disc is a fair test of energy.
		var sum := 0.0
		var n := 0
		var rad := 0.3 * px_per_unit
		for y in range(int(cy - rad), int(cy + rad) + 1):
			for x in range(int(cx - rad), int(cx + rad) + 1):
				if Vector2(x - cx, y - cy).length() <= rad:
					var c := img.get_pixel(x, y).srgb_to_linear()
					sum += (c.r + c.g + c.b) / 3.0
					n += 1
		values.append("%.3f" % (sum / n / reference))
	var setting := bool(ProjectSettings.get_setting("rendering/lights_and_shadows/multiscatter_specular/enabled", false))
	print("FURNACE ", RenderingServer.get_current_rendering_method(), " multiscatter=", setting, " light=", light, " ", " ".join(values))
	get_tree().quit()
