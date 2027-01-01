extends Node3D

# Baked reflection probes. A room with a shaded floor and walls, an unshaded ceiling panel and two metal spheres (roughness 0.1 and 0.6)
# that reflect the ceiling. One probe in update mode Baked.
# User arguments (after "--"):
#   --mode=capture   no baked data: the probe captures itself (baseline, and timing of a capture)
#   --mode=bake      captures, prints the pictures, bakes, prints the pictures again, saves the data to --file
#   --mode=load      loads the data from --file; with --green the ceiling is green, so a red reflection proves the file is shown
#   --comp=0|1|2     compression of the bake: none, BC6H, ASTC HDR 6x6 (default 1)
#   --file=<path>    data file (default /tmp/probe_baked.res)
#   --green          green ceiling
#   --ao             sphere 2 gets an ambient occlusion of 0.1 (for the setting match_local_light)
#   --out            save /tmp/probe_baked_<phase>.png
# Prints "PROBEBAKED phase=<name> S1=(r g b) S2=(r g b) frame_ms=<x>" per phase and "PROBEBAKED done".
# The picture is sRGB encoded, so the values are converted to linear before they are printed.

var cam: Camera3D
var sphere_pos: Array[Vector3] = []
var probe: ReflectionProbe

func _px(img: Image, i: int) -> Color:
	var p := cam.unproject_position(sphere_pos[i] + Vector3(0, 0.7 * 0.6, 0))
	return img.get_pixel(int(p.x), int(p.y))

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var mode := "capture"
	var comp := 1
	var file := "/tmp/probe_baked.res"
	for a in args:
		if a.begins_with("--mode="):
			mode = a.substr(7)
		elif a.begins_with("--comp="):
			comp = int(a.substr(7))
		elif a.begins_with("--file="):
			file = a.substr(7)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.2, 0.2)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 0.3
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var shaded := StandardMaterial3D.new()
	shaded.albedo_color = Color(0.8, 0.8, 0.8)
	for box in [[Vector3(0, -1.9, 0), Vector3(6, 0.1, 6)], [Vector3(0, 0, -2.9), Vector3(6, 4, 0.1)], [Vector3(-2.9, 0, 0), Vector3(0.1, 4, 6)], [Vector3(2.9, 0, 0), Vector3(0.1, 4, 6)]]:
		var mi := MeshInstance3D.new()
		var bm := BoxMesh.new()
		bm.size = box[1]
		mi.mesh = bm
		mi.material_override = shaded
		mi.position = box[0]
		add_child(mi)
	var panel := MeshInstance3D.new()
	var pm := BoxMesh.new()
	pm.size = Vector3(5.6, 0.1, 5.6)
	panel.mesh = pm
	var panel_mat := StandardMaterial3D.new()
	panel_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	panel_mat.albedo_color = Color(0, 1, 0) if "--green" in args else Color(1, 0, 0)
	panel.material_override = panel_mat
	panel.position = Vector3(0, 1.9, 0)
	add_child(panel)
	for i in 2:
		var mat := StandardMaterial3D.new()
		mat.metallic = 1.0
		mat.roughness = 0.1 if i == 0 else 0.6
		mat.albedo_color = Color(1, 1, 1)
		if i == 1 and "--ao" in args:
			# Sphere 2 sits in a "dark corner" (ambient occlusion 0.1); with match_local_light on, its reflection must stay dim after loading, too.
			var img_ao := Image.create(4, 4, false, Image.FORMAT_RGB8)
			img_ao.fill(Color(0.1, 0.1, 0.1))
			mat.ao_enabled = true
			mat.ao_texture = ImageTexture.create_from_image(img_ao)
			mat.ao_light_affect = 0.0
			mat.roughness = 0.3
		var sphere := MeshInstance3D.new()
		var sm := SphereMesh.new()
		sm.radius = 0.6
		sm.height = 1.2
		sphere.mesh = sm
		sphere.material_override = mat
		sphere.position = Vector3(-1.2 + 2.4 * i, -1.0, 0)
		add_child(sphere)
		sphere_pos.append(sphere.position)
	probe = ReflectionProbe.new()
	probe.size = Vector3(5.8, 3.9, 5.8)
	probe.update_mode = ReflectionProbe.UPDATE_BAKED
	probe.ambient_mode = ReflectionProbe.AMBIENT_DISABLED
	probe.blend_distance = 0.0
	probe.interior = false
	var t_setup := Time.get_ticks_usec()
	if mode == "load":
		var data := ResourceLoader.load(file) as ReflectionProbeData
		if data == null:
			print("PROBEBAKED error could not load ", file)
			probe.free() # Not in the tree yet, so nothing else frees it (it would be reported as a leak).
			get_tree().quit()
			return
		print("PROBEBAKED loaded file=%s load_ms=%.1f atlas_sizes=%s compression=%d data_bytes=%d light_reference=%.4f" % [file, (Time.get_ticks_usec() - t_setup) / 1000.0, str(data.get_atlas_sizes()), data.compression, data.get_data_size(), data.get_light_reference()])
		probe.baked_data = data
	add_child(probe)
	cam = Camera3D.new()
	cam.fov = rad_to_deg(2.0 * atan(3.0 / 100.0))
	cam.far = 500.0
	cam.position = Vector3(0, 0, 100)
	add_child(cam)

	await _measure(args, "first" if mode == "load" else "captured")

	if mode == "bake":
		var t_bake := Time.get_ticks_usec()
		var err := probe.bake(comp)
		if err != OK:
			print("PROBEBAKED error bake returned ", err)
			get_tree().quit()
			return
		var data: ReflectionProbeData = await probe.bake_finished
		if data == null:
			print("PROBEBAKED error bake failed")
			get_tree().quit()
			return
		print("PROBEBAKED bake done ms=%.0f atlas_sizes=%s compression=%d data_bytes=%d light_reference=%.4f exposure=%.4f" % [(Time.get_ticks_usec() - t_bake) / 1000.0, str(data.get_atlas_sizes()), data.compression, data.get_data_size(), data.get_light_reference(), data.get_exposure_normalization()])
		for size in data.get_atlas_sizes():
			var bytes := 0
			for im: Image in data.get_mips(size):
				bytes += im.get_data().size()
			print("PROBEBAKED variant atlas_size=%d mips=%d first=%dx%d bytes=%d" % [size, data.get_mip_count(size), data.get_mips(size)[0].get_width(), data.get_mips(size)[0].get_height(), bytes])
		var t_dec := Time.get_ticks_usec()
		for im: Image in data.get_mips():
			var c: Image = im.duplicate()
			if c.is_compressed():
				c.decompress()
		print("PROBEBAKED cpu_decode_ms=%.1f" % ((Time.get_ticks_usec() - t_dec) / 1000.0))
		ResourceSaver.save(data, file)
		print("PROBEBAKED file size=%d" % FileAccess.get_file_as_bytes(file).size())
		print("PROBEBAKED outdated=%s" % str(probe.is_baked_data_outdated()))
		await _measure(args, "baked")
		probe.position += Vector3(0.5, 0, 0)
		await get_tree().process_frame
		print("PROBEBAKED outdated_after_move=%s" % str(probe.is_baked_data_outdated()))
	if mode == "bake":
		# What a capture costs against a load, both after the startup: extra frame time over 14 frames next to the steady frame time.
		await _spike("steady")
		probe.update_mode = ReflectionProbe.UPDATE_ONCE
		probe.position += Vector3(0.01, 0, 0)
		await _spike("capture")
		probe.update_mode = ReflectionProbe.UPDATE_BAKED
		probe.position += Vector3(0.01, 0, 0)
		await _spike("load")
	print("PROBEBAKED done")
	get_tree().quit()

func _spike(label: String) -> void:
	var total := 0.0
	var peak := 0.0
	var t_prev := Time.get_ticks_usec()
	for i in 14:
		await get_tree().process_frame
		var t_now := Time.get_ticks_usec()
		var ms := (t_now - t_prev) / 1000.0
		t_prev = t_now
		total += ms
		peak = maxf(peak, ms)
	print("PROBEBAKED spike %s total_ms=%.0f peak_ms=%.0f" % [label, total, peak])

func _measure(args: PackedStringArray, phase: String) -> void:
	var t0 := Time.get_ticks_usec()
	var first_frames := PackedFloat32Array()
	var t_prev := t0
	for i in 30:
		await get_tree().process_frame
		var t_now := Time.get_ticks_usec()
		if i < 8:
			first_frames.append((t_now - t_prev) / 1000.0)
		t_prev = t_now
	await RenderingServer.frame_post_draw
	var ms := (Time.get_ticks_usec() - t0) / 1000.0 / 31.0
	var img := get_viewport().get_texture().get_image()
	if "--out" in args:
		img.save_png("/tmp/probe_baked_%s.png" % phase)
	var a := _px(img, 0).srgb_to_linear()
	var b := _px(img, 1).srgb_to_linear()
	var fl := ""
	for f in first_frames:
		fl += "%.0f " % f
	print("PROBEBAKED first_frames_ms=%s" % fl)
	print("PROBEBAKED phase=%s S1=(%.3f %.3f %.3f) S2=(%.3f %.3f %.3f) frame_ms=%.1f" % [phase, a.r, a.g, a.b, b.r, b.g, b.b, ms])
