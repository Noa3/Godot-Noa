extends SceneTree

# HairGroomSimulation checks without a window: godot --headless --path tests/hair_groom_sim
# A made-up groom (roots on a sphere of 0.1 m, strands that follow the scalp and then fall, like tests/hair_groom_cards) is drawn by a
# HairGroom3D and moved by a HairGroomSimulation. Prints "RESULT: PASS" or the failed checks, exit code 1 on failure.

var failures := 0
var checks := 0

func check(cond: bool, what: String) -> void:
	checks += 1
	if not cond:
		failures += 1
		print("FAIL: ", what)

func near(a: float, b: float, eps := 0.0001) -> bool:
	return absf(a - b) <= eps

func make_groom(n: int, seed_value := 7) -> HairGroom:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	var offsets := PackedInt32Array()
	var pts := PackedVector3Array()
	for s in n:
		offsets.append(s * 12)
		var polar := acos(rng.randf_range(0.12, 1.0))
		var around := rng.randf_range(0.0, TAU)
		var d := Vector3(sin(polar) * cos(around), cos(polar), -sin(polar) * sin(around))
		var p := d * 0.1
		var v := (d + Vector3(0, -0.2, 0)).normalized() * 0.012
		for k in 12:
			pts.append(p)
			p += v
			if p.length() < 0.1:
				p = p.normalized() * 0.1
			v += Vector3(0, -0.003, 0)
			if v.length() > 0.012:
				v = v.normalized() * 0.012
	offsets.append(n * 12)
	var g := HairGroom.new()
	g.strand_offsets = offsets
	g.points = pts
	return g

func _initialize() -> void:
	_run.call_deferred()

func settle(sim: HairGroomSimulation, seconds: float) -> void:
	for i in int(seconds * 60.0):
		sim.step(1.0 / 60.0)

func count_inside(vertices: PackedVector3Array, holder: Node3D, center: Vector3, radius: float) -> int:
	var n := 0
	for i in range(0, vertices.size(), 2):
		if (holder.global_transform * vertices[i]).distance_to(center) < radius:
			n += 1
	return n

func strand_lengths(vertices: PackedVector3Array, groom: HairGroom) -> PackedFloat32Array:
	# Length of the center line of every strand from the moved ribbon vertices (two per point).
	var result := PackedFloat32Array()
	var base := 0
	for s in groom.get_strand_count():
		var n := groom.get_strand_point_count(s)
		var length := 0.0
		for k in n - 1:
			var a := (vertices[2 * (base + k)] + vertices[2 * (base + k) + 1]) * 0.5
			var b := (vertices[2 * (base + k + 1)] + vertices[2 * (base + k + 1) + 1]) * 0.5
			length += a.distance_to(b)
		result.append(length)
		base += n
	return result

func _run() -> void:
	if not ClassDB.class_exists("StrandSolver"):
		print("StrandSolver is not in this build: nothing to check.")
		print("RESULT: SKIP")
		quit(0)
		return
	var groom := make_groom(600)
	var rest_lengths := PackedFloat32Array()
	for s in groom.get_strand_count():
		rest_lengths.append(groom.get_strand_length(s))

	var holder := Node3D.new()
	root.add_child(holder)
	var hair := HairGroom3D.new()
	hair.groom = groom
	hair.lod_levels = 1
	holder.add_child(hair)
	var sim := HairGroomSimulation.new()
	sim.guide_count = 100
	hair.add_child(sim)
	await process_frame
	await process_frame
	check(hair.is_dynamic_mesh(), "the simulation asks for an updatable mesh")
	check(sim.is_active(), "the simulation is active")
	check(sim.get_simulated_strand_count() == 100, "100 guide strands (%d)" % sim.get_simulated_strand_count())
	var rest_vertices: PackedVector3Array = hair.get_level_instance(0).mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]

	# Not stepped yet: the hair is where it was. After a first step with gravity it has hardly moved (it was already hanging).
	sim.step(1.0 / 60.0)
	var first := sim.get_moved_vertices()
	check(first.size() == rest_vertices.size(), "one moved vertex per vertex of the mesh")
	var worst := 0.0
	for i in first.size():
		worst = maxf(worst, first[i].distance_to(rest_vertices[i]))
	check(worst < 0.01, "one step moves the hair by less than 1 cm (%f)" % worst)

	# Roots stay pinned and strands keep their length while everything swings: the head jumps 0.3 m to the side and back.
	var root_error := 0.0
	var length_error := 0.0
	for frame in 180:
		holder.position.x = 0.3 * sin(frame * 0.07)
		sim.step(1.0 / 60.0)
		if frame % 30 == 29:
			var v := sim.get_moved_vertices()
			var lengths := strand_lengths(v, groom)
			var base := 0
			for s in groom.get_strand_count():
				var n := groom.get_strand_point_count(s)
				var root_world := holder.global_transform * ((v[2 * base] + v[2 * base + 1]) * 0.5)
				var root_rest := holder.global_transform * ((rest_vertices[2 * base] + rest_vertices[2 * base + 1]) * 0.5)
				root_error = maxf(root_error, root_world.distance_to(root_rest))
				length_error = maxf(length_error, absf(lengths[s] / rest_lengths[s] - 1.0))
				base += n
	check(root_error < 0.004, "roots stay on the head while it moves (%f m)" % root_error)
	check(length_error < 0.25, "strands keep about their length while swinging (%f)" % length_error)

	# The hair lags behind the head: after a quick move the hair center is left of where the rest pose would be.
	holder.position.x = 0.0
	settle(sim, 1.0)
	var calm := sim.get_moved_vertices()
	holder.position.x = 0.5
	sim.step(1.0 / 60.0)
	var after := sim.get_moved_vertices()
	var tip_calm := Vector3()
	var tip_after := Vector3()
	var tips := 0
	var base2 := 0
	for s in groom.get_strand_count():
		var n := groom.get_strand_point_count(s)
		var t := 2 * (base2 + n - 1)
		tip_calm += calm[t]
		tip_after += after[t]
		tips += 1
		base2 += n
	tip_calm /= tips
	tip_after /= tips
	# In the space of the hair: the head moved +0.5 in x, so the hair (in the hair's space) moves -x.
	check(tip_after.x - tip_calm.x < -0.01, "hair lags behind a moving head (tips moved %f in the hair's space)" % (tip_after.x - tip_calm.x))

	# Settling: with the head still, the hair comes to rest.
	settle(sim, 4.0)
	var a := sim.get_moved_vertices()
	sim.step(1.0 / 60.0)
	var b := sim.get_moved_vertices()
	var motion := 0.0
	for i in a.size():
		motion = maxf(motion, a[i].distance_to(b[i]))
	check(motion < 0.0005, "the hair comes to rest (%f m per frame)" % motion)

	# A sphere collider pushes the hair out: first count the vertices that lie in a sphere below the front hair without a collider.
	var shape_node := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = 0.05
	shape_node.shape = sphere
	shape_node.position = Vector3(0, -0.1, 0.12)
	holder.add_child(shape_node)
	holder.position.x = 0.0
	settle(sim, 3.0)
	var free_inside := count_inside(sim.get_moved_vertices(), holder, shape_node.global_position, 0.05 - 0.005)
	sim.collision_shapes = [sim.get_path_to(shape_node)]
	settle(sim, 3.0)
	var inside := count_inside(sim.get_moved_vertices(), holder, shape_node.global_position, 0.05 - 0.005)
	check(free_inside > 10, "without the collider part of the hair hangs in the sphere (%d vertices)" % free_inside)
	check(inside <= free_inside / 20, "the collider sphere pushes the hair out (%d of %d vertices left inside)" % [inside, free_inside])

	# Without a groom nothing breaks.
	var lone_holder := HairGroom3D.new()
	root.add_child(lone_holder)
	var lone := HairGroomSimulation.new()
	lone_holder.add_child(lone)
	await process_frame
	check(not lone.is_active(), "no groom, not active")
	lone.step(0.016)
	lone_holder.free()

	# Wind moves the hair sideways.
	sim.collision_shapes = []
	sim.reset()
	await process_frame
	await process_frame
	settle(sim, 2.0)
	var still := sim.get_moved_vertices()
	sim.wind = Vector3(8, 0, 0)
	settle(sim, 3.0)
	var windy := sim.get_moved_vertices()
	var drift := 0.0
	for i in range(0, windy.size(), 2):
		drift += windy[i].x - still[i].x
	drift /= windy.size() / 2
	check(drift > 0.003, "wind pushes the hair along (average %f m)" % drift)
	print("info: %d guides, %d strands: solver %.0f us, moving all strands %.0f us" % [sim.get_simulated_strand_count(), groom.get_strand_count(), sim.get_step_time_usec(), sim.get_deform_time_usec()])
	print("%d checks, %d failed" % [checks, failures])
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	quit(0 if failures == 0 else 1)
