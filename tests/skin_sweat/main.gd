extends Node3D

# Prototype scene for the sweat layer: a 80 mm patch of a sphere (radius 100 mm) with skin shading and the sweat map of sweat_sim.gd.
# The patch tilts at 5 s so that the drops have to change direction. Prints "SWEAT t=.. beads=.. drops=.. wet_px=..".
#
# User arguments (after "--"):
#   --seconds=12 --fps=30 --amount=0.7 --out=/tmp/sweat   (writes <out>_NNNN.png every frame, and <out>_still_<t>.png at --stills=2,5,8,11)
#   --size=1024 (map resolution)  --seed=3  --tilt=70 (degrees about the view axis, reached between 5 and 6.5 s)
#   --catch=0 to switch the friction bands off

const Sim := preload("res://sweat_sim.gd")
const SKIN := preload("res://sweat_skin.gdshader")

var args := {}

func arg(name: String, default: Variant) -> Variant:
	return args.get(name, default)

func _max_of(a: PackedFloat32Array) -> float:
	var m := 0.0
	for v in a:
		m = maxf(m, v)
	return m

func _patch(n: int, half_mm: float, radius_mm: float) -> ArrayMesh:
	var verts := PackedVector3Array()
	var uvs := PackedVector2Array()
	var nors := PackedVector3Array()
	var tans := PackedFloat32Array()
	var idx := PackedInt32Array()
	for j in n + 1:
		for i in n + 1:
			var fx := float(i) / n
			var fy := float(j) / n
			var x := (fx * 2.0 - 1.0) * half_mm
			var y := (1.0 - fy * 2.0) * half_mm
			var z := sqrt(radius_mm * radius_mm - x * x - y * y) - radius_mm
			verts.append(Vector3(x, y, z) * 0.001)
			uvs.append(Vector2(fx, fy))
			var nn := Vector3(x, y, z + radius_mm) / radius_mm
			nors.append(nn)
			var tt := Vector3(1, 0, -x / (z + radius_mm)).normalized()
			tans.append_array([tt.x, tt.y, tt.z, 1.0])
	for j in n:
		for i in n:
			var a := j * (n + 1) + i
			var b := a + 1
			var c := a + n + 1
			var d := c + 1
			idx.append_array([a, b, c, b, d, c])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_NORMAL] = nors
	arrays[Mesh.ARRAY_TANGENT] = tans
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_INDEX] = idx
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return m

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv: PackedStringArray = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	var seconds := float(arg("seconds", 12))
	var fps := int(arg("fps", 30))
	var size := int(arg("size", 1024))
	var out: String = arg("out", "")
	var stills := []
	for s in str(arg("stills", "")).split(",", false):
		stills.append(float(s))
	var half := float(arg("half", 24))
	var mm_per_texel := 2.0 * half / size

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
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 0.16)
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

	var mesh := _patch(128, half, 100.0)
	var node := MeshInstance3D.new()
	node.mesh = mesh
	add_child(node)

	var sim := Sim.new()
	sim.setup(mesh, size, mm_per_texel, int(arg("seed", 3)))
	sim.amount = float(arg("amount", 0.7))
	# Friction: a brow-like band with hair, and three wrinkles. Sweat rate is highest on the upper part.
	var albedo := Image.create(512, 512, false, Image.FORMAT_RGB8)
	albedo.fill(Color(1, 1, 1))
	var catch_img := Image.create(size, size, false, Image.FORMAT_L8)
	if int(arg("catch", 1)) == 1:
		catch_img.fill_rect(Rect2i(0, int(size * 0.34), size, int(size * 0.06)), Color(1, 1, 1))
		for wy in [0.56, 0.68, 0.80]:
			for x in size:
				var yy := int((wy + 0.012 * sin(float(x) / size * 18.0)) * size)
				catch_img.fill_rect(Rect2i(x, yy - 2, 1, 5), Color(0.45, 0.45, 0.45))
				albedo.fill_rect(Rect2i(x * 512 / size, yy * 512 / size - 1, 1, 3), Color(0.72, 0.52, 0.48))
		var rng := RandomNumberGenerator.new()
		rng.seed = 5
		for y in range(int(512 * 0.34), int(512 * 0.40)):
			for x in 512:
				albedo.set_pixel(x, y, Color(0.45, 0.36, 0.30).lerp(Color(0.25, 0.2, 0.17), rng.randf()))
	sim.catch_map = catch_img.get_data()
	var rate_img := Image.create(size, size, false, Image.FORMAT_L8)
	var noise := FastNoiseLite.new()
	noise.seed = 9
	noise.frequency = 0.004 * 1024.0 / size * 2.0
	for y in size:
		for x in size:
			var base := clampf(1.25 - float(y) / size * 1.0, 0.25, 1.0)   # denser on the upper part (forehead, temples), thinner lower down
			var n := 0.5 + 0.5 * noise.get_noise_2d(x, y)
			rate_img.set_pixel(x, y, Color(clampf(base * (0.25 + 1.1 * n * n), 0.0, 1.0), 0, 0))
	sim.rate_map = rate_img.get_data()
	sim.add_glands()
	sim.add_beads(int(3200.0 * sim.amount))

	print("SWEAT setup done %d ms" % Time.get_ticks_msec())
	var map_img := Image.create_from_data(size, size, false, Image.FORMAT_RGBA8, sim.compose())
	var map_tex := ImageTexture.create_from_image(map_img)
	var mat := ShaderMaterial.new()
	mat.shader = SKIN
	mat.set_shader_parameter("sweat_map", map_tex)
	mat.set_shader_parameter("albedo_texture", ImageTexture.create_from_image(albedo))
	node.material_override = mat

	var frames := int(seconds * fps)
	var tilt := deg_to_rad(float(arg("tilt", 70)))
	var next_still := 0
	stills.sort()
	for f in frames:
		var t := float(f) / fps
		var k := smoothstep(5.0, 6.5, t)
		node.rotation = Vector3(0, 0, tilt * k)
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
				map_img.save_png("%s_map_%d.png" % [out, int(stills[next_still])])
				next_still += 1
		if f < 3:
			print("SWEAT frame %d done at %d ms" % [f, Time.get_ticks_msec()])
		if f % fps == 0:
			var wet := 0
			for i in range(3, sim.trail.size(), 4 * 7):
				if sim.trail[i] > 0:
					wet += 1
			print("SWEAT t=%.1f beads=%d drops=%d largest_drop_mm=%.2f wet_samples=%d" % [t, sim.bpos.size(), sim.dpos.size(), pow(_max_of(sim.dmass), 1.0 / 3.0), wet])
	get_tree().quit()
