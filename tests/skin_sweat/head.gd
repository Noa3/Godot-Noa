extends Node3D

# Head test of the sweat prototype: the old man's skin (assets_v17_sweat/old_man.glb) with its non-overlapping UV2 as sweat layout and the two masks
# (sweat_rate.png, sweat_friction.png, 4096x4096). Only a crop of the face (forehead, brow, eyes, nose, upper cheeks) is simulated.
# The crop is cached in /tmp/head_crop.res the first time (loading the 280 MB glb takes a while).
#
# User arguments (after "--"):
#   --dir=/mnt/project-files/old-man/assets_v17_sweat  --size=2048 (sweat map)  --seconds=12 --fps=20 --amount=0.6 --seed=3
#   --out=/tmp/sweat_head  (frames and stills, as in main.gd)  --stills=3,9  --fast=1  --tilt=30 (head tilt about the view axis, 5 to 6.5 s)
#   --view=1000x1100  --cam=0.5 (distance in m)  --fov=15  --box=-0.075,0.075,0.69,0.875,0.07 (x0,x1,y0,y1,zmin of the crop, metres)

const Sim := preload("res://sweat_sim.gd")
const SKIN := preload("res://sweat_skin.gdshader")
const CROP := "/tmp/head_crop.res"
const ALB := "/tmp/head_albedo.png"

var args := {}

func arg(name: String, default: Variant) -> Variant:
	return args.get(name, default)

func _max_of(a: PackedFloat32Array) -> float:
	var m := 0.0
	for v in a:
		m = maxf(m, v)
	return m

func _load_crop(dir: String, box: PackedFloat64Array) -> ArrayMesh:
	if FileAccess.file_exists(CROP):
		return load(CROP)
	var doc := GLTFDocument.new()
	var st := GLTFState.new()
	var err := doc.append_from_file(dir + "/old_man.glb", st)
	print("SWEAT glb load err=%d at %d ms" % [err, Time.get_ticks_msec()])
	var root := doc.generate_scene(st)
	var head: MeshInstance3D = root.find_child("Head", true, false)
	var src: ArrayMesh = head.mesh
	var a := src.surface_get_arrays(0)
	var mat := src.surface_get_material(0)
	if mat is BaseMaterial3D and mat.albedo_texture:
		var im: Image = mat.albedo_texture.get_image()
		if im.is_compressed():
			im.decompress()
		im.resize(2048, 2048)
		im.save_png(ALB)
	var v: PackedVector3Array = a[Mesh.ARRAY_VERTEX]
	var n: PackedVector3Array = a[Mesh.ARRAY_NORMAL]
	var uv: PackedVector2Array = a[Mesh.ARRAY_TEX_UV]
	var uv2: PackedVector2Array = a[Mesh.ARRAY_TEX_UV2]
	var tg: PackedFloat32Array = a[Mesh.ARRAY_TANGENT]
	var idx: PackedInt32Array = a[Mesh.ARRAY_INDEX]
	var remap := {}
	var nv := PackedVector3Array()
	var nn := PackedVector3Array()
	var nuv := PackedVector2Array()
	var nuv2 := PackedVector2Array()
	var ntg := PackedFloat32Array()
	var nidx := PackedInt32Array()
	for t in idx.size() / 3:
		var i0 := idx[t * 3]
		var i1 := idx[t * 3 + 1]
		var i2 := idx[t * 3 + 2]
		var c := (v[i0] + v[i1] + v[i2]) / 3.0
		if c.x < box[0] or c.x > box[1] or c.y < box[2] or c.y > box[3] or c.z < box[4]:
			continue
		for i in [i0, i1, i2]:
			if not remap.has(i):
				remap[i] = nv.size()
				nv.append(v[i])
				nn.append(n[i])
				nuv.append(uv[i])
				nuv2.append(uv2[i])
				ntg.append_array([tg[i * 4], tg[i * 4 + 1], tg[i * 4 + 2], tg[i * 4 + 3]])
			nidx.append(remap[i])
	print("SWEAT crop: %d verts %d tris" % [nv.size(), nidx.size() / 3])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = nv
	arrays[Mesh.ARRAY_NORMAL] = nn
	arrays[Mesh.ARRAY_TANGENT] = ntg
	arrays[Mesh.ARRAY_TEX_UV] = nuv
	arrays[Mesh.ARRAY_TEX_UV2] = nuv2
	arrays[Mesh.ARRAY_INDEX] = nidx
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	ResourceSaver.save(m, CROP)
	root.free()
	return m

func _mask(path: String, size: int) -> PackedByteArray:
	var im := Image.load_from_file(path)
	im.convert(Image.FORMAT_L8)
	im.resize(size, size, Image.INTERPOLATE_BILINEAR)
	# the masks are splatted from vertices and show dot patterns: blur by going down and up again
	var small := im.duplicate()
	small.resize(size / 6, size / 6, Image.INTERPOLATE_BILINEAR)
	small.resize(size, size, Image.INTERPOLATE_BILINEAR)
	return small.get_data()

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv: PackedStringArray = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	var dir: String = arg("dir", "/mnt/project-files/old-man/assets_v17_sweat")
	var seconds := float(arg("seconds", 12))
	var fps := int(arg("fps", 20))
	var size := int(arg("size", 4096))
	var out: String = arg("out", "")
	var stills := []
	for s in str(arg("stills", "")).split(",", false):
		stills.append(float(s))
	var box := str(arg("box", "-0.055,0.055,0.715,0.875,0.08")).split_floats(",")
	var view := str(arg("view", "1000x1100")).split("x")
	get_window().size = Vector2i(int(view[0]), int(view[1]))
	get_viewport().size = Vector2i(int(view[0]), int(view[1]))

	var mesh := _load_crop(dir, box)
	print("SWEAT crop ready at %d ms" % Time.get_ticks_msec())

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.03, 0.03, 0.035)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.6, 0.65, 0.75)
	env.ambient_light_energy = 0.25
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var centre := Vector3(0, 0.78, 0.1)
	var cam := Camera3D.new()
	cam.position = centre + Vector3(0, 0, float(arg("cam", 0.5)))
	cam.fov = float(arg("fov", 15))
	add_child(cam)
	cam.current = true
	var key := DirectionalLight3D.new()
	key.rotation_degrees = Vector3(-30, -35, 0)
	key.light_energy = 1.3
	add_child(key)
	var rim := DirectionalLight3D.new()
	rim.rotation_degrees = Vector3(-10, 140, 0)
	rim.light_energy = 0.8
	add_child(rim)

	var pivot := Node3D.new()
	pivot.position = centre
	add_child(pivot)
	var node := MeshInstance3D.new()
	node.mesh = mesh
	node.position = -centre
	pivot.add_child(node)

	# the simulation reads UV2 as its layout
	var sim_mesh := ArrayMesh.new()
	var arrays := mesh.surface_get_arrays(0)
	arrays[Mesh.ARRAY_TEX_UV] = arrays[Mesh.ARRAY_TEX_UV2]
	sim_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	var sim := Sim.new()
	sim.G = 512
	sim.max_texel_mm = 0.4
	var nominal_mm := 0.15 * 4096.0 / size
	sim.setup(sim_mesh, size, nominal_mm, int(arg("seed", 3)))
	print("SWEAT sim setup at %d ms" % Time.get_ticks_msec())
	var area := 0.0
	for t in sim.IDX.size() / 3:
		area += 0.5 * (sim.P[sim.IDX[t * 3 + 1]] - sim.P[sim.IDX[t * 3]]).cross(sim.P[sim.IDX[t * 3 + 2]] - sim.P[sim.IDX[t * 3]]).length()
	print("SWEAT crop area %.0f mm2" % area)
	if int(arg("diag", 0)) == 1:
		# layout check: mm per texel along u and v per band of v, and the share of triangles that are stretched (ratio > 3)
		var bins := {}
		for t in sim.IDX.size() / 3:
			var c := (sim.UV[sim.IDX[t * 3]] + sim.UV[sim.IDX[t * 3 + 1]] + sim.UV[sim.IDX[t * 3 + 2]]) / 3.0
			var b := int(c.y * 128.0)
			if not bins.has(b):
				bins[b] = [0, 0.0, 0.0, 0, 0.0]
			var lu := sim.tu[t].length() / size
			var lv := sim.tv[t].length() / size
			bins[b][0] += 1
			bins[b][1] += lu
			bins[b][2] += lv
			if maxf(lu, lv) > 3.0 * minf(lu, lv):
				bins[b][3] += 1
			bins[b][4] = maxf(bins[b][4], maxf(lu, lv) / maxf(minf(lu, lv), 1e-9))
		var keys := bins.keys()
		keys.sort()
		for b in keys:
			var e: Array = bins[b]
			print("DIAG v=%.3f tris=%d mm/texel u=%.3f v=%.3f stretched=%d maxratio=%.1f" % [b / 128.0, e[0], e[1] / e[0], e[2] / e[0], e[3], e[4]])
		get_tree().quit()
		return
	sim.amount = float(arg("amount", 0.6))
	sim.catch_map = _mask(dir + "/sweat_friction.png", size)
	sim.rate_map = _mask(dir + "/sweat_rate.png", size)
	var scale := area / 2300.0 * float(arg("density", 0.35))
	sim.bead_min_mm = 2.0 * nominal_mm
	sim.gland_count = int(140.0 * scale)
	print("SWEAT scale %.2f nominal %.3f mm" % [scale, nominal_mm])
	sim.add_glands()
	sim.add_beads(int(3200.0 * sim.amount * scale))
	print("SWEAT beads %d at %d ms" % [sim.bpos.size(), Time.get_ticks_msec()])

	var map_img := Image.create_from_data(size, size, false, Image.FORMAT_RGBA8, sim.compose())
	var map_tex := ImageTexture.create_from_image(map_img)
	var mat := ShaderMaterial.new()
	mat.shader = SKIN
	mat.set_shader_parameter("sweat_map", map_tex)
	mat.set_shader_parameter("use_uv2", true)
	if FileAccess.file_exists(ALB):
		mat.set_shader_parameter("albedo_texture", ImageTexture.create_from_image(Image.load_from_file(ALB)))
		mat.set_shader_parameter("albedo", Color(1, 1, 1))
	node.material_override = mat

	var frames := int(seconds * fps)
	var tilt := deg_to_rad(float(arg("tilt", 30)))
	var next_still := 0
	stills.sort()
	for f in frames:
		var t := float(f) / fps
		pivot.rotation = Vector3(0, 0, tilt * smoothstep(5.0, 6.5, t))
		for sub in 2:
			sim.step(1.0 / fps / 2.0, Vector3(0, -1, 0), node)
		if int(arg("fast", 0)) == 1:
			var near := false
			for st in stills:
				if absf(t - st) < 1.5 / fps:
					near = true
			if not near:
				continue
		map_img.set_data(size, size, false, Image.FORMAT_RGBA8, sim.compose())
		map_tex.update(map_img)
		mat.set_shader_parameter("sweat_time", sim.time)
		mat.set_shader_parameter("key_dir_world", key.global_transform.basis * Vector3(0, 0, -1))
		await get_tree().process_frame
		await get_tree().process_frame
		await RenderingServer.frame_post_draw
		var img := get_viewport().get_texture().get_image()
		if out != "":
			img.save_png("%s_%04d.png" % [out, f])
			if next_still < stills.size() and t >= stills[next_still]:
				img.save_png("%s_still_%d.png" % [out, int(stills[next_still])])
				map_img.get_region(Rect2i(size / 4, size / 8, size / 2, size / 2)).save_png("%s_map_%d.png" % [out, int(stills[next_still])])
				next_still += 1
		if f % fps == 0:
			print("SWEAT t=%.1f beads=%d drops=%d largest_drop_mm=%.2f at %d ms" % [t, sim.bpos.size(), sim.dpos.size(), pow(_max_of(sim.dmass), 1.0 / 3.0), Time.get_ticks_msec()])
	get_tree().quit()
