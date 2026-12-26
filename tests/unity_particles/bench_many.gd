# Measures what many small particle systems cost, and what pooling saves when effects are spawned often.
#   godot --path tests/unity_particles res://bench_many.tscn -- --count=200 [--away] [--kind=plain|timeline|burst]
# --away turns the camera so that nothing is in view. Prints one line of numbers per run.
extends Node3D

var count := 100
var away := false
var kind := "plain"
var frames := 0
var times: Array[float] = []
var draw_calls := 0
var cpu_render := 0.0
var process_time := 0.0
var vp: RID

func _make_material() -> ParticleProcessMaterial:
	var pm := ParticleProcessMaterial.new()
	pm.direction = Vector3(0, 1, 0)
	pm.spread = 30.0
	pm.initial_velocity_min = 1.0
	pm.initial_velocity_max = 2.0
	pm.gravity = Vector3(0, -2, 0)
	pm.scale_min = 0.05
	pm.scale_max = 0.1
	return pm

func _make_system(shared_pm: ParticleProcessMaterial, shared_mesh: Mesh) -> GPUParticles3D:
	var p: GPUParticles3D
	if kind == "plain":
		p = GPUParticles3D.new()
		p.amount = 20
		p.lifetime = 1.0
	else:
		p = ClassDB.instantiate("ParticleSystem3D")
		p.lifetime = 1.0
		p.rate_over_time = 20.0
		if kind == "burst":
			var b = ClassDB.instantiate("ParticleBurst")
			b.time = 0.0
			b.count_min = 10
			b.count_max = 10
			b.cycles = 0
			b.interval = 0.5
			p.bursts = [b]
	p.process_material = shared_pm
	p.draw_pass_1 = shared_mesh
	return p

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--count="):
			count = int(a.substr(8))
		elif a == "--away":
			away = true
		elif a.begins_with("--kind="):
			kind = a.substr(7)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var pm := _make_material()
	var mesh := QuadMesh.new()
	mesh.size = Vector2(1, 1)
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.billboard_mode = BaseMaterial3D.BILLBOARD_PARTICLES
	mesh.material = mat
	var side := int(ceil(sqrt(count)))
	for i in count:
		var p := _make_system(pm, mesh)
		p.position = Vector3((i % side) - side / 2.0, 0, -floori(i / float(side)))
		add_child(p)
		if p.has_method("play"):
			p.call("play")
	var cam := Camera3D.new()
	cam.position = Vector3(0, 3, 8)
	add_child(cam)
	cam.look_at(Vector3(0, 0, -side / 2.0))
	if away:
		cam.rotate_y(PI)
	vp = get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(vp, true)

func _process(delta: float) -> void:
	frames += 1
	if frames > 90:
		times.append(delta)
		draw_calls += int(Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME))
		process_time += Performance.get_monitor(Performance.TIME_PROCESS)
		cpu_render += RenderingServer.viewport_get_measured_render_time_cpu(vp)
	if times.size() >= 120:
		var sum := 0.0
		for t in times:
			sum += t
		print("RESULT kind=%s count=%d away=%s frame_ms=%.2f cpu_render_ms=%.3f process_ms=%.3f draw_calls=%.0f" % [kind, count, away, 1000.0 * sum / times.size(), cpu_render / times.size(), 1000.0 * process_time / times.size(), float(draw_calls) / times.size()])
		get_tree().quit()
