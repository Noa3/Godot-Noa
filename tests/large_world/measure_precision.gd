extends SceneTree
# Measures what happens to positions far from the zero point in a normal (32-bit) build.
# Run: godot --headless --path tests/large_world -s measure_precision.gd
# It prints a markdown table. Nothing here needs a window.

const DISTANCES := [0.0, 1000.0, 10000.0, 100000.0, 1000000.0, 10000000.0]

func _ulp(x: float) -> float:
	# Distance from x to the next 32-bit float: the smallest step a Vector3 can make there.
	var b := PackedByteArray()
	b.resize(4)
	b.encode_float(0, x)
	var bits := b.decode_u32(0)
	b.encode_u32(0, bits + 1)
	var next := b.decode_float(0)
	b.encode_float(0, x)
	return next - b.decode_float(0)

func _initialize() -> void:
	print("## Precision of 32-bit positions (Vector3/Transform3D)")
	print("")
	print("| Distance from zero | Smallest step | Camera move 1 mm: vertex error (max) | Screen error at 2 m, 1080p (px) |")
	print("|---|---|---|---|")
	var px_per_m := 1080.0 / (2.0 * 2.0 * tan(deg_to_rad(75.0) * 0.5)) # pixels per meter at 2 m, fov 75
	for d in DISTANCES:
		var max_err := 0.0
		for k in 40:
			# Camera at d + k mm looking down -z, an object 2 m in front with a vertex 0.3 m to the side.
			var cam := Transform3D(Basis(), Vector3(d + 0.001 * k, 1.0, 0.0))
			var obj := Transform3D(Basis(), Vector3(d + 0.7, 1.0, -2.0))
			var local := Vector3(0.3, 0.2, 0.1)
			# What a 32-bit renderer does: view * model * vertex, all in 32-bit floats.
			var view := cam.affine_inverse()
			var got := view * (obj * local)
			# The exact answer in 64-bit math.
			var exact := Vector3(
				(d + 0.7 + 0.3) - (d + 0.001 * k),
				(1.0 + 0.2) - 1.0,
				(-2.0 + 0.1) - 0.0)
			max_err = maxf(max_err, (got - exact).length())
		print("| %s m | %s mm | %.2f mm | %.1f |" % [String.num(d, 0), String.num(_ulp(d) * 1000.0, 3), max_err * 1000.0, max_err * px_per_m])
	print("")
	print("(the error comes from rounding the two positions to 32 bits before they are subtracted)")
	print("")
	await _physics_table()
	quit()

func _physics_table() -> void:
	print("## Physics: slanted ray and a slow body")
	print("")
	print("| Distance from zero | Ray hit error (x) | Slow body: moved in 2 s at 0.2 m/s (expected 400.0 mm) |")
	print("|---|---|---|")
	var root_node := Node3D.new()
	root.add_child(root_node)
	for d in DISTANCES:
		var floor_body := StaticBody3D.new()
		var fs := CollisionShape3D.new()
		var box := BoxShape3D.new()
		box.size = Vector3(400, 2, 40)
		fs.shape = box
		floor_body.add_child(fs)
		floor_body.position = Vector3(d, -1.0, 0.0)
		root_node.add_child(floor_body)
		var ball := RigidBody3D.new()
		var bs := CollisionShape3D.new()
		var sph := SphereShape3D.new()
		sph.radius = 0.5
		bs.shape = sph
		ball.add_child(bs)
		ball.gravity_scale = 0.0
		ball.can_sleep = false
		ball.linear_damp_mode = RigidBody3D.DAMP_MODE_REPLACE
		ball.linear_damp = 0.0
		ball.position = Vector3(d, 3.0, 5.0)
		root_node.add_child(ball)
		await physics_frame
		await physics_frame
		# A ray that falls 20 m while it goes 100 m sideways: it meets the floor top (y = 0) at x = d + 50.
		var space := root_node.get_world_3d().direct_space_state
		var q := PhysicsRayQueryParameters3D.create(Vector3(d, 10.0, 0.0), Vector3(d + 100.0, -10.0, 0.0))
		var hit := space.intersect_ray(q)
		var ex := NAN
		if not hit.is_empty():
			ex = absf((hit.position.x as float) - (d + 50.0)) * 1000.0
		ball.linear_velocity = Vector3(0.2, 0, 0)
		var x0 := ball.global_position.x
		for i in 120:
			await physics_frame
		var moved := (ball.global_position.x - x0) * 1000.0
		print("| %s m | %.2f mm | %.1f mm |" % [String.num(d, 0), ex, moved])
		floor_body.queue_free()
		ball.queue_free()
		await physics_frame
