extends Node3D

# A white floor next to a tall white wall, lit by ambient light only (white, energy 1), so the picture is albedo * ambient * AO.
# The floor brightness divided by the floor brightness without AO is the AO value. It is read at several distances from the wall
# and compared with a Monte Carlo reference: the cosine weighted share of the hemisphere that is NOT hit by the wall within the radius.
# Prints "GTAO method=<m> quality=<q> radius=<r> ao d=<distance>:<measured>/<reference> ... noise_std=<spread along the wall>".
#
# User arguments (after "--"):
#   --method=assao|gtao|off   (default gtao)
#   --quality=0..4            (default 2)
#   --radius=<float>          (default 2.0)
#   --power=<float>           (default 1.0, so the AO value is the cosine weighted visibility)
#   --out=<file.png> --frames=<n> --view=top|oblique

const DISTANCES := [0.1, 0.25, 0.5, 1.0, 1.5, 2.0, 3.0]
const WALL_HEIGHT := 10.0

# Cosine weighted visibility of a floor point at distance d from an infinite wall (height H, plane x = 0, the wall is at x <= 0),
# counting only hits closer than max_t.
func reference_ao(d: float, max_t: float) -> float:
	var rng := RandomNumberGenerator.new()
	rng.seed = 12345
	var samples := 200000
	var hits := 0
	for i in samples:
		# Cosine weighted direction (y up).
		var u1 := rng.randf()
		var u2 := rng.randf()
		var r := sqrt(u1)
		var phi := TAU * u2
		var w := Vector3(r * cos(phi), sqrt(1.0 - u1), r * sin(phi))
		if w.x < -0.0001:
			var t := d / -w.x
			if t <= max_t and t * w.y <= WALL_HEIGHT:
				hits += 1
	return 1.0 - float(hits) / samples

func _ready() -> void:
	var out := ""
	var frames := 20
	var method := "gtao"
	var quality := 2
	var radius := 2.0
	var power := 1.0
	var view := "oblique"
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out = arg.substr(6)
		elif arg.begins_with("--frames="):
			frames = int(arg.substr(9))
		elif arg.begins_with("--method="):
			method = arg.substr(9)
		elif arg.begins_with("--quality="):
			quality = int(arg.substr(10))
		elif arg.begins_with("--radius="):
			radius = float(arg.substr(9))
		elif arg.begins_with("--power="):
			power = float(arg.substr(8))
		elif arg.begins_with("--view="):
			view = arg.substr(7)

	RenderingServer.environment_set_ssao_quality(quality as RenderingServer.EnvironmentSSAOQuality, false, 0.5, 2, 50.0, 300.0)

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 1.0
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	env.ssao_enabled = method != "off"
	env.ssao_radius = radius
	env.ssao_intensity = 2.0
	env.ssao_power = power
	if method == "gtao":
		env.ssao_method = Environment.SSAO_METHOD_GTAO
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var white := StandardMaterial3D.new()
	white.albedo_color = Color(1, 1, 1)
	white.roughness = 1.0
	white.metallic_specular = 0.0
	var floor_mesh := BoxMesh.new()
	floor_mesh.size = Vector3(40, 0.2, 40)
	var floor_instance := MeshInstance3D.new()
	floor_instance.mesh = floor_mesh
	floor_instance.material_override = white
	floor_instance.position = Vector3(0, -0.1, 0)
	add_child(floor_instance)
	var wall_mesh := BoxMesh.new()
	wall_mesh.size = Vector3(1.0, WALL_HEIGHT, 40)
	var wall := MeshInstance3D.new()
	wall.mesh = wall_mesh
	wall.material_override = white
	wall.position = Vector3(-0.5, WALL_HEIGHT * 0.5, 0)
	add_child(wall)

	var cam := Camera3D.new()
	cam.fov = 50.0
	if view == "top":
		cam.position = Vector3(2.5, 9.0, 0.0)
		cam.rotation_degrees = Vector3(-90, 0, 0)
	else:
		cam.position = Vector3(7.0, 6.0, 6.0)
		cam.look_at_from_position(cam.position, Vector3(1.5, 0.0, 0.0), Vector3.UP)
	cam.far = 100.0
	add_child(cam)
	cam.current = true

	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	if out != "":
		img.save_png(out)

	# Baseline: the same scene without AO.
	env.ssao_enabled = false
	for i in 4:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var base := get_viewport().get_texture().get_image()

	var line := "GTAO method=%s quality=%d radius=%s power=%s ao" % [method, quality, radius, power]
	for d in DISTANCES:
		var p := cam.unproject_position(Vector3(d, 0, 0))
		var sum_a := 0.0
		var sum_b := 0.0
		var n := 0
		for dy in range(-1, 2):
			for dx in range(-1, 2):
				sum_a += img.get_pixel(int(p.x) + dx, int(p.y) + dy).srgb_to_linear().r
				sum_b += base.get_pixel(int(p.x) + dx, int(p.y) + dy).srgb_to_linear().r
				n += 1
		line += " d=%s:%.3f/%.3f" % [d, sum_a / maxf(sum_b, 0.0001), reference_ao(d, radius)]
	# Noise: the AO value is the same along the wall, so the spread along it is noise (single pixels, 60 points at d = 0.5).
	var values := PackedFloat32Array()
	for i in 60:
		var z := -1.5 + 3.0 * i / 59.0
		var p2 := cam.unproject_position(Vector3(0.5, 0, z))
		var a := img.get_pixel(int(p2.x), int(p2.y)).srgb_to_linear().r
		var b := base.get_pixel(int(p2.x), int(p2.y)).srgb_to_linear().r
		values.append(a / maxf(b, 0.0001))
	var mean := 0.0
	for v in values:
		mean += v
	mean /= values.size()
	var variance := 0.0
	for v in values:
		variance += (v - mean) * (v - mean)
	line += " noise_mean=%.3f noise_std=%.4f" % [mean, sqrt(variance / values.size())]
	print(line)
	get_tree().quit()
