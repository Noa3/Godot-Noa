extends Node3D
# --sun=<0|1 shadow>|none  --sun2=<0|1|none>  --omni=<n>  --omni_shadow=<0|1>  --ambient=<v>
var frames := 0
var cfg := {"sun": "1", "sun2": "none", "omni": "0", "omni_shadow": "0", "ambient": "0.2", "energy": "1.0", "tonemap": "0", "fog": "0", "transparent": "0"}

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv := a.trim_prefix("--").split("=")
		cfg[kv[0]] = kv[1]
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.1, 0.1, 0.1)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	var amb := float(cfg["ambient"])
	env.ambient_light_color = Color(amb, amb, amb)
	env.tonemap_mode = int(cfg["tonemap"])
	env.fog_enabled = cfg["fog"] == "1"
	env.fog_density = 0.05
	env.fog_light_color = Color(0.6, 0.7, 0.8)
	var we := WorldEnvironment.new(); we.environment = env; add_child(we)
	var cam := Camera3D.new(); cam.position = Vector3(0, 6, 0.01); cam.rotation_degrees = Vector3(-90, 0, 0); add_child(cam)
	var plane := MeshInstance3D.new()
	var pm := PlaneMesh.new(); pm.size = Vector2(20, 20); plane.mesh = pm
	var mat := StandardMaterial3D.new(); mat.albedo_color = Color(0.7, 0.7, 0.7)
	if cfg["transparent"] == "1":
		mat.albedo_color.a = 0.6
		mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	plane.material_override = mat
	add_child(plane)
	if cfg["sun"] != "none":
		var s := DirectionalLight3D.new(); s.rotation_degrees = Vector3(-60, 20, 0); s.light_energy = float(cfg["energy"]); s.shadow_enabled = cfg["sun"] == "1"; add_child(s)
	if cfg["sun2"] != "none":
		var s2 := DirectionalLight3D.new(); s2.rotation_degrees = Vector3(-50, 150, 0); s2.light_energy = float(cfg["energy"]) * 0.5; s2.shadow_enabled = cfg["sun2"] == "1"; add_child(s2)
	for i in int(cfg["omni"]):
		var o := OmniLight3D.new(); o.position = Vector3(i * 0.5 - 1.0, 3, 0); o.omni_range = 12; o.light_energy = 1.0; o.shadow_enabled = cfg["omni_shadow"] == "1"; add_child(o)

func _process(_d: float) -> void:
	frames += 1
	if frames == 12:
		await RenderingServer.frame_post_draw
		var img := get_viewport().get_texture().get_image()
		var c := img.get_pixel(160, 120)
		print("PIXEL %s r=%.3f g=%.3f b=%.3f" % [str(cfg), c.r, c.g, c.b])
		get_tree().quit()
