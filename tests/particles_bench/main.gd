# Many-particle load bench. Measures what a particle load costs and how much of it is spent on dead particles.
#
#   godot --path tests/particles_bench -- --case=many --systems=500 --amount=32
#   godot --path tests/particles_bench -- --case=dead --amount=20000 --emit-for=1.0
#   godot --path tests/particles_bench -- --case=ratio --amount=20000 --ratio=0.25
#   godot --path tests/particles_bench -- --case=overdraw --amount=40 --size=6
#   godot --path tests/particles_bench -- --case=lit --amount=4000 --lights=8 [--shading=vertex|pixel|unshaded]
#   godot --path tests/particles_bench -- --case=dead --amount=20000 --living=0|1 [--seed=7]   (draw all slots or only the living ones)
#   godot --path tests/particles_bench -- --case=flags --scene=trail|subemitter|restart|clear --seed=7 --shotframe=N --shotfile=x.png
#   godot --path tests/particles_bench -- --case=tight --amount=400 --size=1.5 [--mesh=quad|tight]
#
# Common: --warmup=2.0 --seconds=4.0 --out=result.json [--ratio-cost] [--budget=0.5] [--offscreen]
# --offscreen switches the (empty) main window viewport off, so only the SubViewport is rendered and nothing is
# presented. Use it on a GPU whose swapchain cannot be created for the window (for example an iGPU that drives no
# display), together with the engine flags --gpu-index N and --gpu-profile (put them before the "--").
# Output: one line "BENCH case=... frame_ms=... draw_calls=... ..." with the average over the measuring window.
# The cloud has a software GPU (lavapipe): absolute milliseconds mean nothing there, counts and ratios do.
# Counts of simulated and drawn particles come from tools/godot-noa/bench/particles/pstats.patch (local engine patch).
extends Node3D

var args := {}
var vp: SubViewport
var cam: Camera3D
var times: Array[float] = []
var draws: Array[int] = []
var prims: Array[int] = []
var t_start := 0.0
var last_us := 0
var warmup := 2.0
var seconds := 4.0
var emit_off_at := -1.0
var emitting_nodes: Array = []
var done := false
var events := {} # frame number -> Array[Callable], run in _process (the flags case)

func _arg(key: String, default: Variant) -> Variant:
	if not args.has(key):
		return default
	var v: String = args[key]
	match typeof(default):
		TYPE_INT: return int(v)
		TYPE_FLOAT: return float(v)
		_: return v

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--"):
			var kv := a.substr(2).split("=", true, 1)
			args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	if args.has("living"):
		# --living=0 draws every slot, --living=1 only the living ones (project setting rendering/particles/draw_living_only).
		RenderingServer.particles_set_draw_living_only(args["living"] == "1")
	warmup = _arg("warmup", 2.0)
	seconds = _arg("seconds", 4.0)
	vp = SubViewport.new()
	vp.size = Vector2i(960, 540)
	vp.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(vp)
	if args.has("offscreen"):
		# Detach the SubViewport from the window first: the renderer only draws viewports reachable from an active root.
		RenderingServer.viewport_set_parent_viewport(vp.get_viewport_rid(), RID())
		RenderingServer.viewport_set_active(get_tree().root.get_viewport_rid(), false)
	var root := Node3D.new()
	vp.add_child(root)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.1, 0.1, 0.12)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.3, 0.3, 0.3)
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	cam = Camera3D.new()
	cam.position = Vector3(0, 1.5, 7)
	root.add_child(cam)
	var c: String = _arg("case", "many")
	call("_case_" + c, root)
	cam.look_at(Vector3(0, 1, 0))
	last_us = Time.get_ticks_usec()
	t_start = Time.get_ticks_msec() / 1000.0
	print("BENCH start case=", c, " args=", args)

func _soft_texture() -> Texture2D:
	var g := Gradient.new()
	g.set_color(0, Color(1, 1, 1, 0.9))
	g.set_color(1, Color(1, 1, 1, 0))
	var t := GradientTexture2D.new()
	t.gradient = g
	t.fill = GradientTexture2D.FILL_RADIAL
	t.fill_from = Vector2(0.5, 0.5)
	t.fill_to = Vector2(1.0, 0.5)
	t.width = 128
	t.height = 128
	return t

func _material(shading := "unshaded", additive := false) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.billboard_mode = BaseMaterial3D.BILLBOARD_PARTICLES
	m.albedo_texture = _soft_texture()
	m.albedo_color = Color(1, 0.8, 0.6)
	m.vertex_color_use_as_albedo = false
	match shading:
		"unshaded": m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		"vertex": m.shading_mode = BaseMaterial3D.SHADING_MODE_PER_VERTEX
		_: m.shading_mode = BaseMaterial3D.SHADING_MODE_PER_PIXEL
	if additive:
		m.blend_mode = BaseMaterial3D.BLEND_MODE_ADD
	return m

func _process_material(radius := 1.0, speed := 0.6) -> ParticleProcessMaterial:
	var pm := ParticleProcessMaterial.new()
	pm.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_SPHERE
	pm.emission_sphere_radius = radius
	pm.direction = Vector3(0, 1, 0)
	pm.spread = 40.0
	pm.initial_velocity_min = speed * 0.5
	pm.initial_velocity_max = speed
	pm.gravity = Vector3.ZERO
	return pm

func _make(amount: int, size: float, lifetime := 2.0, shading := "unshaded") -> GPUParticles3D:
	var p := GPUParticles3D.new()
	p.amount = amount
	p.lifetime = lifetime
	p.process_material = _process_material()
	var mesh := QuadMesh.new()
	mesh.size = Vector2(size, size)
	mesh.material = _material(shading)
	p.draw_pass_1 = mesh
	p.visibility_aabb = AABB(Vector3(-10, -10, -10), Vector3(20, 20, 20))
	p.amount_ratio = _arg("ratio", 1.0)
	if args.has("seed"):
		p.use_fixed_seed = true
		p.seed = int(args["seed"])
	return p

# Many small systems with the same material: dispatches, compute lists, draw calls.
func _case_many(root: Node3D) -> void:
	var n: int = _arg("systems", 500)
	var amount: int = _arg("amount", 32)
	var pm := _process_material(0.3, 0.8)
	var mesh := QuadMesh.new()
	mesh.size = Vector2(0.15, 0.15)
	mesh.material = _material()
	var side := int(ceil(sqrt(n)))
	for i in n:
		var p := GPUParticles3D.new()
		p.amount = amount
		p.lifetime = 2.0
		p.process_material = pm
		p.draw_pass_1 = mesh
		p.visibility_aabb = AABB(Vector3(-2, -2, -2), Vector3(4, 4, 4))
		p.position = Vector3((i % side) - side / 2.0, 0, -floorf(i / float(side)))
		root.add_child(p)

# One system, emission stopped after --emit-for seconds: how long do dead slots stay in the dispatch and the draw?
func _case_dead(root: Node3D) -> void:
	var p := _make(_arg("amount", 20000), _arg("size", 0.1))
	p.lifetime = _arg("lifetime", 4.0)
	root.add_child(p)
	emitting_nodes.append(p)
	emit_off_at = _arg("emit-for", 1.0)

# Paths that change the flags word of a slot (--scene=trail|subemitter|restart|clear), driven by frame numbers so
# that two builds draw the same pictures (use with --seed, --shotframe and --fixed-fps 60):
#   trail:      trails with a one-shot system next to it (trail pass, explosiveness, randomness)
#   subemitter: a system that spawns into another one (not pixel-deterministic: the slot order depends on atomics)
#   restart:    restart() twice and emitting off/on while living
#   clear:      restart() right before the end of emission, then a change of the amount (buffers are re-created)
func _case_flags(root: Node3D) -> void:
	var scene: String = _arg("scene", "restart")
	var seed_value: int = int(_arg("seed", 7))
	match scene:
		"trail":
			var p := _make(400, 0.1, 1.5)
			p.trail_enabled = true
			p.trail_lifetime = 0.4
			var rm := RibbonTrailMesh.new()
			rm.size = 0.08
			rm.sections = 4
			rm.section_segments = 1
			rm.material = _material()
			p.draw_pass_1 = rm
			p.use_fixed_seed = true
			p.seed = seed_value
			root.add_child(p)
			var q := _make(6000, 0.06, 1.0)
			q.one_shot = true
			q.explosiveness = 0.3
			q.randomness = 0.5
			q.position = Vector3(2, 0, 0)
			q.use_fixed_seed = true
			q.seed = seed_value + 1
			root.add_child(q)
		"subemitter":
			var sub_pm := _process_material(0.1, 2.0)
			sub_pm.spread = 180.0
			sub_pm.gravity = Vector3(0, -2, 0)
			var sub := _make(6000, 0.05, 1.0)
			sub.process_material = sub_pm
			sub.emitting = false
			sub.name = "Sub"
			sub.use_fixed_seed = true
			sub.seed = seed_value
			root.add_child(sub)
			var pm := _process_material(0.2, 2.0)
			pm.gravity = Vector3(0, -3, 0)
			pm.sub_emitter_mode = ParticleProcessMaterial.SUB_EMITTER_CONSTANT
			pm.sub_emitter_frequency = 8.0
			pm.sub_emitter_keep_velocity = true
			var p := _make(300, 0.1, 1.5)
			p.process_material = pm
			p.sub_emitter = NodePath("../Sub")
			p.use_fixed_seed = true
			p.seed = seed_value + 1
			root.add_child(p)
		"restart":
			var p := _make(6000, 0.06, 1.5)
			p.use_fixed_seed = true
			p.seed = seed_value
			root.add_child(p)
			events[50] = [func() -> void: p.restart()]
			events[80] = [func() -> void: p.emitting = false]
			events[100] = [func() -> void: p.emitting = true]
			events[120] = [func() -> void: p.restart()]
		"clear":
			var p := _make(6000, 0.06, 1.0)
			p.one_shot = true
			p.explosiveness = 0.5
			p.use_fixed_seed = true
			p.seed = seed_value
			root.add_child(p)
			events[40] = [func() -> void: p.restart()]
			events[90] = [func() -> void: p.amount = 8000]
			events[110] = [func() -> void: p.restart()]

# amount_ratio below 1: does it cut simulation and draw cost?
func _case_ratio(root: Node3D) -> void:
	var p := _make(_arg("amount", 20000), _arg("size", 0.1))
	root.add_child(p)
	print("BENCH ratio set to ", p.amount_ratio)

# Large soft quads close to the camera: fill rate.
func _case_overdraw(root: Node3D) -> void:
	var p := _make(_arg("amount", 40), _arg("size", 6.0), 3.0)
	p.process_material = _process_material(0.5, 0.1)
	root.add_child(p)
	cam.position = Vector3(0, 1, 4)

# Lit particles with many lights.
func _case_lit(root: Node3D) -> void:
	var p := _make(_arg("amount", 4000), _arg("size", 0.25), 3.0, _arg("shading", "pixel"))
	(p.draw_pass_1.material as StandardMaterial3D).albedo_color = Color(0.9, 0.9, 0.9)
	root.add_child(p)
	var n: int = _arg("lights", 8)
	for i in n:
		var l := OmniLight3D.new()
		l.omni_range = 4.0
		l.light_energy = 1.5
		l.shadow_enabled = _arg("shadows", "0") == "1"
		l.position = Vector3(cos(i * TAU / n) * 2.0, 1.0 + (i % 3) * 0.5, sin(i * TAU / n) * 2.0)
		l.light_color = Color.from_hsv(float(i) / n, 0.4, 1.0)
		root.add_child(l)

# Systems spread over distance, to see what the distance reduction and the limit do.
#   --case=far --systems=60 --amount=500 [--reduce=1] [--budget=20000] [--spacing=4]
# Prints how the ratios came out: near, far, sum of expected particles.
var far_nodes: Array = []
func _case_far(root: Node3D) -> void:
	var n: int = _arg("systems", 60)
	var amount: int = _arg("amount", 500)
	var spacing: float = _arg("spacing", 4.0)
	ProjectSettings.set_setting("rendering/particles/distance_reduction/enabled", false)
	var pm := _process_material(0.4, 0.5)
	var mesh := QuadMesh.new()
	mesh.size = Vector2(0.3, 0.3)
	mesh.material = _material()
	for i in n:
		var p := GPUParticles3D.new()
		p.amount = amount
		p.lifetime = 2.0
		p.process_material = pm
		p.draw_pass_1 = mesh
		p.visibility_aabb = AABB(Vector3(-2, -2, -2), Vector3(4, 4, 4))
		p.position = Vector3(((i % 5) - 2) * 1.2, 0, -float(i) * spacing)
		p.use_fixed_seed = true
		p.seed = i + 1
		root.add_child(p)
		far_nodes.append(p)
	cam.position = Vector3(0, 2, 6)
	if args.has("budget"):
		RenderingServer.particles_set_budget(int(args["budget"]))

# Quad or tight polygon mesh around the opaque part of the texture.
func _case_tight(root: Node3D) -> void:
	var p := _make(_arg("amount", 400), _arg("size", 1.5), 3.0)
	root.add_child(p)
	cam.position = Vector3(0, 1, 4)

func _process(_delta: float) -> void:
	if done:
		return
	var now := Time.get_ticks_usec()
	var dt := (now - last_us) / 1000.0
	last_us = now
	if events.has(Engine.get_process_frames()):
		for callable in events[Engine.get_process_frames()]:
			callable.call()
	if args.has("shotframe") and Engine.get_process_frames() == int(args["shotframe"]):
		vp.get_texture().get_image().save_png(args["shotfile"])
		print("BENCH shot at frame ", Engine.get_process_frames())
		get_tree().quit()
		return
	if args.has("shotframe"):
		return
	var t := Time.get_ticks_msec() / 1000.0 - t_start
	if emit_off_at >= 0.0 and t >= emit_off_at:
		for n in emitting_nodes:
			n.emitting = false
		emit_off_at = -1.0
	if t >= warmup:
		times.append(dt)
		draws.append(int(Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME)))
		prims.append(int(Performance.get_monitor(Performance.RENDER_TOTAL_PRIMITIVES_IN_FRAME)))
	if t >= warmup + seconds:
		done = true
		var s := 0.0
		for x in times:
			s += x
		var d := 0.0
		for x in draws:
			d += x
		var pr := 0.0
		for x in prims:
			pr += x
		var n := maxf(times.size(), 1)
		if far_nodes.size() > 0:
			var sum := 0.0
			var line := ""
			for i in far_nodes.size():
				var r: float = far_nodes[i].get_applied_amount_ratio()
				sum += r * far_nodes[i].amount
				if i % 10 == 0:
					line += " d=%.0f:%.2f" % [-far_nodes[i].position.z + 6.0, r]
			print("BENCH ratios", line, " expected_total=", int(sum), " budget=", RenderingServer.particles_get_budget())
		print("BENCH case=", _arg("case", "many"), " frames=", times.size(), " frame_ms=", snappedf(s / n, 0.01), " draw_calls=", snappedf(d / n, 0.1), " primitives=", snappedf(pr / n, 1.0))
		if args.has("shot"):
			vp.get_texture().get_image().save_png(args["shot"])
		get_tree().quit()
