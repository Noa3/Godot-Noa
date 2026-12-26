# Functional test of ParticlePool (runs headless): spawn, automatic return, release, growing and recycling.
#   godot --headless --path tests/unity_particles res://pool_test.tscn
extends Node

var failed := false

func check(cond: bool, what: String) -> void:
	print(("ok   " if cond else "FAIL ") + what)
	if not cond:
		failed = true

func _make_scene(looping: bool) -> PackedScene:
	var root := Node3D.new()
	var p = ClassDB.instantiate("ParticleSystem3D")
	p.name = "Part"
	p.looping = looping
	p.duration = 0.2
	p.lifetime = 0.3
	p.rate_over_time = 20.0
	root.add_child(p)
	p.owner = root
	var ps := PackedScene.new()
	ps.pack(root)
	return ps

func _ready() -> void:
	var pool = ClassDB.instantiate("ParticlePool")
	pool.scene = _make_scene(false)
	pool.size = 2
	pool.max_size = 3
	add_child(pool)
	check(pool.get_free_count() == 2 and pool.get_active_count() == 0, "pool is filled with 2 hidden instances")
	var a: Node3D = pool.spawn(Transform3D(Basis(), Vector3(1, 2, 3)))
	check(a != null and a.visible and a.global_position.is_equal_approx(Vector3(1, 2, 3)), "spawn places and shows an instance")
	var b = pool.spawn()
	var c = pool.spawn()
	check(c != null and pool.get_active_count() == 3, "pool grows up to max_size")
	var d = pool.spawn()
	check(d == a, "when full, the oldest instance is recycled")
	pool.recycle_oldest = false
	check(pool.spawn() == null, "without recycling a full pool returns null")
	await get_tree().create_timer(1.2).timeout
	check(pool.get_active_count() == 0 and pool.get_free_count() == 3, "finished effects return by themselves")
	check(not a.visible, "released instances are hidden")
	var e = pool.spawn()
	check(e != null and pool.get_active_count() == 1, "a released instance can be spawned again")
	pool.release(e)
	check(pool.get_active_count() == 0, "release() frees an instance at once")
	# Looping effects never finish: auto_release_time frees them.
	var loop_pool = ClassDB.instantiate("ParticlePool")
	loop_pool.scene = _make_scene(true)
	loop_pool.size = 1
	loop_pool.auto_release_time = 0.4
	add_child(loop_pool)
	loop_pool.spawn()
	check(loop_pool.get_active_count() == 1, "looping effect stays active")
	await get_tree().create_timer(0.9).timeout
	check(loop_pool.get_active_count() == 0, "auto_release_time frees a looping effect")
	print("POOL TEST ", "FAILED" if failed else "PASSED")
	get_tree().quit(1 if failed else 0)
