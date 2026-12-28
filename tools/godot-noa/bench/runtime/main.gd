extends Node
# Runtime benchmark driver. Run headless and with a fixed time step:
#   godot --headless --fixed-fps 60 --path <this dir> -- scenario=process_script n=20000 frames=300
# Prints one line per scenario: "RESULT <scenario> key=value ...". Values are milliseconds per frame
# unless the key says otherwise. See README.md.

var scenario := "process_script"
var n := 10000
var frames := 300
var warmup := 30
var _frame := 0
var _t0 := 0
var _proc_acc := 0.0
var _phys_acc := 0.0
var _extra := {}
var _driver_nodes: Array = []
var _root2d: Node2D
var _root3d: Node3D
var _tex: ImageTexture
var _mesh: Mesh
var _setup_us := 0


func _ready() -> void:
	for arg in OS.get_cmdline_user_args():
		var kv := arg.split("=")
		if kv.size() == 2:
			match kv[0]:
				"scenario": scenario = kv[1]
				"n": n = int(kv[1])
				"frames": frames = int(kv[1])
				"warmup": warmup = int(kv[1])
				"rate": churn_rate = int(kv[1])
	var img := Image.create(16, 16, false, Image.FORMAT_RGBA8)
	img.fill(Color.WHITE)
	_tex = ImageTexture.create_from_image(img)
	_mesh = SphereMesh.new()
	_root2d = Node2D.new()
	_root3d = Node3D.new()
	add_child(_root2d)
	add_child(_root3d)
	var t := Time.get_ticks_usec()
	call("_setup_" + scenario)
	_setup_us = Time.get_ticks_usec() - t


func _setup_process_script() -> void:
	var s: Script = load("res://spinner.gd")
	for i in n:
		var node := Node2D.new()
		node.set_script(s)
		_root2d.add_child(node)


func _setup_process_empty() -> void:
	var s: Script = load("res://empty_process.gd")
	for i in n:
		var node := Node2D.new()
		node.set_script(s)
		_root2d.add_child(node)


# One script moves many plain nodes: measures transform propagation and server updates.
func _setup_transform_2d() -> void:
	for i in n:
		var node := Node2D.new()
		_root2d.add_child(node)
		_driver_nodes.append(node)


func _setup_sprites_2d() -> void:
	for i in n:
		var node := Sprite2D.new()
		node.texture = _tex
		_root2d.add_child(node)
		_driver_nodes.append(node)


func _setup_meshes_3d() -> void:
	for i in n:
		var node := MeshInstance3D.new()
		node.mesh = _mesh
		_root3d.add_child(node)
		_driver_nodes.append(node)


func _setup_physics_2d() -> void:
	var shape := CircleShape2D.new()
	shape.radius = 4.0
	var floor_body := StaticBody2D.new()
	var floor_shape := CollisionShape2D.new()
	floor_shape.shape = WorldBoundaryShape2D.new()
	floor_body.add_child(floor_shape)
	floor_body.position = Vector2(0, 600)
	_root2d.add_child(floor_body)
	var cols := 100
	for i in n:
		var b := RigidBody2D.new()
		var c := CollisionShape2D.new()
		c.shape = shape
		b.add_child(c)
		b.position = Vector2(20 + (i % cols) * 9, 500 - (i / cols) * 9)
		_root2d.add_child(b)


func _setup_physics_3d() -> void:
	var shape := SphereShape3D.new()
	shape.radius = 0.5
	var floor_body := StaticBody3D.new()
	var floor_shape := CollisionShape3D.new()
	floor_shape.shape = WorldBoundaryShape3D.new()
	floor_body.add_child(floor_shape)
	_root3d.add_child(floor_body)
	var cols := 20
	for i in n:
		var b := RigidBody3D.new()
		var c := CollisionShape3D.new()
		c.shape = shape
		b.add_child(c)
		b.position = Vector3((i % cols) * 1.1, 1.0 + ((i / cols) % 20) * 1.1, ((i / cols) / 20) * 1.1)
		_root3d.add_child(b)


# Instantiate, add and free a ~60 node scene; reports per-instance times instead of per-frame.
func _setup_instantiate() -> void:
	var root := Node2D.new()
	root.set_script(load("res://enemy_root.gd"))
	var body := Sprite2D.new()
	body.name = "Body"
	body.texture = _tex
	root.add_child(body)
	body.owner = root
	for i in 58:
		var c := Node2D.new()
		c.name = "Part%d" % i
		body.add_child(c)
		c.owner = root
	var ps := PackedScene.new()
	ps.pack(root)
	root.free()
	var count := n
	var t_inst := 0
	var t_add := 0
	var t_free := 0
	var list: Array = []
	for round in 3:
		list.clear()
		var t := Time.get_ticks_usec()
		for i in count:
			list.append(ps.instantiate())
		t_inst += Time.get_ticks_usec() - t
		t = Time.get_ticks_usec()
		for x in list:
			_root2d.add_child(x)
		t_add += Time.get_ticks_usec() - t
		t = Time.get_ticks_usec()
		for x in list:
			x.free()
		t_free += Time.get_ticks_usec() - t
	var k := 3.0 * count
	_extra = {
		"instantiate_us_each": t_inst / k, "add_child_us_each": t_add / k, "free_us_each": t_free / k,
	}
	frames = 1
	warmup = 0


# Steady state of a spawner (bullets, enemies, particles as nodes): n live scripted nodes,
# each frame 50 die and 50 are spawned. Shows the cost of adding/removing nodes in a big tree.
var _churn_pool: Array = []
var _churn_script: Script
var _churn_parent: Node2D


func _setup_churn() -> void:
	_churn_script = load("res://spinner.gd")
	_churn_parent = Node2D.new()
	_root2d.add_child(_churn_parent)
	for i in n:
		var node := Sprite2D.new()
		node.texture = _tex
		node.set_script(_churn_script)
		_churn_parent.add_child(node)
		_churn_pool.append(node)


var churn_rate := 50
var _churn_head := 0
var _churn_free_us := 0
var _churn_add_us := 0


func _churn_step() -> void:
	# The pool is a ring: the oldest 50 nodes die, 50 new ones take their slots.
	for i in churn_rate:
		var slot := _churn_head
		_churn_head = (_churn_head + 1) % _churn_pool.size()
		var t := Time.get_ticks_usec()
		_churn_pool[slot].free()
		var t2 := Time.get_ticks_usec()
		var node := Sprite2D.new()
		node.texture = _tex
		node.set_script(_churn_script)
		_churn_parent.add_child(node)
		_churn_pool[slot] = node
		_churn_free_us += t2 - t
		_churn_add_us += Time.get_ticks_usec() - t2


# Compile time of scripts (parse, analyze, compile): n generated scripts of ~400 lines, loaded one by one
# and then (second pass, fresh copies) with the threaded loader.
func _setup_load_scripts() -> void:
	DirAccess.make_dir_recursive_absolute("user://bench_scripts")
	var count := int(max(1, n))
	var lines := 0
	for pass_index in 2:
		for i in count:
			var src := "class_name Gen%d_%d\nextends Node2D\n\nsignal done(a: int)\n@export var speed: float = 3.0\n@export var hp: int = 10\nvar items: Array[int] = []\nvar cache := {}\n\n" % [pass_index, i]
			for f in 30:
				src += "func fn%d(a: int, b: float) -> float:\n\tvar r := 0.0\n\tfor j in range(a):\n\t\tr += sin(b * j) * speed\n\t\tif r > 100.0:\n\t\t\titems.append(j)\n\t\t\temit_signal(\"done\", j)\n\tcache[a] = r\n\tmatch a:\n\t\t0: return r\n\t\t1: return r * 2.0\n\t\t_: return r + float(hp)\n\n" % f
			var file := FileAccess.open("user://bench_scripts/g%d_%d.gd" % [pass_index, i], FileAccess.WRITE)
			file.store_string(src)
			lines += src.count("\n")
	var t := Time.get_ticks_usec()
	for i in count:
		ResourceLoader.load("user://bench_scripts/g0_%d.gd" % i, "", ResourceLoader.CACHE_MODE_IGNORE)
	var serial := (Time.get_ticks_usec() - t) / 1000.0
	t = Time.get_ticks_usec()
	for i in count:
		ResourceLoader.load_threaded_request("user://bench_scripts/g1_%d.gd" % i)
	for i in count:
		ResourceLoader.load_threaded_get("user://bench_scripts/g1_%d.gd" % i)
	var threaded := (Time.get_ticks_usec() - t) / 1000.0
	_extra = {"scripts": count, "lines_each": lines / (2.0 * count), "serial_ms": serial, "serial_ms_each": serial / count, "threaded_ms": threaded}
	frames = 1
	warmup = 0


# Tear down a big scene: free one parent holding n processing nodes (scene change, level unload).
func _setup_teardown() -> void:
	_teardown(false)


func _setup_teardown_grouped() -> void:
	_teardown(true)


func _teardown(p_grouped: bool) -> void:
	var s: Script = load("res://spinner.gd")
	var parent := Node2D.new()
	_root2d.add_child(parent)
	for i in n:
		var node := Sprite2D.new()
		node.texture = _tex
		node.set_script(s)
		if p_grouped:
			node.add_to_group("enemies")
		parent.add_child(node)
	var t := Time.get_ticks_usec()
	parent.free()
	_extra["free_all_ms"] = (Time.get_ticks_usec() - t) / 1000.0
	# Same again, but add n nodes to a new parent and time that too.
	var parent2 := Node2D.new()
	var t2 := Time.get_ticks_usec()
	for i in n:
		var node2 := Sprite2D.new()
		node2.texture = _tex
		node2.set_script(s)
		if p_grouped:
			node2.add_to_group("enemies")
		parent2.add_child(node2)
	_extra["build_ms"] = (Time.get_ticks_usec() - t2) / 1000.0
	t2 = Time.get_ticks_usec()
	_root2d.add_child(parent2)
	_extra["enter_tree_ms"] = (Time.get_ticks_usec() - t2) / 1000.0
	t2 = Time.get_ticks_usec()
	parent2.queue_free()
	await get_tree().process_frame
	_extra["queue_free_ms"] = (Time.get_ticks_usec() - t2) / 1000.0
	frames = 1
	warmup = 0


# Correctness check, not a benchmark: random adds, frees, reparents and priority changes; prints a
# hash of the exact order of _process/_physics_process calls. The hash must be identical between
# engine builds that only change speed.
var _order_nodes: Array = []
var _order_rng := RandomNumberGenerator.new()
var _order_script: Script
var _order_next_id := 1
var _order_hash := 0


func _setup_order_check() -> void:
	_order_rng.seed = 12345
	_order_script = load("res://order_node.gd")
	for i in 800:
		_order_spawn()
	frames = 300


func _order_spawn() -> void:
	var node := Node.new()
	node.set_script(_order_script)
	node.id = _order_next_id
	_order_next_id += 1
	node.process_priority = _order_rng.randi_range(-2, 2)
	node.physics_process_priority = _order_rng.randi_range(-2, 2)
	var parent: Node = self
	if not _order_nodes.is_empty() and _order_rng.randf() < 0.7:
		parent = _order_nodes[_order_rng.randi() % _order_nodes.size()]
	parent.add_child(node)
	_order_nodes.append(node)


func _order_step() -> void:
	for i in _order_rng.randi_range(0, 12):
		match _order_rng.randi() % 5:
			0, 1:
				_order_spawn()
			2:
				if _order_nodes.size() > 700:
					var idx := _order_rng.randi() % _order_nodes.size()
					var n: Node = _order_nodes[idx]
					# Children go too; drop them from the list.
					_order_nodes = _order_nodes.filter(func(x): return x != n and not n.is_ancestor_of(x))
					n.free()
			3:
				if _order_nodes.size() > 700:
					var n2: Node = _order_nodes[_order_rng.randi() % _order_nodes.size()]
					var p2: Node = _order_nodes[_order_rng.randi() % _order_nodes.size()]
					if n2 != p2 and not n2.is_ancestor_of(p2) and n2.get_parent() != p2:
						n2.reparent(p2)
			4:
				var n3: Node = _order_nodes[_order_rng.randi() % _order_nodes.size()]
				n3.process_priority = _order_rng.randi_range(-2, 2)
				n3.set_process(_order_rng.randf() < 0.8)
	for v in Recorder.log:
		_order_hash = hash([_order_hash, v])
	Recorder.log.clear()


func _setup_animation_players() -> void:
	var anim := Animation.new()
	anim.length = 1.0
	anim.loop_mode = Animation.LOOP_LINEAR
	var t := anim.add_track(Animation.TYPE_VALUE)
	anim.track_set_path(t, ".:position")
	anim.track_insert_key(t, 0.0, Vector2.ZERO)
	anim.track_insert_key(t, 0.5, Vector2(10, 5))
	anim.track_insert_key(t, 1.0, Vector2.ZERO)
	var t2 := anim.add_track(Animation.TYPE_VALUE)
	anim.track_set_path(t2, ".:rotation")
	anim.track_insert_key(t2, 0.0, 0.0)
	anim.track_insert_key(t2, 1.0, 1.0)
	var lib := AnimationLibrary.new()
	lib.add_animation("a", anim)
	for i in n:
		var node := Node2D.new()
		var ap := AnimationPlayer.new()
		node.add_child(ap)
		ap.add_animation_library("", lib)
		_root2d.add_child(node)
		ap.play("a")


func _setup_tweens_timers() -> void:
	for i in n:
		var node := Node2D.new()
		_root2d.add_child(node)
		var tw := node.create_tween().set_loops()
		tw.tween_property(node, "position", Vector2(10, 10), 1.0)
		tw.tween_property(node, "position", Vector2.ZERO, 1.0)
		var tm := Timer.new()
		tm.wait_time = 0.5
		tm.autostart = true
		node.add_child(tm)


func _setup_areas_rays() -> void:
	var shape := CircleShape2D.new()
	shape.radius = 5.0
	for i in n:
		var a := Area2D.new()
		var c := CollisionShape2D.new()
		c.shape = shape
		a.add_child(c)
		a.position = Vector2((i % 50) * 7, (i / 50) * 7)
		_root2d.add_child(a)
		var r := RayCast2D.new()
		r.target_position = Vector2(0, 30)
		r.position = a.position
		_root2d.add_child(r)


func _setup_areas_rays_3d() -> void:
	var shape := SphereShape3D.new()
	shape.radius = 0.5
	for i in n:
		var a := Area3D.new()
		var c := CollisionShape3D.new()
		c.shape = shape
		a.add_child(c)
		a.position = Vector3((i % 30) * 1.2, (i / 30) * 1.2, 0)
		_root3d.add_child(a)
		var r := RayCast3D.new()
		r.target_position = Vector3(0, 0, 5)
		r.position = a.position
		_root3d.add_child(r)


# Control tree without text (no font needed): rows of panels inside containers, resized every frame so the
# containers sort their children again.
func _setup_ui_containers() -> void:
	var root := Control.new()
	root.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(root)
	_driver_nodes.append(root)
	var vbox := VBoxContainer.new()
	vbox.set_anchors_preset(Control.PRESET_FULL_RECT)
	root.add_child(vbox)
	var rows := maxi(1, n / 20)
	for r in rows:
		var hbox := HBoxContainer.new()
		hbox.size_flags_vertical = Control.SIZE_EXPAND_FILL
		vbox.add_child(hbox)
		for c in 20:
			var p := ColorRect.new()
			p.color = Color(randf(), randf(), randf())
			p.custom_minimum_size = Vector2(4, 2)
			p.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			hbox.add_child(p)


func _setup_signals_groups() -> void:
	var recv := Node.new()
	var s := GDScript.new()
	s.source_code = "extends Node\nvar c := 0\nfunc hit(_a) -> void:\n\tc += 1\nfunc grp() -> void:\n\tc += 1\n"
	s.reload()
	recv.set_script(s)
	add_child(recv)
	var us := 0
	for round in 5:
		_root2d.add_user_signal("ping", [{"name": "a", "type": TYPE_INT}])
	for i in n:
		var node := Node.new()
		node.add_user_signal("ping", [{"name": "a", "type": TYPE_INT}])
		node.connect("ping", Callable(recv, "hit"))
		node.add_to_group("g")
		_root2d.add_child(node)
		_driver_nodes.append(node)


func _process(delta: float) -> void:
	_frame += 1
	if _frame == warmup + 1 or (warmup == 0 and _frame == 1):
		_t0 = Time.get_ticks_usec()
		_proc_acc = 0.0
		_phys_acc = 0.0
	match scenario:
		"transform_2d", "sprites_2d":
			var t := _frame * 0.01
			var i := 0
			for node in _driver_nodes:
				node.position = Vector2(i % 200, i / 200) * 4.0 + Vector2(sin(t), cos(t))
				i += 1
		"meshes_3d":
			var t := _frame * 0.01
			var i := 0
			for node in _driver_nodes:
				node.position = Vector3(i % 100, 0, i / 100) * 2.0 + Vector3(sin(t), 0, 0)
				i += 1
		"ui_containers":
			var root: Control = _driver_nodes[0]
			root.size = Vector2(800 + (_frame % 8) * 10, 600 + (_frame % 5) * 10)
		"churn":
			_churn_step()
		"order_check":
			_order_step()
		"signals_groups":
			for node in _driver_nodes:
				node.emit_signal("ping", 1)
			get_tree().call_group("g", "set_meta", "x", _frame)
	if _frame > warmup:
		_proc_acc += Performance.get_monitor(Performance.TIME_PROCESS)
		_phys_acc += Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS)
	if _frame >= warmup + frames:
		_finish()


func _rss_mb() -> float:
	var f := FileAccess.open("/proc/self/status", FileAccess.READ)
	if f == null:
		return -1.0
	while not f.eof_reached():
		var line := f.get_line()
		if line.begins_with("VmRSS:"):
			return float(line.split(" ", false)[1]) / 1024.0
	return -1.0


# Load time and memory of a big scene file (packed to user://, loaded back, instantiated).
func _setup_load_scene() -> void:
	var root := Node2D.new()
	root.name = "Level"
	for i in n:
		var c := Sprite2D.new()
		c.name = "S%d" % i
		c.texture = _tex
		c.position = Vector2(i, i)
		root.add_child(c)
		c.owner = root
	var ps := PackedScene.new()
	ps.pack(root)
	root.free()
	ResourceSaver.save(ps, "user://bench_level.tscn")
	ResourceSaver.save(ps, "user://bench_level.scn")
	var res := {}
	for ext in ["tscn", "scn"]:
		var rss0 := _rss_mb()
		var t := Time.get_ticks_usec()
		var loaded := ResourceLoader.load("user://bench_level." + ext, "", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene
		var t_load := Time.get_ticks_usec() - t
		t = Time.get_ticks_usec()
		var inst := loaded.instantiate()
		var t_inst := Time.get_ticks_usec() - t
		_extra["load_" + ext + "_ms"] = t_load / 1000.0
		_extra["instantiate_" + ext + "_ms"] = t_inst / 1000.0
		_extra["rss_delta_" + ext + "_mb"] = _rss_mb() - rss0
		inst.free()
	frames = 1
	warmup = 0


func _finish() -> void:
	var total_us := Time.get_ticks_usec() - _t0
	var m := float(frames)
	var res := {
		"n": n,
		"wall_ms_per_frame": snappedf(total_us / 1000.0 / m, 0.001),
		"process_ms": snappedf(_proc_acc * 1000.0 / m, 0.001),
		"physics_ms": snappedf(_phys_acc * 1000.0 / m, 0.001),
		"setup_ms": snappedf(_setup_us / 1000.0, 0.1),
		"rss_mb": snappedf(_rss_mb(), 0.1),
		"static_mem_mb": snappedf(OS.get_static_memory_usage() / 1048576.0, 0.1),
		"nodes": int(Performance.get_monitor(Performance.OBJECT_NODE_COUNT)),
		"objects": int(Performance.get_monitor(Performance.OBJECT_COUNT)),
		"resources": int(Performance.get_monitor(Performance.OBJECT_RESOURCE_COUNT)),
	}
	if scenario == "order_check":
		_extra["order_hash"] = _order_hash
	if scenario == "churn":
		_extra["free_ms_per_frame"] = _churn_free_us / 1000.0 / (frames + warmup)
		_extra["add_ms_per_frame"] = _churn_add_us / 1000.0 / (frames + warmup)
	for k in _extra:
		res[k] = _extra[k] if k == "order_hash" else snappedf(_extra[k], 0.01)
	print("RESULT ", scenario, " ", JSON.stringify(res))
	get_tree().quit()
