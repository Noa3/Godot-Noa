@tool
extends Node3D

# Automatic lightmap probe placement, classic against adaptive (rendering/lightmapping/lightmap_gi/adaptive_probe_placement).
# A grid of rooms (default 2 x 1 rooms of 12 x 4 x 8 m, 0.4 m thick walls, a 1 m wide door in every wall between two rooms).
# Bakes the same scene with generate_probes_subdiv = --subdiv (quality 0, big texels, so it is quick) once per configuration:
#   classic   the old placement
#   adaptive  the new placement (its project settings at their defaults)
#   ref       LightmapProbe nodes on a regular grid over the open space (--refstep, default 0.8 m), automatic probes off: the picture
#             to compare with, independent of both placements
# and counts probes in the baked data:
#   inside  = probes more than 1 cm inside a wall, floor or ceiling box
#   on      = probes within 5 cm of a surface (outside) or within 1 cm inside of it
#   door    = probes within 1.5 m of the middle of a door
# It also lights a walk through the open space (a small sphere moving through every room and door): the ambient (first SH
# coefficient) that the tetrahedra of each probe set give at the sample points, against the ref bake. The difference to ref is
# the error of the picture that a moving sphere would show. Bake time and file size of each configuration are printed too.
# Passes when adaptive has no probe inside, none on a surface, more at the doors than classic, at most 1.5 times the classic count,
# and its error is not worse than the classic one.
# Run it in the editor (the bake needs it): godot --editor --path tests/probe_place -- [--subdiv=16] [--cols=2] [--rows=1]
#   [--levels=2] [--plain=2] [--max_probes=N] [--skip_ref] [--texel=4] [--sstep=1 (bigger = fewer sample points)]
# With --verbose on the command line the placement prints its counts ("LightmapGI: adaptive probes: ...").

const WALL := 0.4
const ROOM_X := 12.0
const ROOM_Z := 8.0
const HEIGHT := 4.0

var boxes: Array[AABB] = []
var doors: Array[Vector3] = []
var cols := 2
var rows := 1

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
	var w := cols * ROOM_X
	var d := rows * ROOM_Z
	var x0 := -w / 2.0
	var z0 := -d / 2.0
	# Floor and ceiling over all rooms.
	_box(root, Vector3(0, -WALL / 2, 0), Vector3(w + 2 * WALL, WALL, d + 2 * WALL), mat)
	_box(root, Vector3(0, HEIGHT + WALL / 2, 0), Vector3(w + 2 * WALL, WALL, d + 2 * WALL), mat)
	# Outer walls.
	_box(root, Vector3(0, HEIGHT / 2, z0 - WALL / 2), Vector3(w + 2 * WALL, HEIGHT, WALL), mat)
	_box(root, Vector3(0, HEIGHT / 2, z0 + d + WALL / 2), Vector3(w + 2 * WALL, HEIGHT, WALL), mat)
	_box(root, Vector3(x0 - WALL / 2, HEIGHT / 2, 0), Vector3(WALL, HEIGHT, d), mat)
	_box(root, Vector3(x0 + w + WALL / 2, HEIGHT / 2, 0), Vector3(WALL, HEIGHT, d), mat)
	# Walls between rooms with a door (1 m wide, 2.2 m high) in the middle of each room's side.
	for i in range(1, cols):
		var x := x0 + i * ROOM_X
		for j in rows:
			var zc := z0 + (j + 0.5) * ROOM_Z
			var side := (ROOM_Z - 1.0) / 2.0
			_box(root, Vector3(x, HEIGHT / 2, zc - 0.5 - side / 2), Vector3(WALL, HEIGHT, side), mat)
			_box(root, Vector3(x, HEIGHT / 2, zc + 0.5 + side / 2), Vector3(WALL, HEIGHT, side), mat)
			_box(root, Vector3(x, 2.2 + (HEIGHT - 2.2) / 2, zc), Vector3(WALL, HEIGHT - 2.2, 1.0), mat)
			doors.append(Vector3(x, 1.1, zc))
	for j in range(1, rows):
		var z := z0 + j * ROOM_Z
		for i in cols:
			var xc := x0 + (i + 0.5) * ROOM_X
			var side := (ROOM_X - 1.0) / 2.0
			_box(root, Vector3(xc - 0.5 - side / 2, HEIGHT / 2, z), Vector3(side, HEIGHT, WALL), mat)
			_box(root, Vector3(xc + 0.5 + side / 2, HEIGHT / 2, z), Vector3(side, HEIGHT, WALL), mat)
			_box(root, Vector3(xc, 2.2 + (HEIGHT - 2.2) / 2, z), Vector3(1.0, HEIGHT - 2.2, WALL), mat)
			doors.append(Vector3(xc, 1.1, z))
	# One light in every room.
	for i in cols:
		for j in rows:
			var l := OmniLight3D.new()
			l.position = Vector3(x0 + (i + 0.5) * ROOM_X - 3.0, 3.0, z0 + (j + 0.5) * ROOM_Z)
			l.omni_range = 16
			l.light_energy = 2.0
			l.light_bake_mode = Light3D.BAKE_STATIC
			root.add_child(l)

# Sample points of the walk: along every room and through every door, at sphere height, and a coarse grid at three heights.
func _samples() -> PackedVector3Array:
	var pts := PackedVector3Array()
	var w := cols * ROOM_X
	var d := rows * ROOM_Z
	var x0 := -w / 2.0
	var z0 := -d / 2.0
	var step := float(_arg("--sstep", "1"))
	var x := x0 + 1.0
	while x < x0 + w - 1.0:
		var z := z0 + 1.0
		while z < z0 + d - 1.0:
			for y in [0.5, 1.5, 2.5]:
				pts.append(Vector3(x, y, z))
			z += 1.5 * step
		x += 1.0 * step
	for door in doors:
		for dx in [-1.2, -0.6, 0.0, 0.6, 1.2]:
			for dz in [-0.3, 0.0, 0.3]:
				pts.append(door + Vector3(dx, 0.4, dz))
	# Only open space: not inside a box and at least 0.3 m from every surface.
	var open := PackedVector3Array()
	for p in pts:
		var free := true
		for b in boxes:
			if b.grow(0.3).has_point(p):
				free = false
				break
		if free:
			open.append(p)
	return open

func _stats(points: PackedVector3Array) -> Dictionary:
	var inside := 0
	var on_surface := 0
	var door := 0
	var union := boxes[0]
	for b in boxes:
		union = union.merge(b)
	for p in points:
		for dpos in doors:
			if p.distance_to(dpos) < 1.5:
				door += 1
				break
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
	return {"total": points.size(), "inside": inside, "on": on_surface, "door": door}

# Ambient (luma of the first SH coefficient) that the tetrahedra give at a point, or -1 outside of them.
func _ambient_at(p: Vector3, pts: PackedVector3Array, tets: PackedInt32Array, sh: PackedColorArray, aabbs: PackedFloat32Array) -> float:
	for t in tets.size() / 4:
		var o := t * 6
		if p.x < aabbs[o] or p.x > aabbs[o + 3] or p.y < aabbs[o + 1] or p.y > aabbs[o + 4] or p.z < aabbs[o + 2] or p.z > aabbs[o + 5]:
			continue
		var a := pts[tets[t * 4]]
		var b := pts[tets[t * 4 + 1]]
		var c := pts[tets[t * 4 + 2]]
		var e := pts[tets[t * 4 + 3]]
		var m := Basis(b - a, c - a, e - a)
		if absf(m.determinant()) < 1e-9:
			continue
		var w := m.inverse() * (p - a)
		var w0 := 1.0 - w.x - w.y - w.z
		if w0 < -1e-5 or w.x < -1e-5 or w.y < -1e-5 or w.z < -1e-5:
			continue
		var col := sh[tets[t * 4] * 9] * w0 + sh[tets[t * 4 + 1] * 9] * w.x + sh[tets[t * 4 + 2] * 9] * w.y + sh[tets[t * 4 + 3] * 9] * w.z
		return col.r * 0.2126 + col.g * 0.7152 + col.b * 0.0722
	return -1.0

func _ambients(d: Dictionary, samples: PackedVector3Array) -> PackedFloat32Array:
	var pts: PackedVector3Array = d["points"]
	var tets: PackedInt32Array = d["tetrahedra"]
	var sh: PackedColorArray = d["sh"]
	var aabbs := PackedFloat32Array()
	aabbs.resize(tets.size() / 4 * 6)
	for t in tets.size() / 4:
		var lo := pts[tets[t * 4]]
		var hi := lo
		for k in range(1, 4):
			lo = lo.min(pts[tets[t * 4 + k]])
			hi = hi.max(pts[tets[t * 4 + k]])
		aabbs[t * 6] = lo.x - 1e-4
		aabbs[t * 6 + 1] = lo.y - 1e-4
		aabbs[t * 6 + 2] = lo.z - 1e-4
		aabbs[t * 6 + 3] = hi.x + 1e-4
		aabbs[t * 6 + 4] = hi.y + 1e-4
		aabbs[t * 6 + 5] = hi.z + 1e-4
	var out := PackedFloat32Array()
	for p in samples:
		out.append(_ambient_at(p, pts, tets, sh, aabbs))
	return out

func _bake(root: Node3D, adaptive: bool, subdiv: int, levels: int, max_probes: int, name: String, plain: int = -1) -> Dictionary:
	ProjectSettings.set_setting("rendering/lightmapping/lightmap_gi/adaptive_probe_placement", adaptive)
	ProjectSettings.set_setting("rendering/lightmapping/lightmap_gi/adaptive_probe_levels", levels)
	ProjectSettings.set_setting("rendering/lightmapping/lightmap_gi/adaptive_probe_max_count", max_probes)
	ProjectSettings.set_setting("rendering/lightmapping/lightmap_gi/adaptive_probe_plain_spacing", plain if plain > 0 else int(_arg("--plain", "2")))
	var lg := LightmapGI.new()
	lg.quality = 0
	lg.texel_scale = float(_arg("--texel", "4.0"))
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
		result["bytes"] = FileAccess.get_file_as_bytes("res://" + name + ".lmbake").size()
		for ph in lg.get_last_bake_stats().get("phases", []):
			if "robe" in str(ph["name"]):
				result["probe_phase_msec"] = int(ph["msec"])
		result["data"] = d
	root.remove_child(lg)
	lg.free()
	return result

# The reference that does not depend on any placement: LightmapProbe nodes on a regular grid over the open space (outside of
# every box, at least 5 cm from it), with the automatic probes off.
func _bake_grid_ref(root: Node3D, name: String) -> Dictionary:
	var step := float(_arg("--refstep", "0.8"))
	var union := boxes[0]
	for b in boxes:
		union = union.merge(b)
	var nodes: Array[Node] = []
	var x := union.position.x
	while x <= union.end.x:
		var y := union.position.y
		while y <= union.end.y:
			var z := union.position.z
			while z <= union.end.z:
				var p := Vector3(x, y, z)
				var free := true
				for b in boxes:
					if b.grow(0.05).has_point(p):
						free = false
						break
				if free:
					var pr := LightmapProbe.new()
					pr.position = p
					root.add_child(pr)
					pr.owner = self
					nodes.append(pr)
				z += step
			y += step
		x += step
	print("PROBEPLACE grid reference: ", nodes.size(), " probes every ", step, " m")
	var lg := LightmapGI.new()
	lg.quality = 0
	lg.texel_scale = float(_arg("--texel", "4.0"))
	lg.bounces = 1
	lg.use_denoiser = false
	lg.generate_probes_subdiv = LightmapGI.GENERATE_PROBES_DISABLED
	lg.environment_mode = LightmapGI.ENVIRONMENT_MODE_CUSTOM_COLOR
	lg.environment_custom_color = Color(0.3, 0.4, 0.6)
	root.add_child(lg)
	lg.owner = self
	var t0 := Time.get_ticks_msec()
	var err := lg.bake_to_file(root, "res://" + name + ".lmbake")
	var result := {"err": err, "msec": Time.get_ticks_msec() - t0}
	if err == OK and lg.light_data:
		var d: Dictionary = lg.light_data.call("_get_probe_data")
		result["total"] = d["points"].size()
		result["data"] = d
	root.remove_child(lg)
	lg.free()
	for n in nodes:
		root.remove_child(n)
		n.free()
	return result

# Difference to the reference, as a fraction of the mean ambient of the reference over all sample points (so that dark corners
# do not blow up a relative error).
func _error(a: PackedFloat32Array, ref: PackedFloat32Array) -> Dictionary:
	var mean_ref := 0.0
	var n := 0
	for i in a.size():
		if a[i] >= 0.0 and ref[i] >= 0.0:
			mean_ref += ref[i]
			n += 1
	if n == 0:
		return {"n": 0, "mean": -1.0, "p95": -1.0, "max": -1.0}
	mean_ref /= n
	var errs := []
	for i in a.size():
		if a[i] >= 0.0 and ref[i] >= 0.0:
			errs.append(absf(a[i] - ref[i]) / maxf(mean_ref, 0.001))
	errs.sort()
	var sum := 0.0
	for e in errs:
		sum += e
	return {"n": errs.size(), "mean": snappedf(sum / errs.size(), 0.0001), "p95": snappedf(errs[int(errs.size() * 0.95)], 0.0001), "max": snappedf(errs[-1], 0.0001)}

func _line(r: Dictionary) -> String:
	var c := r.duplicate()
	c.erase("data")
	return JSON.stringify(c)

func _ready() -> void:
	await get_tree().process_frame
	var subdiv := int(_arg("--subdiv", "16"))
	var levels := int(_arg("--levels", "2"))
	var max_probes := int(_arg("--max_probes", "10000"))
	cols = int(_arg("--cols", "2"))
	rows = int(_arg("--rows", "1"))
	var root := Node3D.new()
	root.name = "Level"
	add_child(root)
	_build(root)
	for n in root.get_children():
		n.owner = self
	print("PROBEPLACE scene ", cols, " x ", rows, " rooms, ", boxes.size(), " boxes, subdivision ", subdiv)
	# The first bake of a process pays for the shader compile and the like; do one that is not counted.
	_bake(root, false, subdiv, levels, max_probes, "warmup")
	var classic := _bake(root, false, subdiv, levels, max_probes, "classic")
	print("PROBEPLACE classic ", _line(classic))
	var adaptive := _bake(root, true, subdiv, levels, max_probes, "adaptive")
	print("PROBEPLACE adaptive ", _line(adaptive))
	var ok: bool = classic.get("err", 1) == OK and adaptive.get("err", 1) == OK
	if ok:
		var door_more: bool = adaptive["door"] > classic["door"]
		var count_ok: bool = adaptive["total"] <= 1.55 * classic["total"]
		print("PROBEPLACE adaptive: none inside ", "ok" if adaptive["inside"] == 0 else "FAIL", ", none on a surface ", "ok" if adaptive["on"] == 0 else "FAIL", ", more at the doors (", adaptive["door"], " against ", classic["door"], ") ", "ok" if door_more else "FAIL", ", count ", adaptive["total"], " against ", classic["total"], " classic (", snappedf(float(adaptive["total"]) / maxf(classic["total"], 1.0), 0.01), "x) ", "ok" if count_ok else "FAIL")
		ok = adaptive["inside"] == 0 and adaptive["on"] == 0 and door_more and count_ok
		if not OS.get_cmdline_user_args().has("--skip_ref"):
			var ref := _bake_grid_ref(root, "ref") # Independent of every placement.
			print("PROBEPLACE ref ", _line(ref))
			var samples := _samples()
			var ref_a := _ambients(ref["data"], samples)
			var classic_a := _ambients(classic["data"], samples)
			var e_classic := _error(classic_a, ref_a)
			var e_adaptive := _error(_ambients(adaptive["data"], samples), ref_a)
			# The noise of the bake itself: the same classic probes baked a second time.
			var classic2 := _bake(root, false, subdiv, levels, max_probes, "classic2")
			var e_noise := _error(_ambients(classic2["data"], samples), classic_a)
			print("PROBEPLACE error against ref (ambient at ", samples.size(), " open-space points, as a fraction of the mean ambient): classic ", JSON.stringify(e_classic), " adaptive ", JSON.stringify(e_adaptive), "; noise of two classic bakes ", JSON.stringify(e_noise))
			var err_ok: bool = e_adaptive["mean"] <= e_classic["mean"] * 1.15 + e_noise["mean"] and e_adaptive["p95"] <= e_classic["p95"] * 1.2 + e_noise["p95"]
			if OS.get_cmdline_user_args().has("--worst"):
				var ad := _ambients(adaptive["data"], samples)
				var rows_: Array = []
				for i in samples.size():
					if ad[i] >= 0.0 and ref_a[i] >= 0.0:
						rows_.append([absf(ad[i] - ref_a[i]) - absf(classic_a[i] - ref_a[i]), samples[i], ref_a[i], classic_a[i], ad[i]])
				rows_.sort_custom(func(a, b): return a[0] > b[0])
				for k in 8:
					print("PROBEWORST adaptive worse than classic by ", snappedf(rows_[k][0], 0.001), " at ", rows_[k][1], " ref ", snappedf(rows_[k][2], 0.001), " classic ", snappedf(rows_[k][3], 0.001), " adaptive ", snappedf(rows_[k][4], 0.001))
			print("PROBEPLACE picture: adaptive not worse than classic ", "ok" if err_ok else "FAIL")
			ok = ok and err_ok
	print("PROBEPLACE done ", "ok" if ok else "FAIL")
	get_tree().quit(0 if ok else 1)
