extends Node3D

# A metal floor strip in a room (9.8 x 5.8 x 9.8 m) with a box projected reflection probe. The wall on the left is bright (1.0), the ceiling
# and the back wall are dim (0.1), the right wall and the front are open (sky 0.2). A camera inside the room looks at the strip, so the
# reflection of the left wall slides along the floor from x = -4.5 to 4.0.
# The picture is compared with a Monte Carlo reference for every roughness and floor position: the GGX lobe of that point is sampled
# (weighted by N.L) and every ray is traced against the room, it gives the radiance of the wall that it hits.
# Engine and reference are both divided by the same room with all walls white, so the factor of the specular term cancels.
# Prints "PROBE roughness=<r> x=<position>:<engine>/<reference> ... err=<mean absolute difference>" and one "PROBE total err=..." line.
# Forward+ and Mobile (the Compatibility renderer shows no probe on the floor in this scene and is not measured).
#
# User arguments (after "--"):  --out=<file.png> (a picture per roughness and pass)  --frames=<n>  --samples=<n> (default 4000)
# --rough=0.3,0.6,1.0  --nobox (turn the box projection off, for comparison)  --raw (print the raw values). With both 0.9999 and 1.0 in --rough it checks that they agree (box projection, axis-aligned direction)
# --dim=<v> (brightness of the ceiling and the back wall in the second picture, default 0.1; at roughness 1 the engine value follows it almost 1:1)
#
# Traps found while building it: the probe fades out within blend_distance of the box faces (the floor lies on the box face, so the
# fade is off here); the walls must lie inside the capture range (the far plane ends at the box); with a pure black background a metal sphere showed
# no probe reflection in Forward+ (seen once, cause not searched), so the sky is 0.2; colors are sRGB, radiance is linear.

const HALF := Vector3(5, 3, 5) # the probe box
var DIM := 0.1 # brightness of the ceiling and the back wall in the second picture
const SKY := 0.2 # radiance outside the open sides
const ROOM := Vector3(4.9, 2.9, 4.9) # inner faces of the walls, so that the walls lie inside the capture range (the far plane ends at the probe box)
const POSITIONS := [-4.5, -3.5, -2.0, -0.5, 1.0, 2.5, 4.0]
const CAMERA := Vector3(0.0, 2.8, 4.5)

var walls: Array[MeshInstance3D] = []
var wall_materials: Array[StandardMaterial3D] = []

func _wall(center: Vector3, size: Vector3) -> void:
	var box := BoxMesh.new()
	box.size = size
	var mi := MeshInstance3D.new()
	mi.mesh = box
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mi.material_override = m
	mi.position = center
	add_child(mi)
	walls.append(mi)
	wall_materials.append(m)

# Radiance of the wall that is hit at the face index (0 left, 1 ceiling, 2 back, -1 open side).
func _radiance(face: int, bright: bool) -> float:
	if face == 0:
		return 1.0
	if face == 1 or face == 2:
		return 1.0 if bright else DIM
	return SKY

func _hit_face(origin: Vector3, dir: Vector3) -> int:
	var best := INF
	var face := -1
	# x faces
	if dir.x != 0.0:
		var t := ((-ROOM.x if dir.x < 0.0 else ROOM.x) - origin.x) / dir.x
		if t > 0.0 and t < best:
			var p := origin + dir * t
			if absf(p.y) <= ROOM.y and absf(p.z) <= ROOM.z:
				best = t
				face = 0 if dir.x < 0.0 else -1
	if dir.y > 0.0:
		var t := (ROOM.y - origin.y) / dir.y
		if t > 0.0 and t < best:
			var p := origin + dir * t
			if absf(p.x) <= ROOM.x and absf(p.z) <= ROOM.z:
				best = t
				face = 1
	if dir.z != 0.0:
		var t := ((-ROOM.z if dir.z < 0.0 else ROOM.z) - origin.z) / dir.z
		if t > 0.0 and t < best:
			var p := origin + dir * t
			if absf(p.x) <= ROOM.x and absf(p.y) <= ROOM.y:
				best = t
				face = 2 if dir.z < 0.0 else -1
	return face

func _reference(x: float, roughness: float, samples: int, bright: bool) -> float:
	var origin := Vector3(x, -ROOM.y, 0)
	var v := (CAMERA - origin).normalized()
	var n := Vector3.UP
	var alpha := roughness * roughness
	var rng := RandomNumberGenerator.new()
	rng.seed = 777
	var sum := 0.0
	var wsum := 0.0
	for i in samples:
		var u1 := rng.randf()
		var u2 := rng.randf()
		var cos_t := sqrt((1.0 - u1) / (1.0 + (alpha * alpha - 1.0) * u1))
		var sin_t := sqrt(maxf(0.0, 1.0 - cos_t * cos_t))
		var phi := TAU * u2
		# Basis around the normal (y up).
		var h := Vector3(sin_t * cos(phi), cos_t, sin_t * sin(phi))
		var l := 2.0 * v.dot(h) * h - v
		var ndl := l.dot(n)
		if ndl <= 0.0:
			continue
		var face := _hit_face(origin, l.normalized())
		sum += _radiance(face, bright) * ndl
		wsum += ndl
	return sum / maxf(wsum, 0.0001)

func _paint(bright: bool) -> void:
	# order: left, ceiling, back
	var colors := [1.0, 1.0 if bright else DIM, 1.0 if bright else DIM]
	for i in 3:
		wall_materials[i].albedo_color = Color(colors[i], colors[i], colors[i]).linear_to_srgb()

func _make_probe(projection: bool, always: bool) -> ReflectionProbe:
	var probe := ReflectionProbe.new()
	probe.size = HALF * 2.0
	probe.box_projection = projection
	probe.interior = true
	probe.update_mode = ReflectionProbe.UPDATE_ALWAYS if always else ReflectionProbe.UPDATE_ONCE
	probe.ambient_mode = ReflectionProbe.AMBIENT_DISABLED
	probe.blend_distance = 0.0 # the floor lies at the edge of the box, a fade would switch the probe off there
	probe.intensity = 1.0
	add_child(probe)
	return probe

func _ready() -> void:
	var out := ""
	var frames := 12
	var samples := 4000
	var rough := [0.3, 0.6, 1.0]
	var projection := true
	var once := false
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out = arg.substr(6)
		elif arg.begins_with("--frames="):
			frames = int(arg.substr(9))
		elif arg.begins_with("--samples="):
			samples = int(arg.substr(10))
		elif arg.begins_with("--rough="):
			rough = []
			for s in arg.substr(8).split(","):
				rough.append(float(s))
		elif arg.begins_with("--dim="):
			DIM = float(arg.substr(6))
		elif arg == "--once":
			once = true
		elif arg == "--nobox":
			projection = false

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(SKY, SKY, SKY).linear_to_srgb() # colors are sRGB, the numbers here are linear
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	# Walls: left, ceiling, back (indices 0, 1, 2); the right wall and the front are open.
	_wall(Vector3(-ROOM.x - 0.05, 0, 0), Vector3(0.1, ROOM.y * 2.0, ROOM.z * 2.0))
	_wall(Vector3(0, ROOM.y + 0.05, 0), Vector3(ROOM.x * 2.0, 0.1, ROOM.z * 2.0))
	_wall(Vector3(0, 0, -ROOM.z - 0.05), Vector3(ROOM.x * 2.0, ROOM.y * 2.0, 0.1))

	# The floor: a thin strip along x, its top at the floor of the room.
	var floor_mesh := BoxMesh.new()
	floor_mesh.size = Vector3(ROOM.x * 2.0, 0.1, 0.3)
	var floor_instance := MeshInstance3D.new()
	floor_instance.mesh = floor_mesh
	var fm := StandardMaterial3D.new()
	fm.albedo_color = Color(1, 1, 1)
	fm.metallic = 1.0
	fm.roughness = 0.5
	floor_instance.material_override = fm
	floor_instance.position = Vector3(0, -ROOM.y - 0.05, 0)
	add_child(floor_instance)

	var probe := _make_probe(projection, true)

	var cam := Camera3D.new()
	cam.fov = 80.0
	cam.far = 400.0
	add_child(cam)
	cam.look_at_from_position(CAMERA, Vector3(0, -ROOM.y, 0), Vector3.UP)
	cam.current = true

	var total_err := 0.0
	var total_n := 0
	var by_roughness := {}
	for r in rough:
		fm.roughness = r
		var engine := {}
		for bright in [true, false]:
			_paint(bright)
			if once:
				probe.queue_free()
				await get_tree().process_frame
				probe = _make_probe(projection, false)
			# The probe captures once at the start: restart it after repainting.
			if not once:
				probe.update_mode = ReflectionProbe.UPDATE_ALWAYS
			for i in (60 if once else frames):
				await get_tree().process_frame
			await RenderingServer.frame_post_draw
			var img := get_viewport().get_texture().get_image()
			var vals := []
			for x in POSITIONS:
				var p := cam.unproject_position(Vector3(x, -ROOM.y, 0))
				var a := 0.0
				for dy in range(-1, 2):
					for dx in range(-1, 2):
						a += img.get_pixel(int(p.x) + dx, int(p.y) + dy).srgb_to_linear().r
				vals.append(a / 9.0)
			engine[bright] = vals
			if out != "":
				img.save_png(out.replace(".png", "_r%s_%s.png" % [r, "white" if bright else "dim"]))
		if "--raw" in OS.get_cmdline_user_args():
			print("RAW white ", engine[true], " dim ", engine[false])
		var line := "PROBE roughness=%s" % r
		var err := 0.0
		for i in POSITIONS.size():
			var x: float = POSITIONS[i]
			var white: float = engine[true][i]
			var eng := float(engine[false][i]) / maxf(white, 0.0001)
			var ref_white := _reference(x, r, samples, true)
			var ref := _reference(x, r, samples, false) / maxf(ref_white, 0.0001)
			line += " x=%s:%.3f/%.3f" % [x, eng, ref]
			by_roughness[r] = by_roughness.get(r, []) + [eng]
			err += absf(eng - ref)
		line += " err=%.4f" % [err / POSITIONS.size()]
		total_err += err
		total_n += POSITIONS.size()
		print(line)
	# Roughness 1.0 sends the reflection straight along the floor normal, a direction with two components of exactly zero. The box
	# projection used to divide by zero there (NaN on some GPUs); 1.0 and 0.9999 must give the same picture.
	if by_roughness.has(1.0) and by_roughness.has(0.9999):
		var diff := 0.0
		for i in POSITIONS.size():
			diff = maxf(diff, absf(by_roughness[1.0][i] - by_roughness[0.9999][i]))
		print("PROBE axis_aligned max_diff=%.4f %s" % [diff, "ok" if diff < 0.02 else "FAIL"])
	print("PROBE total err=%.4f projection=%s" % [total_err / total_n, projection])
	get_tree().quit()
