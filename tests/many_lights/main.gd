extends Node3D
# Many-lights benchmark: a pillar hall with N positional lights, all with shadows.
# Run from this folder, for example:
#   godot --path . -- --lights=100 --kind=mixed --out=m100.json --shot=m100.png
# Options: --lights=N  --kind=omni|spot|area|mixed  --shadows=0|1  --warmup=N  --frames=N
#          --moving=0|1 (a fraction of the lights moves)  --prioritize=0|1 (keep the most important lights and shadow slots)  --budget=0|1 (Light Budget)  --samples=N (1..7)  --ssshadow=0|1 (screen space shadows for lights without a map)
#          --energy=E (default dims with the number of lights)  --range=METERS (light range, default 7)  --taa=0|1  --msaa=0|1
#          --quads=A,B,C,D (shadows per shadow atlas quadrant: 0, 1, 4, 16, 64, 256 or 1024)  --atlas=SIZE
#          --out=FILE (JSON)  --shot=FILE (PNG at the end)  --seed=N
# Results: average and 95th percentile of CPU frame time, GPU render time (if the
# driver reports it), draw calls and objects in view and in shadow passes.

var lights := 100
var kind := "mixed"
var shadows := true
var warmup := 60
var frames := 120
var moving := false
var budget := false
var out_path := ""
var seq_prefix := ""
var shot_path := ""
var seed_value := 7
var light_range := 7.0
var light_energy := 2.0

var cam: Camera3D
var frame := 0
var cpu_ms: Array[float] = []
var gpu_ms: Array[float] = []
var draw_visible: Array[float] = []
var draw_shadow: Array[float] = []
var last_ticks := 0
var movers: Array[Light3D] = []
var vp_rid: RID

func _arg(name: String, default: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--" + name + "="):
			return a.substr(name.length() + 3)
	return default

func _ready() -> void:
	lights = int(_arg("lights", "100"))
	kind = _arg("kind", "mixed")
	shadows = _arg("shadows", "1") == "1"
	warmup = int(_arg("warmup", "60"))
	frames = int(_arg("frames", "120"))
	moving = _arg("moving", "0") == "1"
	budget = _arg("budget", "0") == "1"
	out_path = _arg("out", "")
	shot_path = _arg("shot", "")
	seq_prefix = _arg("seq", "")
	seed_value = int(_arg("seed", "7"))
	light_range = float(_arg("range", "7"))
	# Keep the picture readable: the more lights, the dimmer each one.
	light_energy = float(_arg("energy", str(2.0 * minf(1.0, sqrt(100.0 / maxf(lights, 1.0)) * 7.0 / light_range))))
	vp_rid = get_viewport().get_viewport_rid()
	ProjectSettings.set_setting("rendering/lights_and_shadows/light_budget/prioritize_lights", _arg("prioritize", "0") == "1")
	if budget:
		ProjectSettings.set_setting("rendering/lights_and_shadows/light_budget/enabled", true)
		ProjectSettings.set_setting("rendering/lights_and_shadows/light_budget/samples", int(_arg("samples", "4")))
		ProjectSettings.set_setting("rendering/lights_and_shadows/light_budget/screen_space_shadows", _arg("ssshadow", "1") == "1")
	get_viewport().use_taa = _arg("taa", "0") == "1"
	if _arg("msaa", "0") == "1":
		get_viewport().msaa_3d = Viewport.MSAA_4X
	var atlas := int(_arg("atlas", "0"))
	if atlas > 0:
		get_viewport().positional_shadow_atlas_size = atlas
	var quads := _arg("quads", "")
	if quads != "":
		var parts := quads.split(",")
		var enum_of := {0: 0, 1: 1, 4: 2, 16: 3, 64: 4, 256: 5, 1024: 6}
		for q in 4:
			get_viewport().set_positional_shadow_atlas_quadrant_subdiv(q, enum_of[int(parts[q])])
	RenderingServer.viewport_set_measure_render_time(vp_rid, true)
	_build_scene()
	last_ticks = Time.get_ticks_usec()

func _build_scene() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	var half := 30.0
	# Floor and ceiling.
	var floor_mesh := MeshInstance3D.new()
	var plane := BoxMesh.new()
	plane.size = Vector3(half * 2.0, 0.4, half * 2.0)
	floor_mesh.mesh = plane
	floor_mesh.position = Vector3(0, -0.2, 0)
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.7, 0.7, 0.7)
	mat.roughness = 0.6
	floor_mesh.material_override = mat
	add_child(floor_mesh)
	# Pillars on a grid, so the lights have something to cast shadows with.
	var pillar := BoxMesh.new()
	pillar.size = Vector3(1.2, 6.0, 1.2)
	var step := 5.0
	var x := -half + step * 0.5
	while x < half:
		var z := -half + step * 0.5
		while z < half:
			var mi := MeshInstance3D.new()
			mi.mesh = pillar
			mi.position = Vector3(x + rng.randf_range(-0.5, 0.5), 3.0, z + rng.randf_range(-0.5, 0.5))
			mi.material_override = mat
			add_child(mi)
			z += step
		x += step
	# A dim sun-free environment so only the positional lights count.
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.02, 0.02, 0.03)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.05, 0.05, 0.06)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	# Lights.
	for i in lights:
		var l: Light3D
		var k := kind
		if k == "mixed":
			k = ["omni", "spot", "omni", "area"][i % 4]
		match k:
			"spot":
				var s := SpotLight3D.new()
				s.spot_range = light_range
				s.spot_angle = 55.0
				l = s
			"area":
				var a := AreaLight3D.new()
				a.area_size = Vector2(1.5, 1.5)
				l = a
			_:
				var o := OmniLight3D.new()
				o.omni_range = light_range
				l = o
		l.light_color = Color.from_hsv(rng.randf(), 0.45, 1.0)
		l.light_energy = light_energy
		l.shadow_enabled = shadows
		l.position = Vector3(rng.randf_range(-half, half), rng.randf_range(1.5, 5.0), rng.randf_range(-half, half))
		if l is SpotLight3D:
			l.rotation = Vector3(-PI * 0.5 + rng.randf_range(-0.4, 0.4), rng.randf() * TAU, 0)
		add_child(l)
		if moving and i % 5 == 0:
			movers.append(l)
	cam = Camera3D.new()
	cam.current = true
	cam.fov = 70
	cam.far = 200
	add_child(cam)

func _process(_dt: float) -> void:
	var t := frame * 0.01
	cam.position = Vector3(sin(t) * 18.0, 7.0, cos(t) * 18.0)
	cam.look_at(Vector3(0, 2.0, 0))
	for m in movers:
		m.position.x += sin(frame * 0.05 + m.get_instance_id()) * 0.03
	var now := Time.get_ticks_usec()
	if frame > warmup and frame <= warmup + frames:
		cpu_ms.append((now - last_ticks) / 1000.0)
		gpu_ms.append(RenderingServer.viewport_get_measured_render_time_gpu(vp_rid))
		draw_visible.append(RenderingServer.viewport_get_render_info(vp_rid, RenderingServer.VIEWPORT_RENDER_INFO_TYPE_VISIBLE, RenderingServer.VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME))
		if seq_prefix != "":
			get_viewport().get_texture().get_image().save_png("%s_%02d.png" % [seq_prefix, frame - warmup])
		draw_shadow.append(RenderingServer.viewport_get_render_info(vp_rid, RenderingServer.VIEWPORT_RENDER_INFO_TYPE_SHADOW, RenderingServer.VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME))
	last_ticks = now
	frame += 1
	if frame == warmup + frames + 1:
		_finish()

func _avg(a: Array[float]) -> float:
	if a.is_empty():
		return 0.0
	var s := 0.0
	for v in a:
		s += v
	return s / a.size()

func _p95(a: Array[float]) -> float:
	if a.is_empty():
		return 0.0
	var b: Array[float] = a.duplicate()
	b.sort()
	return b[int(b.size() * 0.95)]

func _finish() -> void:
	var res := {
		"lights": lights, "kind": kind, "shadows": shadows, "moving": moving, "budget": budget,
		"renderer": RenderingServer.get_current_rendering_method(),
		"device": RenderingServer.get_video_adapter_name(),
		"cpu_frame_ms_avg": snappedf(_avg(cpu_ms), 0.01), "cpu_frame_ms_p95": snappedf(_p95(cpu_ms), 0.01),
		"gpu_ms_avg": snappedf(_avg(gpu_ms), 0.01), "gpu_ms_p95": snappedf(_p95(gpu_ms), 0.01),
		"draw_calls_visible_avg": snappedf(_avg(draw_visible), 0.1),
		"draw_calls_shadow_avg": snappedf(_avg(draw_shadow), 0.1),
	}
	print("RESULT ", JSON.stringify(res))
	if out_path != "":
		var f := FileAccess.open(out_path, FileAccess.WRITE)
		f.store_string(JSON.stringify(res, "\t"))
	if shot_path != "":
		get_viewport().get_texture().get_image().save_png(shot_path)
	get_tree().quit()
