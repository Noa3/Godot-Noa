extends Node3D
# Checks the spawn settings of ParticleSystem3D (loop count, delay after loop, rate curve) by counting
# particle pixels in the picture. The particles stand still, so the count follows the number alive.
# Run in the project folder: godot --rendering-driver vulkan --main-scene res://spawn_test.tscn

class Probe:
	var system: ParticleSystem3D
	var x: float
	var samples: Array = [] # [time, pixels]
	var finished_at := -1.0

var probes: Array[Probe] = []
var start_ms := 0
var failures := 0

func _ready() -> void:
	get_window().size = Vector2i(960, 360)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.05, 0.05, 0.08)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 6.0
	cam.position = Vector3(0, 0, 10)
	add_child(cam)

	# A: 0.5 s of emission, then 1.0 s pause, again and again (engine emission, switched off during the pause).
	var a := _make(-4.0)
	a.system.duration = 0.5
	a.system.delay_after_loop = 1.0
	a.system.rate_over_time = 300.0
	a.system.lifetime = 0.3
	# B: rate rises from 0 to 1 over the 2 s, one loop (the node emits every particle itself).
	var b := _make(0.0)
	b.system.duration = 2.0
	b.system.looping = false
	b.system.rate_over_time = 300.0
	b.system.lifetime = 0.4
	var curve := Curve.new()
	curve.add_point(Vector2(0, 0))
	curve.add_point(Vector2(1, 1))
	b.system.rate_curve = curve
	# C: two loops of 0.5 s with 0.5 s between them, then it stops.
	var c := _make(4.0)
	c.system.duration = 0.5
	c.system.delay_after_loop = 0.5
	c.system.loop_count = 2
	c.system.rate_over_time = 300.0
	c.system.lifetime = 0.2
	for p in probes:
		p.system.finished.connect(func(): p.finished_at = _now())
	start_ms = Time.get_ticks_msec()
	for p in probes:
		p.system.play()

func _make(x: float) -> Probe:
	var p := Probe.new()
	p.x = x
	var s := ParticleSystem3D.new()
	var pm := ParticleProcessMaterial.new()
	pm.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_SPHERE
	pm.emission_sphere_radius = 1.2
	pm.gravity = Vector3.ZERO
	pm.initial_velocity_min = 0.0
	pm.initial_velocity_max = 0.0
	s.process_material = pm
	var mesh := QuadMesh.new()
	mesh.size = Vector2(0.1, 0.1)
	var dm := StandardMaterial3D.new()
	dm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	dm.albedo_color = Color(1, 1, 0.3)
	mesh.material = dm
	s.draw_pass_1 = mesh
	s.visibility_aabb = AABB(Vector3(-5, -5, -5), Vector3(10, 10, 10))
	s.play_on_awake = false
	s.position = Vector3(x, 0, 0)
	add_child(s)
	p.system = s
	probes.append(p)
	return p

func _now() -> float:
	return (Time.get_ticks_msec() - start_ms) / 1000.0

func _count(img: Image, x0: int, x1: int) -> int:
	var n := 0
	for y in range(0, img.get_height(), 2):
		for x in range(x0, x1, 2):
			var c := img.get_pixel(x, y)
			if c.r > 0.5 and c.g > 0.5 and c.b < 0.6:
				n += 1
	return n

func _avg(p: Probe, t0: float, t1: float) -> float:
	var sum := 0.0
	var n := 0
	for s in p.samples:
		if s[0] >= t0 and s[0] <= t1:
			sum += s[1]
			n += 1
	return sum / n if n > 0 else -1.0

func _check(label: String, ok: bool) -> void:
	print(("  ok   " if ok else "  FAIL ") + label)
	if not ok:
		failures += 1

func _process(_delta: float) -> void:
	var t := _now()
	if start_ms == 0 or t < 0.0:
		return
	var img := get_viewport().get_texture().get_image()
	var w := img.get_width()
	var ppu := float(img.get_height()) / 6.0
	for p in probes:
		var cx := int(w / 2.0 + p.x * ppu)
		p.samples.append([t, _count(img, int(cx - 1.6 * ppu), int(cx + 1.6 * ppu))])
	if t > 3.6:
		var a := probes[0]
		var b := probes[1]
		var c := probes[2]
		print("A active %.1f, pause %.1f" % [_avg(a, 0.1, 0.5), _avg(a, 0.9, 1.4)])
		print("B early %.1f, late %.1f" % [_avg(b, 0.2, 0.5), _avg(b, 1.6, 2.0)])
		print("C finished at %.2f s" % c.finished_at)
		_check("delay after loop: particles in the active part, none in the pause", _avg(a, 0.1, 0.5) > 20.0 and _avg(a, 0.9, 1.4) < 2.0)
		_check("delay after loop: the next loop emits again", _avg(a, 1.55, 2.0) > 20.0)
		_check("rate curve: late rate clearly above the early rate", _avg(b, 1.6, 2.0) > 3.0 * maxf(_avg(b, 0.2, 0.5), 1.0))
		_check("loop count 2: second loop emits", _avg(c, 1.05, 1.5) > 15.0)
		_check("loop count 2: nothing after the second loop", _avg(c, 2.0, 3.5) < 2.0)
		_check("loop count 2: finished signal comes after about 1.5 s plus lifetime", c.finished_at > 1.5 and c.finished_at < 2.6)
		print("SPAWN TEST ", "PASSED" if failures == 0 else "FAILED")
		get_tree().quit(failures)
		set_process(false)
