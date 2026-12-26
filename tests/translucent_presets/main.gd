extends Node3D

# TranslucentMaterial presets lit from behind by a light with shadows.
#
#   --scene=slab      a slab of --thick_cm thickness: light shining through relative to a thin slab, against the formula
#                     exp(-(thickness / light_distance)^2). Prints "TRANS preset=<p> ...". (--preset=wax|leaf|marble|snow, default wax)
#   --scene=gallery   picture of all four presets, saved to --out
# Needs rendering/environment/subsurface_scattering/exact_thickness=true to follow the formula (Forward+ only).

var args := {}
var cam: Camera3D

func arg(name: String, default: Variant) -> Variant:
	return args.get(name, default)

func _render(frames: int = 12) -> Image:
	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()

func _make_material(preset_name: String) -> TranslucentMaterial:
	var m := TranslucentMaterial.new()
	var presets := {"wax": TranslucentMaterial.PRESET_WAX, "leaf": TranslucentMaterial.PRESET_LEAF, "marble": TranslucentMaterial.PRESET_MARBLE, "snow": TranslucentMaterial.PRESET_SNOW}
	m.preset = presets[preset_name]
	return m

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv: PackedStringArray = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.03, 0.03, 0.04)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.5, 0.55, 0.6)
	env.ambient_light_energy = 0.2
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	env.glow_enabled = arg("hdr", "0") == "1" # makes Compatibility render into a linear intermediate buffer (glow does not change the picture at intensity 0)
	env.glow_intensity = 0.0
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	cam = Camera3D.new()
	cam.fov = 40.0
	add_child(cam)
	cam.current = true
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(0, 0 if arg("front", "0") == "1" else 180, 0)
	light.light_energy = 2.0
	light.shadow_enabled = arg("noshadow", "0") != "1"
	add_child(light)

	var line := ""
	if arg("scene", "slab") == "gallery":
		line = await _gallery()
	elif arg("scene", "slab") == "distance":
		line = await _distance()
	else:
		line = await _slab()
	print(line)
	get_tree().quit()

func _slab() -> String:
	var preset_name: String = arg("preset", "wax")
	var t := float(arg("thick_cm", 1.0)) * 0.01
	var box := BoxMesh.new()
	box.size = Vector3(2, 2, maxf(t, 0.0005))
	var mi := MeshInstance3D.new()
	mi.mesh = box
	if arg("quad", "0") == "1":
		var q := QuadMesh.new() # a single surface, like a leaf card
		q.size = Vector2(2, 2)
		mi.mesh = q
	mi.position = Vector3(0, 0, -3)
	var mat := _make_material(preset_name)
	mi.material_override = mat
	add_child(mi)
	var with_t := await _render()
	mat.set_shader_parameter("sss_strength", 0.0)
	var without := await _render()
	var c := cam.unproject_position(Vector3(0, 0, -3 + t * 0.5))
	var a := 0.0
	var b := 0.0
	for y in range(-20, 20):
		for x in range(-20, 20):
			var pa := with_t.get_pixel(int(c.x) + x, int(c.y) + y).srgb_to_linear()
			var pb := without.get_pixel(int(c.x) + x, int(c.y) + y).srgb_to_linear()
			a += pa.r + pa.g + pa.b
			b += pb.r + pb.g + pb.b
	var dist: float = float(mat.get_shader_parameter("light_distance_cm"))
	return "TRANS preset=%s light_distance_cm=%s thick_cm=%s with=%.4f without=%.4f through_sum=%.4f formula=%.4f" % [preset_name, dist, arg("thick_cm", 1.0), a / 1600.0, b / 1600.0, (a - b) / 1600.0, exp(-pow(float(arg("thick_cm", 1.0)) / dist, 2.0))]

# A leaf card (one double-sided quad, its size grows with the distance so it fills the same part of the picture) at --dist meters,
# default shadow cascades. --mode=backlight (the leaf preset) or --mode=transmittance (shadow-map thickness, the old leaf preset).
# Prints the light through the leaf: with minus without the effect.
func _distance() -> String:
	var dist := float(arg("dist", 5.0))
	var mode: String = arg("mode", "backlight")
	var q := QuadMesh.new()
	q.size = Vector2(dist * 0.8, dist * 0.8)
	var mi := MeshInstance3D.new()
	mi.mesh = q
	mi.position = Vector3(0, 0, -dist)
	var mat := _make_material("leaf")
	if mode == "transmittance":
		mat.set_shader_parameter("sss_strength", 0.8)
		mat.set_shader_parameter("backlight_strength", 0.0)
	if arg("std", "0") == "1": # plain StandardMaterial3D for comparison, prints the center pixel
		var sm := StandardMaterial3D.new()
		sm.albedo_color = Color(0.22, 0.5, 0.1)
		sm.cull_mode = BaseMaterial3D.CULL_DISABLED
		mi.material_override = sm
		add_child(mi)
		var img := await _render()
		var cc := cam.unproject_position(Vector3(0, 0, -dist))
		return "STD center pixel %s" % [img.get_pixel(int(cc.x), int(cc.y))]
	if arg("setcolor", "0") == "1":
		mat.set_shader_parameter("backlight_color", Color(0.5, 0.5, 0.5))
	mi.material_override = mat
	add_child(mi)
	var with_t := await _render()
	mat.set_shader_parameter("sss_strength", 0.0)
	mat.set_shader_parameter("backlight_strength", 0.0)
	var without := await _render()
	var c := cam.unproject_position(Vector3(0, 0, -dist))
	var a := 0.0
	var b := 0.0
	for y in range(-20, 20):
		for x in range(-20, 20):
			var pa := with_t.get_pixel(int(c.x) + x, int(c.y) + y).srgb_to_linear()
			var pb := without.get_pixel(int(c.x) + x, int(c.y) + y).srgb_to_linear()
			a += pa.r + pa.g + pa.b
			b += pb.r + pb.g + pb.b
	if arg("out", "") != "":
		with_t.save_png(arg("out", ""))
	var pw := with_t.get_pixel(int(c.x), int(c.y))
	var po := without.get_pixel(int(c.x), int(c.y))
	return "TRANS distance mode=%s dist=%s through_sum=%.4f raw_with=%s raw_without=%s" % [mode, dist, (a - b) / 1600.0, pw, po]

func _gallery() -> String:
	cam.position = Vector3(0, 0, -0.5)
	for c in get_children():
		if c is DirectionalLight3D:
			c.directional_shadow_max_distance = 2.0 # small objects: keep the shadow map sharp
			c.directional_shadow_mode = DirectionalLight3D.SHADOW_ORTHOGONAL
	var specs := [
		["wax", CylinderMesh.new(), Vector3(-0.42, 0, -2), 0.012],
		["leaf", QuadMesh.new(), Vector3(-0.14, 0, -2), 0.0],
		["marble", BoxMesh.new(), Vector3(0.14, 0, -2), 0.015],
		["snow", SphereMesh.new(), Vector3(0.42, 0, -2), 0.04],
	]
	for s in specs:
		var mesh: Mesh = s[1]
		if mesh is CylinderMesh:
			mesh.top_radius = 0.006
			mesh.bottom_radius = 0.006
			mesh.height = 0.22
		elif mesh is QuadMesh:
			mesh.size = Vector2(0.18, 0.22)
		elif mesh is BoxMesh:
			mesh.size = Vector3(0.18, 0.22, 0.008)
		elif mesh is SphereMesh:
			mesh.radius = 0.04
			mesh.height = 0.08
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.position = s[2]
		var mat := _make_material(s[0])
		if mesh is QuadMesh:
			mat.render_priority = 0
		mi.material_override = mat
		add_child(mi)
	var im := await _render(15)
	if arg("out", "") != "":
		im.save_png(arg("out", ""))
	return "TRANS gallery saved"
