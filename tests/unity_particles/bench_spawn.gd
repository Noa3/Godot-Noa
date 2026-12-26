# Spawns effect scenes at a steady rate, either by instantiating and freeing them or through a ParticlePool.
#   godot --path tests/unity_particles res://bench_spawn.tscn -- --mode=instantiate|pool [--rate=6]
extends Node3D

var mode := "instantiate"
var rate := 6
var scene: PackedScene
var pool: Node
var frames := 0
var sum := 0.0
var counted := 0
var cpu_render := 0.0
var vp: RID
var alive: Array = [] # [node, time_left]

func _make_scene() -> PackedScene:
	var root := Node3D.new()
	root.name = "Effect"
	for i in 3:
		var p = ClassDB.instantiate("ParticleSystem3D")
		p.name = "Part%d" % i
		p.looping = false
		p.duration = 0.3
		p.lifetime = 0.8
		p.rate_over_time = 0.0
		var b = ClassDB.instantiate("ParticleBurst")
		b.count_min = 20
		b.count_max = 20
		p.bursts = [b]
		var pm := ParticleProcessMaterial.new()
		pm.direction = Vector3(0, 1, 0)
		pm.spread = 40.0
		pm.initial_velocity_min = 2.0
		pm.initial_velocity_max = 4.0
		p.process_material = pm
		var mesh := QuadMesh.new()
		mesh.size = Vector2(0.2, 0.2)
		var mat := StandardMaterial3D.new()
		mat.billboard_mode = BaseMaterial3D.BILLBOARD_PARTICLES
		mesh.material = mat
		p.draw_pass_1 = mesh
		root.add_child(p)
		p.owner = root
	var ps := PackedScene.new()
	ps.pack(root)
	return ps

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--mode="):
			mode = a.substr(7)
		elif a.begins_with("--rate="):
			rate = int(a.substr(7))
	var cam := Camera3D.new()
	cam.position = Vector3(0, 2, 12)
	add_child(cam)
	scene = _make_scene()
	if mode == "pool":
		pool = ClassDB.instantiate("ParticlePool")
		pool.scene = scene
		pool.size = 32
		pool.max_size = 400
		add_child(pool)
	vp = get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(vp, true)

func _process(delta: float) -> void:
	frames += 1
	for i in range(alive.size() - 1, -1, -1):
		alive[i][1] -= delta
		if alive[i][1] <= 0.0:
			alive[i][0].queue_free()
			alive.remove_at(i)
	for i in rate:
		var t := Transform3D(Basis(), Vector3((frames * 7 + i * 3) % 12 - 6, 0, 0))
		if mode == "pool":
			pool.spawn(t)
		else:
			var n: Node3D = scene.instantiate()
			add_child(n)
			n.global_transform = t
			alive.append([n, 1.2])
	if frames > 120:
		sum += delta
		counted += 1
		cpu_render += RenderingServer.viewport_get_measured_render_time_cpu(vp)
	if counted >= 180:
		var extra := ""
		if mode == "pool":
			extra = " active=%d free=%d" % [pool.get_active_count(), pool.get_free_count()]
		print("RESULT mode=%s rate=%d/frame frame_ms=%.2f cpu_render_ms=%.3f%s" % [mode, rate, 1000.0 * sum / counted, cpu_render / counted, extra])
		get_tree().quit()
