extends Node3D

# Tree canopy seen from below, lit by the sky only (default) or by the sky and a sun (--sun=<energy>).
# Options: --backlight=0|1 (leaf material with BACKLIGHT), --lm=1 (lightmap probe instead of sky, not used here),
#          --sdfgi=1 (SDFGI on), --cam=under|side, --out=<png>, --leafcol=r,g,b
# Prints MEAN_LIN (mean linear colour of the whole picture) and MEAN_LEAF_LIN (the middle of the picture, where the leaves are).

func _arg(n: String, d: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--" + n + "="):
			return a.substr(n.length() + 3)
	return d

func _ready() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	var sm := ProceduralSkyMaterial.new()
	sm.sky_top_color = Color(0.25, 0.45, 0.85)
	sm.sky_horizon_color = Color(0.6, 0.7, 0.85)
	sm.ground_bottom_color = Color(0.2, 0.17, 0.12)
	sm.ground_horizon_color = Color(0.5, 0.5, 0.5)
	sm.sun_angle_max = 0.0
	sm.sky_energy_multiplier = 1.0
	sky.sky_material = sm
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	env.sdfgi_enabled = _arg("sdfgi", "0") == "1"
	if env.sdfgi_enabled:
		env.sdfgi_cascades = 3
		env.sdfgi_use_occlusion = true
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun_e := float(_arg("sun", "0"))
	if sun_e > 0.0:
		var sun := DirectionalLight3D.new()
		sun.light_energy = sun_e
		sun.shadow_enabled = true
		sun.rotation_degrees = Vector3(-60, 30, 0)
		add_child(sun)

	# Ground
	var ground := MeshInstance3D.new()
	var gm := BoxMesh.new()
	gm.size = Vector3(40, 0.2, 40)
	ground.mesh = gm
	ground.position = Vector3(0, -0.1, 0)
	var gmat := StandardMaterial3D.new()
	gmat.albedo_color = Color(0.45, 0.4, 0.3)
	ground.material_override = gmat
	add_child(ground)

	# Trunk
	var trunk := MeshInstance3D.new()
	var tm := CylinderMesh.new()
	tm.top_radius = 0.15
	tm.bottom_radius = 0.25
	tm.height = 3.0
	trunk.mesh = tm
	trunk.position = Vector3(0, 1.5, 0)
	var tmat := StandardMaterial3D.new()
	tmat.albedo_color = Color(0.3, 0.2, 0.12)
	trunk.material_override = tmat
	add_child(trunk)

	# Canopy: double sided leaf cards in a dome
	var leaf := StandardMaterial3D.new()
	var lc := _arg("leafcol", "0.18,0.42,0.08").split(",")
	leaf.albedo_color = Color(float(lc[0]), float(lc[1]), float(lc[2]))
	leaf.cull_mode = BaseMaterial3D.CULL_DISABLED
	if _arg("backlight", "1") == "1":
		leaf.backlight_enabled = true
		leaf.backlight = Color(0.6, 1.0, 0.35)
	var quad := QuadMesh.new()
	quad.size = Vector2(0.6, 0.6)
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.mesh = quad
	var n := 900
	mm.instance_count = n
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for i in n:
		var d := Vector3(rng.randf_range(-1, 1), rng.randf_range(0.1, 1), rng.randf_range(-1, 1)).normalized()
		var p := Vector3(0, 3.2, 0) + d * rng.randf_range(1.2, 2.6) * Vector3(1.4, 0.8, 1.4)
		var b := Basis.looking_at(Vector3(rng.randf_range(-1, 1), rng.randf_range(-1, 1), rng.randf_range(-1, 1)).normalized())
		mm.set_instance_transform(i, Transform3D(b, p))
	var mmi := MultiMeshInstance3D.new()
	mmi.multimesh = mm
	mmi.material_override = leaf
	add_child(mmi)

	var cam := Camera3D.new()
	if _arg("cam", "under") == "under":
		cam.position = Vector3(2.2, 0.5, 2.2)
		cam.look_at_from_position(cam.position, Vector3(0, 3.4, 0))
	else:
		cam.position = Vector3(0, 3.0, 9)
		cam.look_at_from_position(cam.position, Vector3(0, 3.0, 0))
	cam.fov = 70
	cam.current = true
	add_child(cam)

	var vp := get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(vp, true)
	for i in 30:
		await get_tree().process_frame
	# GPU and CPU render time of the viewport, averaged over --frames frames (0 where the renderer cannot measure it).
	var gpu := 0.0
	var cpu := 0.0
	var frames := int(_arg("frames", "60"))
	for i in frames:
		await RenderingServer.frame_post_draw
		gpu += RenderingServer.viewport_get_measured_render_time_gpu(vp)
		cpu += RenderingServer.viewport_get_measured_render_time_cpu(vp)
	print("RENDER_MS gpu=%.3f cpu=%.3f" % [gpu / frames, cpu / frames])
	var img := get_viewport().get_texture().get_image()
	var w := img.get_width()
	var h := img.get_height()
	var sum := Color(0, 0, 0)
	var cnt := 0
	var sum_c := Color(0, 0, 0)
	var cnt_c := 0
	for y in range(0, h, 2):
		for x in range(0, w, 2):
			var c := img.get_pixel(x, y).srgb_to_linear()
			sum += c
			cnt += 1
			if x > w * 0.3 and x < w * 0.7 and y > h * 0.3 and y < h * 0.7:
				sum_c += c
				cnt_c += 1
	print("MEAN_LIN (%.5f %.5f %.5f)" % [sum.r / cnt, sum.g / cnt, sum.b / cnt])
	print("MEAN_LEAF_LIN (%.5f %.5f %.5f)" % [sum_c.r / cnt_c, sum_c.g / cnt_c, sum_c.b / cnt_c])
	var out := _arg("out", "")
	if out != "":
		img.save_png(out)
	get_tree().quit()
