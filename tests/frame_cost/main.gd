extends Node3D
# GPU/CPU cost of a few representative 3D scenes under different camera motion.
#
# Run (after "--"):  --scene=outdoor|indoor|mixed  --motion=stand|turn|walk|turnwalk
#   --upscale=none|fsr2|fsr3|bilinear  --scale=0.67  --frames=600  --warmup=180
#   --turn=1.5 (degrees per frame)  --walk=0.08 (metres per frame)  --objects=1500
#   --off=ssao,ssil,ssr,sdfgi,fog,glow,shadows,sky,taa  (switch effects off for ablation)
#   --level=auto|low|medium|high|ultra  (apply a RenderQuality level before measuring; "auto" uses
#     RenderQuality.get_recommended_level(); --off then only matters for effects the level allows)
#   --sun_splits=1|2|4  --sun_distance=200  --dir_shadow_size=2048  (sun shadow variants, applied after --level)
#   --sky_radiance=32|64|128|256|512  --sky_mode=automatic|quality|incremental|realtime  --sky_material=procedural|panorama
#     (sky variants: how much of the cost at a quality level is the sky pass, how much the radiance update)
#   --shot=path.png (save the last frame)
# Print the per pass table with the engine flag --gpu-profile; tools/godot-noa/bench/frame_cost/run.py does both.
# Motion is counted in frames, not time, so every run sees the same camera path.

var cfg := {
	"scene": "outdoor", "motion": "stand", "upscale": "none", "scale": "0.67",
	"frames": "600", "warmup": "180", "turn": "1.5", "walk": "0.08", "objects": "1500",
	"off": "", "shot": "", "seed": "7", "level": "",
	"sun_splits": "", "sun_distance": "", "dir_shadow_size": "", "sky_radiance": "", "sky_mode": "", "sky_material": "",
}
var off: PackedStringArray
var cam: Camera3D
var env: Environment
var sun: DirectionalLight3D
var mover: MeshInstance3D
var frame := 0
var yaw := 0.0
var gpu: PackedFloat32Array
var cpu: PackedFloat32Array
var wall: PackedFloat32Array
var last_ticks := 0
var vp: RID


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--") and a.contains("="):
			var kv := a.substr(2).split("=", true, 1)
			cfg[kv[0]] = kv[1]
	off = String(cfg["off"]).split(",", false)
	var rng := RandomNumberGenerator.new()
	rng.seed = int(cfg["seed"])
	env = Environment.new()
	_build_environment()
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	cam = Camera3D.new()
	cam.fov = 75.0
	cam.far = 600.0
	cam.position = Vector3(0, 1.7, 0)
	add_child(cam)
	var scene: String = cfg["scene"]
	if scene == "outdoor" or scene == "mixed":
		_build_outdoor(rng)
	if scene == "indoor" or scene == "mixed":
		_build_indoor(rng)
	_setup_viewport()
	_apply_level()
	_apply_sun_variants()
	vp = get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(vp, true)
	last_ticks = Time.get_ticks_usec()


func _apply_sun_variants() -> void:
	if sun == null:
		return
	match String(cfg["sun_splits"]):
		"1": sun.directional_shadow_mode = DirectionalLight3D.SHADOW_ORTHOGONAL
		"2": sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
		"4": sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	if cfg["sun_distance"] != "":
		sun.directional_shadow_max_distance = float(cfg["sun_distance"])
	if cfg["dir_shadow_size"] != "":
		RenderingServer.directional_shadow_atlas_set_size(int(cfg["dir_shadow_size"]), false)


func _apply_level() -> void:
	var name: String = cfg["level"]
	if name == "":
		return
	if not ClassDB.class_exists("RenderQuality"):
		push_error("this build has no RenderQuality module")
		return
	var rq = Engine.get_singleton("RenderQuality")
	var level := 0
	match name:
		"auto": level = rq.get_recommended_level()
		"low": level = 1
		"medium": level = 2
		"high": level = 3
		"ultra": level = 4
	rq.set_level(level)
	print("FRAMECOST level ", rq.get_level_name(level), " ", rq.get_hardware_summary())


func _build_environment() -> void:
	env.background_mode = Environment.BG_SKY if not off.has("sky") else Environment.BG_COLOR
	env.background_color = Color(0.45, 0.6, 0.8)
	var sky := Sky.new()
	if cfg["sky_material"] == "panorama":
		# A plain gradient, no procedural shader: what is left of the sky when its shader costs nothing.
		var img := Image.create(64, 32, false, Image.FORMAT_RGBH)
		for y in 32:
			for x in 64:
				img.set_pixel(x, y, Color(0.45, 0.6, 0.8).lerp(Color(0.2, 0.3, 0.5), float(y) / 31.0))
		var pm := PanoramaSkyMaterial.new()
		pm.panorama = ImageTexture.create_from_image(img)
		sky.sky_material = pm
	else:
		sky.sky_material = ProceduralSkyMaterial.new()
	if cfg["sky_radiance"] != "":
		sky.radiance_size = {"32": Sky.RADIANCE_SIZE_32, "64": Sky.RADIANCE_SIZE_64, "128": Sky.RADIANCE_SIZE_128,
			"256": Sky.RADIANCE_SIZE_256, "512": Sky.RADIANCE_SIZE_512}[cfg["sky_radiance"]]
	if cfg["sky_mode"] != "":
		sky.process_mode = {"automatic": Sky.PROCESS_MODE_AUTOMATIC, "quality": Sky.PROCESS_MODE_QUALITY,
			"incremental": Sky.PROCESS_MODE_INCREMENTAL, "realtime": Sky.PROCESS_MODE_REALTIME}[cfg["sky_mode"]]
	env.sky = sky
	env.tonemap_mode = Environment.TONE_MAPPER_ACES
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.ssao_enabled = not off.has("ssao")
	env.ssil_enabled = not off.has("ssil")
	env.ssr_enabled = not off.has("ssr")
	env.sdfgi_enabled = not off.has("sdfgi")
	env.glow_enabled = not off.has("glow")
	env.volumetric_fog_enabled = not off.has("fog")
	env.volumetric_fog_density = 0.01
	env.volumetric_fog_temporal_reprojection_enabled = true


func _setup_viewport() -> void:
	var v := get_viewport()
	v.use_taa = not off.has("taa")
	var mode: String = cfg["upscale"]
	if mode == "none":
		return
	v.scaling_3d_scale = float(cfg["scale"])
	match mode:
		"bilinear": v.scaling_3d_mode = Viewport.SCALING_3D_MODE_BILINEAR
		"fsr2": v.scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR2
		"fsr3":
			# Only exists in builds with FSR 3.1; look the value up so the script still parses elsewhere.
			var id := ClassDB.class_get_integer_constant("Viewport", "SCALING_3D_MODE_FSR3")
			if id == 0:
				push_error("this build has no FSR3, using FSR2")
				v.scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR2
			else:
				v.scaling_3d_mode = id as Viewport.Scaling3DMode


func _mat(c: Color, rough: float, metal: float) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = c
	m.roughness = rough
	m.metallic = metal
	return m


func _build_outdoor(rng: RandomNumberGenerator) -> void:
	sun = DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	sun.shadow_enabled = not off.has("shadows")
	sun.directional_shadow_max_distance = 200.0
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	add_child(sun)
	var ground := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(600, 600)
	ground.mesh = pm
	ground.material_override = _mat(Color(0.35, 0.4, 0.3), 0.9, 0.0)
	add_child(ground)
	var mats: Array[StandardMaterial3D] = []
	for i in 12:
		mats.append(_mat(Color.from_hsv(rng.randf(), 0.4, 0.8), rng.randf_range(0.2, 0.9), 0.0 if i % 4 else 0.8))
	var trunk := CylinderMesh.new()
	trunk.top_radius = 0.25
	trunk.bottom_radius = 0.35
	trunk.height = 4.0
	var crown := SphereMesh.new()
	crown.radius = 2.2
	crown.height = 4.0
	var box := BoxMesh.new()
	box.size = Vector3(6, 8, 6)
	var n := int(cfg["objects"])
	for i in n:
		var p := Vector3(rng.randf_range(-250, 250), 0, rng.randf_range(-250, 250))
		if p.length() < 4.0:
			continue
		var kind := rng.randi() % 8
		var mi := MeshInstance3D.new()
		if kind == 0:
			mi.mesh = box
			mi.position = p + Vector3(0, 4, 0)
			mi.scale = Vector3(rng.randf_range(0.6, 2.0), rng.randf_range(0.5, 2.5), rng.randf_range(0.6, 2.0))
		else:
			mi.mesh = trunk
			mi.position = p + Vector3(0, 2, 0)
			var c := MeshInstance3D.new()
			c.mesh = crown
			c.position = Vector3(0, 4.0, 0)
			c.material_override = mats[rng.randi() % mats.size()]
			mi.add_child(c)
		mi.material_override = mats[rng.randi() % mats.size()]
		add_child(mi)
	# One mover so the scene is not perfectly still.
	mover = MeshInstance3D.new()
	var sm := SphereMesh.new()
	sm.radius = 0.6
	sm.height = 1.2
	mover.mesh = sm
	mover.material_override = _mat(Color(0.9, 0.2, 0.1), 0.3, 0.0)
	add_child(mover)


func _build_indoor(rng: RandomNumberGenerator) -> void:
	var origin := Vector3(0, 0, 0) if cfg["scene"] == "indoor" else Vector3(0, 0, -40)
	var wall_mat := _mat(Color(0.75, 0.72, 0.68), 0.8, 0.0)
	var floor_mat := _mat(Color(0.3, 0.3, 0.32), 0.15, 0.0)
	var room := Node3D.new()
	room.position = origin
	add_child(room)
	var parts := [
		[Vector3(30, 0.3, 30), Vector3(0, -0.15, 0), floor_mat],
		[Vector3(30, 0.3, 30), Vector3(0, 6.15, 0), wall_mat],
		[Vector3(30, 6, 0.3), Vector3(0, 3, -15), wall_mat],
		[Vector3(30, 6, 0.3), Vector3(0, 3, 15), wall_mat],
		[Vector3(0.3, 6, 30), Vector3(-15, 3, 0), wall_mat],
		[Vector3(0.3, 6, 30), Vector3(15, 3, 0), wall_mat],
	]
	for p in parts:
		var mi := MeshInstance3D.new()
		var b := BoxMesh.new()
		b.size = p[0]
		mi.mesh = b
		mi.position = p[1]
		mi.material_override = p[2]
		room.add_child(mi)
	for x in 5:
		for z in 5:
			var pil := MeshInstance3D.new()
			var cm := CylinderMesh.new()
			cm.top_radius = 0.4
			cm.bottom_radius = 0.4
			cm.height = 6.0
			pil.mesh = cm
			pil.position = Vector3(-12 + x * 6, 3, -12 + z * 6)
			pil.material_override = _mat(Color.from_hsv(rng.randf(), 0.3, 0.8), 0.4, 0.0 if (x + z) % 3 else 0.9)
			room.add_child(pil)
	for i in 8:
		var o := OmniLight3D.new()
		o.position = Vector3(rng.randf_range(-12, 12), 4.5, rng.randf_range(-12, 12))
		o.omni_range = 14.0
		o.light_energy = 1.5
		o.light_color = Color.from_hsv(rng.randf(), 0.25, 1.0)
		o.shadow_enabled = not off.has("shadows")
		room.add_child(o)
	for i in 4:
		var s := SpotLight3D.new()
		s.position = Vector3(rng.randf_range(-10, 10), 5.5, rng.randf_range(-10, 10))
		s.rotation_degrees = Vector3(-90, 0, 0)
		s.spot_range = 12.0
		s.spot_angle = 50.0
		s.light_energy = 3.0
		s.shadow_enabled = not off.has("shadows")
		room.add_child(s)
	for i in 2:
		var rp := ReflectionProbe.new()
		rp.position = Vector3(-7 + i * 14, 3, 0)
		rp.size = Vector3(14, 6, 30)
		rp.update_mode = ReflectionProbe.UPDATE_ONCE
		room.add_child(rp)
	if cfg["scene"] == "indoor":
		var cam_start := Vector3(0, 1.7, 0)
		cam.position = cam_start


func _process(_delta: float) -> void:
	var now := Time.get_ticks_usec()
	var motion: String = cfg["motion"]
	if frame > 0:
		wall.append((now - last_ticks) / 1000.0)
	last_ticks = now
	if motion == "turn" or motion == "turnwalk":
		yaw += float(cfg["turn"])
		cam.rotation_degrees = Vector3(0, yaw, 0)
	if motion == "walk" or motion == "turnwalk":
		# Walk in a big circle so the camera stays in the scene.
		var a := frame * float(cfg["walk"]) / 40.0
		cam.position = Vector3(cos(a) * 40.0, 1.7, sin(a) * 40.0) if cfg["scene"] != "indoor" else Vector3(sin(a) * 10.0, 1.7, cos(a * 0.5) * 8.0)
		if motion == "walk":
			cam.rotation_degrees = Vector3(0, -rad_to_deg(a), 0)
	if mover:
		mover.position = Vector3(8.0 * sin(frame * 0.02), 0.6, -6.0 + 3.0 * cos(frame * 0.02))
	if frame >= int(cfg["warmup"]):
		gpu.append(RenderingServer.viewport_get_measured_render_time_gpu(vp))
		cpu.append(RenderingServer.viewport_get_measured_render_time_cpu(vp))
	frame += 1
	if frame >= int(cfg["warmup"]) + int(cfg["frames"]):
		_finish()


func _stat(a: PackedFloat32Array) -> Dictionary:
	if a.is_empty():
		return {"avg": 0.0, "p95": 0.0, "max": 0.0}
	var s := a.duplicate()
	s.sort()
	var sum := 0.0
	for v in s:
		sum += v
	return {"avg": sum / s.size(), "p95": s[int(s.size() * 0.95)], "max": s[s.size() - 1]}


func _finish() -> void:
	set_process(false)
	if cfg["shot"] != "":
		get_viewport().get_texture().get_image().save_png(cfg["shot"])
	var g := _stat(gpu)
	var c := _stat(cpu)
	var w := _stat(wall.slice(int(cfg["warmup"])))
	# Some drivers (for example RADV on an integrated GPU) report no GPU timestamps: every sample is 0.
	var gpu_ok: bool = g.max > 0.0
	var gpu_text := "gpu avg=%.3f p95=%.3f max=%.3f" % [g.avg, g.p95, g.max] if gpu_ok else "gpu unavailable (GPU timestamps unavailable)"
	print("FRAMECOST scene=%s motion=%s upscale=%s off=%s frames=%d | %s | cpu avg=%.3f p95=%.3f | wall avg=%.3f p95=%.3f max=%.3f" % [
		cfg["scene"], cfg["motion"], cfg["upscale"], cfg["off"], gpu.size(),
		gpu_text, c.avg, c.p95, w.avg, w.p95, w.max])
	get_tree().quit()
