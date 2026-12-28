extends Node3D
# Spot light bounce with BBLight RT probes (found on the PC with Build 62): a spot light in a 12 x 12 m room with the DEFAULT four SDFGI cascades.
# Before the fix the RT probe rays used the light list of the last cascade, which leaves out every light with the default maximum cascade 2, so no positional
# light bounced (the red wall stayed black). SDFGI probes traced with ray tracing (rt_probes) and shaded Direct. Prints the average colour of the
# part of the picture that only gets bounce light (red wall, left, outside the cone). Args: --tilt=deg --cone=deg --ltype=spot|omni|dir --casc=n --closed=1
# --out=png. Run twice, with rendering/global_illumination/bblight/rt_probes 0 (SDF rays) and 2 (RT rays): the red wall values must be close.
func _arg(n: String, d: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--" + n + "="): return a.get_slice("=", 1)
	return d
func _box(pos: Vector3, size: Vector3, col: Color) -> void:
	var m := MeshInstance3D.new(); var b := BoxMesh.new(); b.size = size; m.mesh = b
	var mat := StandardMaterial3D.new(); mat.albedo_color = col; mat.roughness = 1.0; m.material_override = mat; m.position = pos; add_child(m)
func _ready() -> void:
	get_window().size = Vector2i(960, 540)
	var env := Environment.new(); env.background_mode = Environment.BG_COLOR; env.background_color = Color.BLACK
	if _arg("sky", "0") == "1":
		env.background_mode = Environment.BG_SKY; var sk := Sky.new(); sk.sky_material = ProceduralSkyMaterial.new(); env.sky = sk
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED; env.sdfgi_enabled = true; env.sdfgi_use_occlusion = false
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	if _arg("casc", "0") != "0": env.sdfgi_cascades = int(_arg("casc", "0"))
	if _arg("sky0", "0") == "1":
		env.background_mode = Environment.BG_SKY; var sk0 := Sky.new(); var pm := ProceduralSkyMaterial.new(); pm.sky_energy_multiplier = 0.0; pm.sky_top_color = Color.BLACK; pm.sky_horizon_color = Color.BLACK; pm.ground_bottom_color = Color.BLACK; pm.ground_horizon_color = Color.BLACK; sk0.sky_material = pm; env.sky = sk0
	if _arg("ground", "0") == "1": _box(Vector3(0, -0.2, 0), Vector3(60, 0.4, 60), Color(0.85, 0.75, 0.55))
	var we := WorldEnvironment.new(); we.environment = env; add_child(we)
	_box(Vector3(0, -0.1, 0), Vector3(12, 0.2, 12), Color(0.8, 0.8, 0.8))
	_box(Vector3(0, 3, -6), Vector3(12, 6.2, 0.2), Color(0.8, 0.8, 0.8))
	_box(Vector3(-6, 3, 0), Vector3(0.2, 6.2, 12), Color(0.9, 0.1, 0.1))
	_box(Vector3(6, 3, 0), Vector3(0.2, 6.2, 12), Color(0.8, 0.8, 0.8))
	if _arg("closed", "0") == "1":
		_box(Vector3(0, 6.1, 0), Vector3(12.4, 0.2, 12.4), Color(0.8, 0.8, 0.8))
		_box(Vector3(0, 3, 6), Vector3(12, 6.2, 0.2), Color(0.8, 0.8, 0.8))
	var tilt := float(_arg("tilt", "45"))
	var s: Light3D = SpotLight3D.new(); s.light_energy = 8.0; s.shadow_enabled = _arg("shadow", "1") == "1"
	if _arg("ltype", "spot") == "spot":
		(s as SpotLight3D).spot_range = 14.0; (s as SpotLight3D).spot_angle = float(_arg("cone", "30"))
	elif _arg("ltype", "spot") == "omni":
		s = OmniLight3D.new(); s.light_energy = 8.0; s.shadow_enabled = true; (s as OmniLight3D).omni_range = 14.0
	else:
		s = DirectionalLight3D.new(); s.light_energy = 1.0; s.shadow_enabled = true
	s.position = Vector3(2, 4, 3)
	if _arg("bake", "static") == "dynamic": s.light_bake_mode = Light3D.BAKE_DYNAMIC
	if _arg("bake", "static") == "disabled": s.light_bake_mode = Light3D.BAKE_DISABLED
	s.rotation_degrees = Vector3(-90.0 + tilt, 0, 0)   # tilt 0 = straight down, positive tilts the beam towards -z
	add_child(s)
	var cam := Camera3D.new(); cam.position = Vector3(0, 3, 5.5 if _arg("closed", "0") == "1" else 9); cam.look_at_from_position(cam.position, Vector3(0, 1.5, -2)); cam.fov = 75; cam.current = true; add_child(cam)
	for i in 200: await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	var w := img.get_width(); var h := img.get_height()
	var sum := Color(0, 0, 0); var n := 0
	for y in range(int(h * 0.2), int(h * 0.8)):
		for x in range(0, int(w * 0.30)):
			var c := img.get_pixel(x, y); sum += c; n += 1
	var cen := Color(0, 0, 0); var m := 0
	for y in range(int(h * 0.2), int(h * 0.8)):
		for x in range(int(w * 0.35), int(w * 0.95)):
			var c2 := img.get_pixel(x, y); cen += c2; m += 1
	var out := _arg("out", "")
	if out != "": img.save_png(out)
	print("SPOT668 tilt=%s left_wall_mean=(%.4f %.4f %.4f) rest_mean=(%.4f %.4f %.4f)" % [str(tilt), sum.r / n, sum.g / n, sum.b / n, cen.r / m, cen.g / m, cen.b / m])
	get_tree().quit()
