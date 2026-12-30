extends Node3D

# How broad is the roughness filter of a reflection probe? A probe without box projection sits in the middle of a closed room whose six
# walls have different, known brightness. Small metal quads (the camera far away, so every quad is seen along the same direction) are
# tilted so that their mirror directions point at different parts of the room. For each roughness the picture is compared with the filter
# the engine means to compute (Karis/Epic importance sampling: GGX half vectors with alpha = roughness, i.e. the lobe of a roughness
# sqrt(roughness) material, around the direction R = N = V, weighted by N.L; the reflection direction itself is mixed towards the normal by
# roughness^4 before the look-up). Engine and reference are both divided by the same room with all walls 1.0.
# Prints "FILTER mode=<mode> roughness=<r> <quad>:<engine>/<reference> ... err=<mean absolute difference>" per roughness and "FILTER mode=<mode> total err=..."
#
# User arguments (after "--"):  --mode=always|once (default always: the probe is updated every frame, which uses the fast filter;
# once: the probe is filtered by importance sampling)  --frames=<n>  --samples=<n> (reference, default 20000)  --rough=0.3,0.6,1.0  --raw (print the raw values of the first quad)

const ROOM := 4.9
const HALF := 5.0
# Wall brightness: +x, -x, +y (ceiling), -y (floor), +z, -z. Different on purpose, so that every part of the lobe shows.
const WALLS := [0.5, 1.0, 0.1, 0.3, 0.7, 0.2]
# The tilt of the quads (angle of the normal from the view direction (0,0,1), turned around the Y axis, then around the X axis).
const TILTS := [[0.0, 0.0], [30.0, 0.0], [-30.0, 0.0], [0.0, 30.0], [0.0, -30.0], [50.0, 20.0], [-50.0, -20.0], [60.0, 0.0]]

var wall_materials: Array[StandardMaterial3D] = []
var quad_normals: Array[Vector3] = []

func _wall(center: Vector3, size: Vector3) -> void:
	var box := BoxMesh.new()
	box.size = size
	var mi := MeshInstance3D.new()
	mi.mesh = box
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mi.material_override = m
	mi.position = center
	mi.layers = 1
	add_child(mi)
	wall_materials.append(m)

func _paint(white: bool) -> void:
	for i in 6:
		var v: float = 1.0 if white else WALLS[i]
		wall_materials[i].albedo_color = Color(v, v, v).linear_to_srgb()

func _face_radiance(l: Vector3, white: bool) -> float:
	var a := l.abs()
	var idx := 0
	if a.x >= a.y and a.x >= a.z:
		idx = 0 if l.x > 0.0 else 1
	elif a.y >= a.z:
		idx = 2 if l.y > 0.0 else 3
	else:
		idx = 4 if l.z > 0.0 else 5
	return 1.0 if white else WALLS[idx]

# The filter of the engine around the direction r_dir for a material roughness: GGX half vectors, alpha = roughness, N = V = r_dir.
func _filtered(r_dir: Vector3, roughness: float, samples: int, white: bool) -> float:
	var alpha := roughness # perceptual roughness of the probe level squared, the level is sqrt(roughness) of the material
	var a2 := alpha * alpha
	var rng := RandomNumberGenerator.new()
	rng.seed = 4242
	var basis := Basis.looking_at(-r_dir, Vector3.UP if absf(r_dir.y) < 0.99 else Vector3.RIGHT) # basis.z = r_dir
	var sum := 0.0
	var wsum := 0.0
	for i in samples:
		var u1 := rng.randf()
		var u2 := rng.randf()
		var cos_t := sqrt((1.0 - u1) / (1.0 + (a2 - 1.0) * u1))
		var sin_t := sqrt(maxf(0.0, 1.0 - cos_t * cos_t))
		var phi := TAU * u2
		var h := basis * Vector3(sin_t * cos(phi), sin_t * sin(phi), cos_t)
		var l := 2.0 * r_dir.dot(h) * h - r_dir
		var nl := r_dir.dot(l)
		if nl <= 0.0:
			continue
		sum += _face_radiance(l, white) * nl
		wsum += nl
	return sum / maxf(wsum, 0.0001)

func _new_probe(always: bool) -> ReflectionProbe:
	var probe := ReflectionProbe.new()
	probe.size = Vector3(HALF, HALF, HALF) * 2.0
	probe.box_projection = false
	probe.interior = true
	probe.update_mode = ReflectionProbe.UPDATE_ALWAYS if always else ReflectionProbe.UPDATE_ONCE
	probe.cull_mask = 1 # the quads are not seen by the probe
	probe.layers = 3 # the probe itself is an instance: the camera (layer 2) has to see it, or it is neither updated nor used
	probe.ambient_mode = ReflectionProbe.AMBIENT_DISABLED
	probe.blend_distance = 0.0
	add_child(probe)
	return probe

func _ready() -> void:
	var mode := "always"
	var frames := -1
	var samples := 20000
	var rough := [0.3, 0.6, 0.8, 1.0]
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--mode="):
			mode = arg.substr(7)
		elif arg.begins_with("--frames="):
			frames = int(arg.substr(9))
		elif arg.begins_with("--samples="):
			samples = int(arg.substr(10))
		elif arg.begins_with("--rough="):
			rough = []
			for s in arg.substr(8).split(","):
				rough.append(float(s))
	var always := mode == "always"
	if frames < 0:
		frames = 8 if always else 60

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.2, 0.2) # not pure black, see tests/probe_roughness
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	# Six walls inside the capture range (the far plane ends at the box).
	var t := 0.1
	_wall(Vector3(ROOM + t / 2, 0, 0), Vector3(t, ROOM * 2, ROOM * 2))
	_wall(Vector3(-ROOM - t / 2, 0, 0), Vector3(t, ROOM * 2, ROOM * 2))
	_wall(Vector3(0, ROOM + t / 2, 0), Vector3(ROOM * 2, t, ROOM * 2))
	_wall(Vector3(0, -ROOM - t / 2, 0), Vector3(ROOM * 2, t, ROOM * 2))
	_wall(Vector3(0, 0, ROOM + t / 2), Vector3(ROOM * 2, ROOM * 2, t))
	_wall(Vector3(0, 0, -ROOM - t / 2), Vector3(ROOM * 2, ROOM * 2, t))

	# The camera is far away on +Z and sees only the quads (layer 2); the walls stay in the probe (layer 1).
	var cam := Camera3D.new()
	cam.fov = 3.0
	cam.far = 400.0
	cam.cull_mask = 2
	add_child(cam)
	cam.look_at_from_position(Vector3(0, 0, 200), Vector3.ZERO, Vector3.UP)
	cam.current = true

	var fm := StandardMaterial3D.new()
	fm.albedo_color = Color(1, 1, 1)
	fm.metallic = 1.0
	var quads: Array[Vector3] = []
	for i in TILTS.size():
		var tilt: Array = TILTS[i]
		var n := Vector3(0, 0, 1).rotated(Vector3(1, 0, 0), deg_to_rad(tilt[1])).rotated(Vector3(0, 1, 0), deg_to_rad(tilt[0]))
		quad_normals.append(n)
		var q := QuadMesh.new()
		q.size = Vector2(0.9, 0.9)
		var mi := MeshInstance3D.new()
		mi.mesh = q
		mi.material_override = fm
		mi.layers = 2
		var axis := Vector3(0, 0, 1).cross(n)
		if axis.length() > 0.0001:
			mi.basis = Basis(axis.normalized(), Vector3(0, 0, 1).angle_to(n))
		var col := i % 4
		var row := i / 4
		mi.position = Vector3((col - 1.5) * 1.1, (0.5 - row) * 1.1, 0.0)
		add_child(mi)
		quads.append(mi.position)

	var view := Vector3(0, 0, 1)
	var total := 0.0
	var count := 0
	for r in rough:
		fm.roughness = r
		var engine := {}
		for white in [true, false]:
			_paint(white)
			var probe := _new_probe(always)
			for i in frames:
				await get_tree().process_frame
			await RenderingServer.frame_post_draw
			var img := get_viewport().get_texture().get_image()
			var vals := []
			for p3 in quads:
				var p := cam.unproject_position(p3)
				var a := 0.0
				for dy in range(-2, 3):
					for dx in range(-2, 3):
						a += img.get_pixel(int(p.x) + dx, int(p.y) + dy).srgb_to_linear().r
				vals.append(a / 25.0)
			engine[white] = vals
			probe.queue_free()
			await get_tree().process_frame
		if "--raw" in OS.get_cmdline_user_args():
			print("RAW roughness=", r, " white=", engine[true][0], " room=", engine[false][0])
		var line := "FILTER mode=%s roughness=%s" % [mode, r]
		var err := 0.0
		for i in quads.size():
			var n := quad_normals[i]
			var refl := (2.0 * n.dot(view) * n - view).normalized()
			var r_dir := refl.lerp(n, pow(r, 4.0)).normalized()
			var eng := float(engine[false][i]) / maxf(float(engine[true][i]), 0.0001)
			var ref := _filtered(r_dir, r, samples, false) / maxf(_filtered(r_dir, r, samples, true), 0.0001)
			line += " q%d:%.3f/%.3f" % [i, eng, ref]
			err += absf(eng - ref)
		line += " err=%.4f" % [err / quads.size()]
		total += err
		count += quads.size()
		print(line)
	print("FILTER mode=%s total err=%.4f" % [mode, total / count])
	get_tree().quit()
