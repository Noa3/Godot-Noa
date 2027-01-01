@tool
extends Node3D

# Automatic lightmap probe placement, classic against adaptive (rendering/lightmapping/lightmap_gi/adaptive_probe_placement).
# Two rooms of 12 x 4 x 8 m next to each other, 0.4 m thick walls and a 1 m wide door in the wall between them. Bakes the same scene twice with
# generate_probes_subdiv = 8 (quality 0, big texels, so it is quick), once per placement, and counts probes in the baked data:
#   inside  = probes more than 1 cm inside a wall, floor or ceiling box
#   on      = probes within 5 cm of a surface (outside) or within 1 cm inside of it
#   door    = probes within 1.5 m of the middle of the door
#   flat    = probes within 1 m of the middle of the big floor of the far room (plain surface, far from the door)
# Adaptive has to have no probes inside and none on a surface, and more around the door than the classic one.
# Run it in the editor (the bake needs it): godot --editor --path tests/probe_place -- [--subdiv=8] [--levels=2] [--verbose-probes]
# With --verbose on the command line the placement prints its counts ("LightmapGI: adaptive probes: ...").

const WALL := 0.4

var boxes: Array[AABB] = []

func _arg(name: String, default):
	for a in OS.get_cmdline_user_args():
		if a.begins_with(name + "="):
			return a.substr(name.length() + 1)
	return default

func _box(root: Node3D, center: Vector3, size: Vector3, mat: Material) -> void:
	var m := BoxMesh.new()
	m.size = size
	m.add_uv2 = true
	m.material = mat
	var mi := MeshInstance3D.new()
	mi.mesh = m
	mi.gi_mode = GeometryInstance3D.GI_MODE_STATIC
	mi.position = center
	root.add_child(mi)
	boxes.append(AABB(center - size * 0.5, size))

func _build(root: Node3D) -> void:
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.8, 0.75, 0.7)
	# Floor and ceiling over both rooms (x from -12 to 12), z from -4 to 4.
	_box(root, Vector3(0, -WALL / 2, 0), Vector3(24 + 2 * WALL, WALL, 8 + 2 * WALL), mat)
	_box(root, Vector3(0, 4 + WALL / 2, 0), Vector3(24 + 2 * WALL, WALL, 8 + 2 * WALL), mat)
	# Outer walls.
	_box(root, Vector3(0, 2, -4 - WALL / 2), Vector3(24 + 2 * WALL, 4, WALL), mat)
	_box(root, Vector3(0, 2, 4 + WALL / 2), Vector3(24 + 2 * WALL, 4, WALL), mat)
	_box(root, Vector3(-12 - WALL / 2, 2, 0), Vector3(WALL, 4, 8), mat)
	_box(root, Vector3(12 + WALL / 2, 2, 0), Vector3(WALL, 4, 8), mat)
	# Wall between the rooms at x = 0 with a 1 m wide, 2.2 m high door in the middle (z from -0.5 to 0.5).
	_box(root, Vector3(0, 2, -2.25), Vector3(WALL, 4, 3.5), mat)
	_box(root, Vector3(0, 2, 2.25), Vector3(WALL, 4, 3.5), mat)
	_box(root, Vector3(0, 3.1, 0), Vector3(WALL, 1.8, 1.0), mat)

func _stats(points: PackedVector3Array) -> Dictionary:
	var inside := 0
	var on_surface := 0
	var door := 0
	var flat := 0
	var union := boxes[0]
	for b in boxes:
		union = union.merge(b)
	for p in points:
		# The eight corners of the bounds of the bake are always kept so that the probes cover the whole scene: skip them.
		if not union.has_point(p):
			continue
		var is_inside := false
		var is_on := false
		for b in boxes:
			if b.grow(-0.01).has_point(p):
				is_inside = true
			elif b.grow(0.05).has_point(p):
				is_on = true
		if is_inside:
			inside += 1
		elif is_on:
			on_surface += 1
		if p.distance_to(Vector3(0, 1.1, 0)) < 1.5:
			door += 1
		if absf(p.x - 6.0) < 1.0 and absf(p.z) < 1.0 and p.y < 1.0:
			flat += 1
	return {"total": points.size(), "inside": inside, "on": on_surface, "door": door, "flat": flat}

func _bake(root: Node3D, adaptive: bool, subdiv: int, levels: int, name: String) -> Dictionary:
	ProjectSettings.set_setting("rendering/lightmapping/lightmap_gi/adaptive_probe_placement", adaptive)
	ProjectSettings.set_setting("rendering/lightmapping/lightmap_gi/adaptive_probe_levels", levels)
	var lg := LightmapGI.new()
	lg.quality = 0
	lg.texel_scale = 4.0
	lg.bounces = 1
	lg.use_denoiser = false
	lg.generate_probes_subdiv = [LightmapGI.GENERATE_PROBES_SUBDIV_4, LightmapGI.GENERATE_PROBES_SUBDIV_8, LightmapGI.GENERATE_PROBES_SUBDIV_16, LightmapGI.GENERATE_PROBES_SUBDIV_32][clampi(int(log(subdiv / 4.0) / log(2.0) + 0.5), 0, 3)]
	lg.environment_mode = LightmapGI.ENVIRONMENT_MODE_CUSTOM_COLOR
	lg.environment_custom_color = Color(0.3, 0.4, 0.6)
	root.add_child(lg)
	lg.owner = self
	var t0 := Time.get_ticks_msec()
	var err := lg.bake_to_file(root, "res://" + name + ".lmbake")
	var result := {"err": err, "msec": Time.get_ticks_msec() - t0}
	if err == OK and lg.light_data:
		var d: Dictionary = lg.light_data.call("_get_probe_data")
		result.merge(_stats(d["points"]), true)
		if OS.get_cmdline_user_args().has("--dump"):
			var pts: PackedVector3Array = d["points"]
			for p in pts:
				var near_door := p.distance_to(Vector3(0, 1.1, 0)) < 2.5
				var in_box := false
				for b in boxes:
					if b.grow(-0.01).has_point(p):
						in_box = true
				if near_door or in_box:
					print("PROBEDUMP ", name, " ", p, " inside=", in_box)
	root.remove_child(lg)
	lg.free()
	return result

func _ready() -> void:
	await get_tree().process_frame
	var subdiv := int(_arg("--subdiv", "8"))
	var levels := int(_arg("--levels", "2"))
	var root := Node3D.new()
	root.name = "Level"
	add_child(root)
	_build(root)
	for n in root.get_children():
		n.owner = self
	var l := OmniLight3D.new()
	l.position = Vector3(-6, 3, 0)
	l.omni_range = 16
	l.light_bake_mode = Light3D.BAKE_STATIC
	root.add_child(l)
	l.owner = self
	var classic := {"err": 0, "door": 0, "flat": 0}
	if not OS.get_cmdline_user_args().has("--skip_classic"):
		classic = _bake(root, false, subdiv, levels, "classic")
		print("PROBEPLACE classic ", JSON.stringify(classic))
	var adaptive := _bake(root, true, subdiv, levels, "adaptive")
	print("PROBEPLACE adaptive ", JSON.stringify(adaptive))
	var ok: bool = classic.get("err", 1) == OK and adaptive.get("err", 1) == OK
	if ok:
		ok = adaptive["inside"] == 0 and adaptive["on"] == 0 and adaptive["door"] > classic["door"]
		print("PROBEPLACE adaptive has none inside: ", "ok" if adaptive["inside"] == 0 else "FAIL", ", none on a surface: ", "ok" if adaptive["on"] == 0 else "FAIL", ", more at the door (", adaptive["door"], " against ", classic["door"], "): ", "ok" if adaptive["door"] > classic["door"] else "FAIL")
		print("PROBEPLACE plain floor: classic ", classic["flat"], ", adaptive ", adaptive["flat"], " (fewer or equal expected: ", "ok" if adaptive["flat"] <= classic["flat"] else "FAIL", ")")
		ok = ok and adaptive["flat"] <= classic["flat"]
	print("PROBEPLACE done ", "ok" if ok else "FAIL")
	get_tree().quit(0 if ok else 1)
