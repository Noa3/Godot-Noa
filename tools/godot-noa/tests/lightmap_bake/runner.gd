@tool
extends Node3D
# Builds a room with pillars, bakes it with LightmapGI.bake_to_file and prints the stats.
# Arguments after "--": quality=0..3 pillars=N bounces=N denoise=0|1 texel=F(texel scale) probes=0|1 out=name

func _arg(name: String, default):
	for a in OS.get_cmdline_user_args():
		if a.begins_with(name + "="):
			return a.substr(name.length() + 1)
	return default

func _mesh(size: Vector3) -> MeshInstance3D:
	var m := BoxMesh.new()
	m.size = size
	m.add_uv2 = true
	var mi := MeshInstance3D.new()
	mi.mesh = m
	mi.gi_mode = GeometryInstance3D.GI_MODE_STATIC
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.8, 0.75, 0.7)
	m.material = mat
	return mi

func _ready() -> void:
	var quality := int(_arg("quality", "0"))
	var pillars := int(_arg("pillars", "6"))
	var bounces := int(_arg("bounces", "3"))
	var denoise := int(_arg("denoise", "1"))
	var tscale := float(_arg("texel", "1.0"))
	var probes := int(_arg("probes", "0"))
	var out := str(_arg("out", "bake"))
	var root := Node3D.new()
	root.name = "Level"
	add_child(root)
	var floor_m := _mesh(Vector3(20, 0.5, 20))
	floor_m.position = Vector3(0, -0.25, 0)
	root.add_child(floor_m)
	for w in [[Vector3(20, 6, 0.5), Vector3(0, 3, -10)], [Vector3(20, 6, 0.5), Vector3(0, 3, 10)], [Vector3(0.5, 6, 20), Vector3(-10, 3, 0)], [Vector3(0.5, 6, 20), Vector3(10, 3, 0)]]:
		var wm := _mesh(w[0])
		wm.position = w[1]
		root.add_child(wm)
	var ceil_m := _mesh(Vector3(20, 0.5, 20))
	ceil_m.position = Vector3(0, 6.25, 0)
	root.add_child(ceil_m)
	for i in pillars:
		var p := _mesh(Vector3(1, 6, 1))
		p.position = Vector3(-8 + (i % 5) * 4.0, 3, -6 + (i / 5) * 4.0)
		root.add_child(p)
	for i in 3:
		var l := OmniLight3D.new()
		l.position = Vector3(-6 + i * 6, 4, 0)
		l.omni_range = 14
		l.light_energy = 3.0
		l.light_bake_mode = Light3D.BAKE_STATIC
		root.add_child(l)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	sun.light_bake_mode = Light3D.BAKE_STATIC
	root.add_child(sun)
	var lg := LightmapGI.new()
	lg.quality = quality
	lg.texel_scale = tscale
	lg.bounces = bounces
	lg.use_denoiser = denoise == 1
	lg.generate_probes_subdiv = LightmapGI.GENERATE_PROBES_SUBDIV_8 if probes == 1 else LightmapGI.GENERATE_PROBES_DISABLED
	lg.environment_mode = LightmapGI.ENVIRONMENT_MODE_CUSTOM_COLOR
	lg.environment_custom_color = Color(0.3, 0.4, 0.6)
	root.add_child(lg)
	for n in root.get_children():
		n.owner = self
	lg.owner = self
	var t0 := Time.get_ticks_msec()
	var err := lg.bake_to_file(root, "res://" + out + ".lmbake")
	print("BAKE_RESULT err=", err, " wall_msec=", Time.get_ticks_msec() - t0)
	var s := lg.get_last_bake_stats()
	print("STATS ", JSON.stringify(s))
	for ph in s.get("phases", []):
		print("  PHASE %8.1f ms  %s" % [ph["msec"], ph["name"]])
	get_tree().quit(0 if err == OK else 1)
