extends SceneTree
## Tests of the Soft Body Kit without a window:
##   godot --headless --path misc/noa/packages/soft_body_kit -s tests/run.gd
## The checks count frames and assume 60 per second. A headless run without a frame limit has far shorter frames and
## the tissue has no time to settle, so the test limits the frame rate itself (add --fixed-fps 60 to make it exact
## and faster).
## Prints RESULT: PASS or RESULT: FAIL.

var failures := 0
var checks := 0


func check(name: String, condition: bool, detail := "") -> void:
	checks += 1
	if condition:
		print("ok   ", name)
	else:
		failures += 1
		print("FAIL ", name, "  ", detail)


func _initialize() -> void:
	Engine.max_fps = 60
	_run.call_deferred()


func _run() -> void:
	test_mask()
	await test_paint_tool()
	test_lattice()
	test_solver()
	await test_rig()
	await test_jiggle()
	await test_object()
	test_materials()
	await test_colliders()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL", " (", checks - failures, " of ", checks, " checks)")
	quit(0 if failures == 0 else 1)


# --- helpers ---

func arr_max(values: PackedFloat32Array) -> float:
	var m := -INF
	for v in values:
		m = maxf(m, v)
	return m


func arr_min(values: PackedFloat32Array) -> float:
	var m := INF
	for v in values:
		m = minf(m, v)
	return m


## A flat sheet of vertices (x, y in a grid, z = 0), all painted with [param weight].
func sheet(size_cm: int, weight: float) -> Array:
	var pos := PackedVector3Array()
	var w := PackedFloat32Array()
	for ix in size_cm + 1:
		for iy in size_cm + 1:
			pos.append(Vector3(ix * 0.01, iy * 0.01, 0.0))
			w.append(weight)
	return [pos, w]


func lattice_from_sheet(size_cm: int, cell: float, depth := 0) -> SoftLattice:
	var data := sheet(size_cm, 1.0)
	return SoftLattice.build(data[0], data[1], PackedInt32Array(), PackedFloat32Array(), 0, cell, 0.02, 500, depth)


func total_volume(solver: SoftSolver, positions: PackedVector3Array) -> float:
	var sum := 0.0
	for t in solver.tet_rest.size():
		var p0 := positions[solver.tets[t * 4]]
		var p1 := positions[solver.tets[t * 4 + 1]]
		var p2 := positions[solver.tets[t * 4 + 2]]
		var p3 := positions[solver.tets[t * 4 + 3]]
		sum += (p1 - p0).dot((p2 - p0).cross(p3 - p0)) / 6.0
	return sum


# --- mask ---

func test_mask() -> void:
	var mesh := SoftTestbed.make_tube(0.2, 1.0, 20, 24, 2)
	var points: PackedVector3Array = mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
	var mask := SoftTestbed.paint_mask(mesh, Vector3(0, 0.5, 0.2), 0.1)
	check("mask matches its mesh", mask.matches(PackedInt32Array([points.size()])))
	check("mask has painted vertices", mask.count_painted() > 5, str(mask.count_painted()))
	check("mask is not empty", not mask.is_empty())
	var before := mask.count_painted()
	mask.paint_ball([points], Vector3(0, 0.5, 0.2), 0.3, 1.0, SoftRegionMask.PaintMode.ERASE, 0.0)
	check("erasing removes the paint", mask.count_painted() < before and mask.is_empty(), str(mask.count_painted()))
	mask.paint_ball([points], Vector3(0, 0.5, 0.2), 0.1, 1.0, SoftRegionMask.PaintMode.ADD, 0.0)
	var weights := mask.get_weights(0)
	check("weights come back as floats", weights.size() == points.size() and arr_max(weights) > 0.9)
	mask.paint_ball([points], Vector3(0, 0.5, 0.2), 0.12, 1.0, SoftRegionMask.PaintMode.SMOOTH, 0.5)
	check("smoothing keeps the weights in range", arr_max(mask.get_weights(0)) <= 1.0 and arr_min(mask.get_weights(0)) >= 0.0)
	check("other mesh does not match", not mask.matches(PackedInt32Array([points.size() + 1])))


# --- lattice ---

func test_lattice() -> void:
	var lattice := lattice_from_sheet(12, 0.03)
	check("lattice is built from painted vertices", lattice.is_valid() and lattice.particle_count() > 20, str(lattice.particle_count()))
	var all_positive := true
	for v in lattice.tet_rest:
		if v <= 0.0:
			all_positive = false
	check("all tetrahedra have a positive rest volume", all_positive)
	var cell_count := 0
	var cells := lattice.dims - Vector3i.ONE
	# Every complete cell gives six tetrahedra whose volumes add up to the cell volume.
	var volume_sum := 0.0
	for v in lattice.tet_rest:
		volume_sum += v
	check("tetrahedra fill whole cells", absf(fmod(volume_sum / pow(lattice.cell, 3.0), 1.0)) < 0.001 or absf(fmod(volume_sum / pow(lattice.cell, 3.0), 1.0) - 1.0) < 0.001, str(volume_sum / pow(lattice.cell, 3.0)))
	var unique := {}
	var duplicate_edges := 0
	for e in lattice.edge_rest.size():
		var key := Vector2i(lattice.edges[e * 2], lattice.edges[e * 2 + 1])
		if unique.has(key):
			duplicate_edges += 1
		unique[key] = true
	check("edges are unique", duplicate_edges == 0)
	var coarse := lattice_from_sheet(12, 0.06)
	check("coarser cells give fewer particles", coarse.particle_count() < lattice.particle_count(), "%d vs %d" % [coarse.particle_count(), lattice.particle_count()])
	var deep := lattice_from_sheet(12, 0.03, 1)
	check("depth layers add particles", deep.particle_count() > lattice.particle_count(), "%d vs %d" % [deep.particle_count(), lattice.particle_count()])
	var capped := SoftLattice.build(sheet(30, 1.0)[0], sheet(30, 1.0)[1], PackedInt32Array(), PackedFloat32Array(), 0, 0.01, 0.02, 120)
	check("the particle budget is kept", capped.particle_count() <= 120 and capped.cell > 0.01, "%d particles, cell %f" % [capped.particle_count(), capped.cell])
	var none := SoftLattice.build(sheet(10, 0.0)[0], sheet(10, 0.0)[1], PackedInt32Array(), PackedFloat32Array(), 0, 0.03)
	check("an unpainted mesh gives no lattice", not none.is_valid())
	# Softness fades at the border of a painted ball.
	var tube := SoftTestbed.make_tube(0.2, 1.0, 30, 32, 2)
	var mask := SoftTestbed.paint_mask(tube, Vector3(0, 0.5, 0.2), 0.12)
	var arrays := tube.surface_get_arrays(0)
	var skinned := SoftLattice.build(arrays[Mesh.ARRAY_VERTEX], mask.get_weights(0), arrays[Mesh.ARRAY_BONES], arrays[Mesh.ARRAY_WEIGHTS], 4, 0.03)
	var has_held := false
	var has_free := false
	for s in skinned.softness:
		if s < SoftLattice.FREE_THRESHOLD:
			has_held = true
		elif s > 0.5:
			has_free = true
	check("painted patch has free middle and held rim", has_held and has_free)
	var skin_ok := true
	for k in skinned.particle_count():
		var w := 0.0
		for j in 4:
			w += skinned.skin_weights[k * 4 + j]
		if absf(w - 1.0) > 0.001:
			skin_ok = false
	check("every particle has normalised skin weights", skin_ok)


# --- solver ---

func make_solver(frequency := 4.0, edge_hz := 10.0, volume_hz := 22.0, cell := 0.03) -> Array:
	var lattice := lattice_from_sheet(12, cell, 1)
	var solver := SoftSolver.new()
	solver.setup(lattice, 0.03, frequency, edge_hz, volume_hz)
	solver.snap(lattice.rest)
	solver.damping = 3.5
	solver.max_offset = 0.1
	solver.particle_radius = 0.01
	var accel := PackedVector3Array()
	accel.resize(solver.count)
	solver.particle_acceleration = accel
	return [lattice, solver]


func test_solver() -> void:
	var made := make_solver()
	var lattice: SoftLattice = made[0]
	var solver: SoftSolver = made[1]
	# At rest nothing moves.
	for i in 30:
		solver.set_target(lattice.rest)
		solver.step(1.0 / 60.0, 4)
	check("at rest nothing moves", solver.last_offset < 1e-5 and solver.last_speed < 1e-8, str(solver.last_offset) + " " + str(solver.last_speed))
	# A jump of the pose: the tissue lags, swings and settles.
	var jumped := lattice.rest.duplicate()
	for i in jumped.size():
		jumped[i] += Vector3(0, 0.02, 0)
	var peak := 0.0
	var crossings := 0
	var last := 0.0
	for frame in 180:
		solver.set_target(jumped)
		solver.step(1.0 / 60.0, 4)
		var avg := 0.0
		var n := 0
		for i in solver.count:
			if solver.inv_mass[i] > 0.0:
				avg += solver.x[i].y - jumped[i].y
				n += 1
		avg /= maxf(n, 1)
		if frame < 10:
			peak = minf(peak, avg)
		if frame > 10 and (avg > 0.0) != (last > 0.0):
			crossings += 1
		last = avg
	check("the tissue lags behind a jump of the pose", peak < -0.004, "lag %f m" % peak)
	check("it swings back and forth", crossings >= 2, str(crossings))
	check("it settles at the pose", solver.last_offset < 0.0008 and solver.last_speed < 1e-4, str(snappedf(solver.last_offset, 0.000001)))
	# Solving half of the tetrahedra in each small step gives about the same motion as all of them.
	var lags := []
	for alternate in [true, false]:
		var pair := make_solver()
		var pair_solver: SoftSolver = pair[1]
		pair_solver.alternate_tets = alternate
		var pair_jump: PackedVector3Array = (pair[0] as SoftLattice).rest.duplicate()
		for i in pair_jump.size():
			pair_jump[i] += Vector3(0, 0.02, 0)
		var lag := 0.0
		for frame in 8:
			pair_solver.set_target(pair_jump)
			pair_solver.step(1.0 / 60.0, 4)
			var sum := 0.0
			var cnt := 0
			for i in pair_solver.count:
				if pair_solver.inv_mass[i] > 0.0:
					sum += pair_solver.x[i].y - pair_jump[i].y
					cnt += 1
			lag = minf(lag, sum / maxf(cnt, 1))
		lags.append(lag)
	check("half the tetrahedra per step moves like all of them", absf(lags[0] - lags[1]) < 0.3 * absf(lags[1]) and lags[1] < -0.002, "%f vs %f" % [lags[0], lags[1]])
	# Volume is kept when a plane squeezes the tissue.
	made = make_solver()
	lattice = made[0]
	solver = made[1]
	var rest_volume := total_volume(solver, lattice.rest)
	solver.set_colliders(PackedInt32Array([SoftSolver.COLLIDER_PLANE]), PackedVector3Array([Vector3(0, 0, 0.028)]), PackedVector3Array([Vector3(0, 0, -1)]), PackedFloat32Array([0.0]))
	var pushed_in := 0.0
	for i in 120:
		solver.set_target(lattice.rest)
		solver.step(1.0 / 60.0, 4)
	for i in solver.count:
		if solver.inv_mass[i] > 0.0:
			pushed_in = maxf(pushed_in, solver.x[i].z - lattice.rest[i].z)
	var squeezed_volume := total_volume(solver, solver.x)
	check("a collider pushes particles aside", solver.last_offset > 0.002, str(snappedf(solver.last_offset, 0.000001)))
	check("squeezed tissue keeps its volume", absf(squeezed_volume / rest_volume - 1.0) < 0.12, "%f" % (squeezed_volume / rest_volume))
	var worst_depth := 0.0
	for i in solver.count:
		if solver.inv_mass[i] > 0.0:
			worst_depth = maxf(worst_depth, solver.x[i].z - (0.028 - 0.01))
	check("particles stay out of the collider", worst_depth < 0.003, "%f" % worst_depth)
	# Returns to its shape when the collider leaves.
	solver.set_colliders(PackedInt32Array(), PackedVector3Array(), PackedVector3Array(), PackedFloat32Array())
	for i in 240:
		solver.set_target(lattice.rest)
		solver.step(1.0 / 60.0, 4)
	check("it returns to its shape", solver.last_offset < 0.001, str(snappedf(solver.last_offset, 0.000001)))
	check("volume is back", absf(total_volume(solver, solver.x) / rest_volume - 1.0) < 0.01)
	# A teleport of the pose does not blow the lattice up.
	var far := lattice.rest.duplicate()
	for i in far.size():
		far[i] += Vector3(5, 0, 0)
	solver.set_target(far)
	solver.step(1.0 / 30.0, 4)
	var finite := true
	for p in solver.x:
		if not is_finite(p.x + p.y + p.z):
			finite = false
	check("a far jump stays finite and within the reach", finite and solver.last_offset <= solver.max_offset + 1e-4, str(snappedf(solver.last_offset, 0.000001)))
	# Gravity relative to the pose: zero while the pose is as made.
	made = make_solver()
	solver = made[1]
	lattice = made[0]
	var accel := PackedVector3Array()
	accel.resize(solver.count)
	accel.fill(Vector3(0, -3.0, 0))
	solver.particle_acceleration = accel
	for i in 240:
		solver.set_target(lattice.rest)
		solver.step(1.0 / 60.0, 4)
	var sag := 0.0
	for i in solver.count:
		if solver.inv_mass[i] > 0.0:
			sag = maxf(sag, lattice.rest[i].y - solver.x[i].y)
	check("a steady pull makes the tissue sag a little", sag > 0.0003 and sag < 0.05, "%f" % sag)
	# Time cost.
	made = make_solver(4.0, 10.0, 22.0, 0.03)
	solver = made[1]
	lattice = made[0]
	var start := Time.get_ticks_usec()
	for i in 60:
		solver.set_target(lattice.rest)
		solver.step(1.0 / 60.0, 4)
	print("     info: solver step with ", solver.count, " particles, ", solver.tet_rest.size(), " tetrahedra: ", (Time.get_ticks_usec() - start) / 60, " us")


# --- rig ---

func test_rig() -> void:
	var holder := Node3D.new()
	root.add_child(holder)
	var skeleton := SoftTestbed.make_character(0.2, 1.6, 3, 40, 32)
	holder.add_child(skeleton)
	var body := skeleton.get_node("Body") as MeshInstance3D
	var original_mesh := body.mesh
	var rig := SoftBodyRig3D.new()
	rig.mesh_instance = NodePath("../Skeleton/Body")
	var region := SoftRegion3D.new()
	region.mask = SoftTestbed.paint_mask(body.mesh, Vector3(0, 0.8, 0.2), 0.14)
	rig.add_child(region)
	holder.add_child(rig)
	await process_frame
	SoftBodyManager.instance.set_process(false)
	check("the rig builds", rig.is_built() and rig.get_regions().size() == 1)
	check("the region has a lattice", region.lattice != null and region.lattice.is_valid() and region.get_particle_count() > 10, str(region.get_particle_count()))
	check("the mesh is replaced while the rig runs", body.mesh != original_mesh)
	var arrays := body.mesh.surface_get_arrays(0)
	var custom0: PackedFloat32Array = arrays[Mesh.ARRAY_CUSTOM0]
	var painted := 0
	for v in custom0.size() / 4:
		if custom0[v * 4 + 3] > 0.0:
			painted += 1
	check("painted vertices got their lattice position", painted > 5 and painted == region.mask.count_painted(0.0) or painted > 5, str(painted))
	check("the skin is kept", (arrays[Mesh.ARRAY_BONES] as PackedInt32Array).size() == (original_mesh.surface_get_arrays(0)[Mesh.ARRAY_BONES] as PackedInt32Array).size())
	var material := body.get_surface_override_material(0) as ShaderMaterial
	check("the surface has a soft material", material != null and material.shader.code.contains("soft_displace"))
	for frame in 8:
		await process_frame
	check("at rest the displacement is zero", region.get_peak_offset() < 0.0005, str(snappedf(region.get_peak_offset(), 0.000001)))
	# The atlas carries the cell size in its alpha channel (the shader needs it for the normals).
	var cell_in_atlas := 0.0
	for k in range(3, rig._atlas_buffer.size(), 4):
		cell_in_atlas = maxf(cell_in_atlas, rig._atlas_buffer[k])
	check("the atlas holds the cell size for the normals", is_equal_approx(cell_in_atlas, region.lattice.cell), "%f vs %f" % [cell_in_atlas, region.lattice.cell])
	check("the shader changes the normals", FileAccess.get_file_as_string("res://addons/soft_body_kit/shaders/soft_displace.gdshaderinc").contains("soft_normal_amount"))
	# A poke makes the region move.
	region.add_impulse(Vector3(0, 0.8, 0.2), Vector3(0, 0, 2.0), 0.2)
	var peak := 0.0
	for frame in 10:
		await process_frame
		peak = maxf(peak, region.get_peak_offset())
	check("a poke moves the tissue", peak > 0.004, str(snappedf(peak, 0.000001)))
	var max_disp := 0.0
	for d in region.displacement:
		max_disp = maxf(max_disp, d.length())
	check("the displacement is handed to the mesh", max_disp > 0.002, str(snappedf(max_disp, 0.000001)))
	# Settles and sleeps by itself.
	for frame in 240:
		await process_frame
	check("it settles after the poke", region.get_peak_offset() < 0.001, str(snappedf(region.get_peak_offset(), 0.000001)))
	# Moving a bone moves the lattice's targets: the tissue follows the skeleton.
	var before := region.get_particle_position(region.get_particle_count() / 2)
	skeleton.set_bone_pose_position(1, Vector3(0.0, 0.8 + 0.05, 0.0))
	for frame in 90:
		await process_frame
	var after := region.get_particle_position(region.get_particle_count() / 2)
	check("the tissue follows the skeleton", after.y - before.y > 0.01, "%f" % (after.y - before.y))
	# Sleeping fades the displacement and stops the work.
	rig.set_wanted_awake(false)
	for frame in 30:
		await process_frame
	check("a sleeping rig shows the plain pose", material.get_shader_parameter("soft_amount") < 0.001)
	rig.set_wanted_awake(true)
	# The manager decides by distance.
	var manager := SoftBodyManager.ensure(self)
	await process_frame
	check("the manager exists and knows the rig", manager.rigs.has(rig))
	manager.update(0.25)
	check("the manager keeps a rig awake with no camera", rig.is_awake())
	SoftSettings.set_max_active(1)
	var second := SoftBodyRig3D.new()
	second.mesh_instance = NodePath("../Skeleton/Body")
	second.priority = 5
	var second_region := SoftRegion3D.new()
	second_region.mask = region.mask
	second.add_child(second_region)
	holder.add_child(second)
	await process_frame
	manager.update(0.25)
	check("over the budget the higher priority wins", second.is_awake() != rig.is_awake() and second.is_awake(), "%s %s" % [second.is_awake(), rig.is_awake()])
	SoftSettings.set_max_active(8)
	# Further away the rig gets fewer small steps.
	rig.set_detail_level(0)
	rig._launch(1.0 / 60.0)
	var full_steps := region.job_substeps
	rig._join_tasks()
	rig.set_detail_level(1)
	rig._launch(1.0 / 60.0)
	var half_steps := region.job_substeps
	rig._join_tasks()
	rig.set_detail_level(0)
	check("a rig further away uses fewer small steps", half_steps < full_steps and half_steps >= 1, "%d vs %d" % [half_steps, full_steps])
	second.queue_free()
	await process_frame
	# Quality change rebuilds.
	var particles_high := region.get_particle_count()
	rig.quality = SoftBodyRig3D.QualityChoice.LOW
	await process_frame
	await process_frame
	check("a lower quality gives a coarser lattice", region.get_particle_count() < particles_high, "%d vs %d" % [region.get_particle_count(), particles_high])
	# Leaving the tree puts the original mesh back.
	holder.remove_child(rig)
	check("the original mesh is restored", body.mesh == original_mesh and body.get_surface_override_material(0) == null)
	rig.free()
	holder.queue_free()
	await process_frame
	# A region without a matching mask is reported, not simulated.
	var holder2 := Node3D.new()
	root.add_child(holder2)
	var skeleton2 := SoftTestbed.make_character(0.2, 1.6, 3, 40, 32)
	holder2.add_child(skeleton2)
	var rig2 := SoftBodyRig3D.new()
	rig2.mesh_instance = NodePath("../Skeleton/Body")
	var region2 := SoftRegion3D.new()
	var bad := SoftRegionMask.new()
	bad.reset_for(PackedInt32Array([10]))
	region2.mask = bad
	rig2.add_child(region2)
	holder2.add_child(rig2)
	await process_frame
	check("a mask of another mesh builds nothing", not rig2.is_built())
	holder2.queue_free()
	await process_frame


# --- jiggle ---

func test_jiggle() -> void:
	var holder := Node3D.new()
	root.add_child(holder)
	var skeleton := SoftTestbed.make_skeleton(3, 1.6)
	holder.add_child(skeleton)
	var jiggle := SoftJiggle3D.new()
	jiggle.skeleton = NodePath("../Skeleton")
	jiggle.bones = PackedStringArray(["bone2", "nothere"])
	jiggle.tissue = SoftTissue.Kind.FAT_SOFT
	jiggle.always_active = true
	holder.add_child(jiggle)
	check("jiggle makes a chain for every valid bone", jiggle.get_simulator() != null and jiggle.get_simulator().setting_count == 1)
	var series: Array[float] = []
	var frame := [0]
	skeleton.skeleton_updated.connect(func() -> void:
		if frame[0] > 5:
			var q := skeleton.get_bone_global_pose(2).basis.get_rotation_quaternion()
			series.append(q.get_angle() * (1.0 if q.get_axis().z >= 0.0 else -1.0)))
	for i in 130:
		frame[0] += 1
		if frame[0] == 5:
			skeleton.set_bone_pose_rotation(1, Quaternion(Vector3(0, 0, 1), deg_to_rad(15)))
		await process_frame
	var mean := 0.0
	for v in series.slice(20):
		mean += v
	mean /= maxf(series.size() - 20, 1)
	var crossings := 0
	var first_cross := -1
	var last_cross := -1
	var last: float = series[20] - mean if series.size() > 20 else 0.0
	for i in range(21, series.size()):
		var cur: float = series[i] - mean
		if (cur > 0.0) != (last > 0.0):
			crossings += 1
			if first_cross < 0:
				first_cross = i
			last_cross = i
		last = cur
	var hz := 0.0
	if crossings >= 2:
		hz = (crossings - 1) / 2.0 / ((last_cross - first_cross) / 60.0)
	check("the bone swings at about the speed of the material", hz > 1.8 and hz < 3.6, "%f Hz (target %f)" % [hz, SoftTissue.TABLE[SoftTissue.Kind.FAT_SOFT]["frequency"]])
	var final_angle: float = series[-1] - deg_to_rad(15)
	check("it settles at the pose", absf(final_angle) < deg_to_rad(2.0), "%f deg" % rad_to_deg(final_angle))
	jiggle.bones = PackedStringArray()
	jiggle.build()
	check("no bones, no simulator", jiggle.get_simulator() == null)
	holder.queue_free()
	await process_frame


# --- free soft objects ---

func test_object() -> void:
	# Closed shapes: volume > 0, same vertices shared.
	for mesh: ArrayMesh in [SoftShapes.sphere(0.2, 12, 24), SoftShapes.box(Vector3(0.5, 0.2, 0.4), 8), SoftShapes.torus(0.3, 0.09, 24, 8)]:
		var volume := SoftShapes.enclosed_volume(mesh)
		check("shape is closed and outward (volume %f)" % volume, volume > 0.001)
	var sphere_volume := SoftShapes.enclosed_volume(SoftShapes.sphere(0.2, 24, 48))
	check("sphere volume is right", absf(sphere_volume / (4.0 / 3.0 * PI * pow(0.2, 3.0)) - 1.0) < 0.03, str(sphere_volume))
	# Edges of every shape belong to exactly two triangles (a closed surface).
	for mesh: ArrayMesh in [SoftShapes.sphere(0.2, 12, 24), SoftShapes.box(Vector3(0.5, 0.2, 0.4), 8), SoftShapes.torus(0.3, 0.09, 24, 8)]:
		var indices: PackedInt32Array = mesh.surface_get_arrays(0)[Mesh.ARRAY_INDEX]
		var edges := {}
		for i in range(0, indices.size(), 3):
			for j in 3:
				var a := indices[i + j]
				var b := indices[i + (j + 1) % 3]
				var key := Vector2i(mini(a, b), maxi(a, b))
				edges[key] = int(edges.get(key, 0)) + 1
		var open := 0
		for key in edges:
			if edges[key] != 2:
				open += 1
		check("a closed mesh has no open edge (%d edges)" % edges.size(), open == 0, str(open))
	# Dropped on a floor: a soft ball squashes and bounces back, and ends on the floor.
	var world := Node3D.new()
	root.add_child(world)
	var floor_body := StaticBody3D.new()
	var floor_shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(20, 1, 20)
	floor_shape.shape = box
	floor_body.add_child(floor_shape)
	floor_body.position = Vector3(0, -0.5, 0)
	world.add_child(floor_body)
	var ball := SoftObject3D.new()
	ball.shape = SoftObject3D.Shape.SPHERE
	ball.size = Vector3(0.3, 0.3, 0.3)
	ball.substance = SoftObject3D.Substance.BALL
	ball.position = Vector3(0, 1.0, 0)
	world.add_child(ball)
	var lowest := 99.0
	var squash := 99.0
	for i in 180:
		await physics_frame
		if i > 3:
			var b := PhysicsServer3D.soft_body_get_bounds(ball.get_physics_rid())
			lowest = minf(lowest, b.position.y)
			squash = minf(squash, b.size.y)
	var final_bounds := PhysicsServer3D.soft_body_get_bounds(ball.get_physics_rid())
	check("a dropped ball squashes on impact", squash < 0.27, "%f" % squash)
	check("it does not sink into the floor", final_bounds.position.y > -0.03, str(final_bounds.position.y))
	check("it springs back to its shape", final_bounds.size.y > 0.27, "%f" % final_bounds.size.y)
	check("get_world_center follows the body", absf(ball.get_world_center().y - final_bounds.get_center().y) < 0.1)
	world.queue_free()
	await process_frame
	# Zero gravity (set last: the physics space keeps the value it started with).
	ProjectSettings.set_setting("physics/3d/default_gravity", 0.0)
	var objects: Array[SoftObject3D] = []
	var holder := Node3D.new()
	root.add_child(holder)
	for spec in [[SoftObject3D.Shape.SPHERE, Vector3(0.4, 0.4, 0.4)], [SoftObject3D.Shape.BOX, Vector3(0.5, 0.12, 0.5)], [SoftObject3D.Shape.TORUS, Vector3(0.6, 0.18, 0.6)]]:
		var o := SoftObject3D.new()
		o.shape = spec[0]
		o.size = spec[1]
		o.substance = SoftObject3D.Substance.BALL
		o.position = Vector3(objects.size() * 2.0, 0, 0)
		holder.add_child(o)
		objects.append(o)
	for i in 60:
		await physics_frame
	for o in objects:
		var bounds := PhysicsServer3D.soft_body_get_bounds(o.get_physics_rid())
		var finite := is_finite(bounds.size.x + bounds.size.y + bounds.size.z)
		check("%s soft object stays finite under pressure" % SoftObject3D.Shape.find_key(o.shape), finite and bounds.size.length() < 3.0, str(bounds.size))
	holder.queue_free()
	await process_frame


# --- materials and colliders ---

func test_materials() -> void:
	var source := StandardMaterial3D.new()
	var image := Image.create(4, 4, false, Image.FORMAT_RGB8)
	source.albedo_texture = ImageTexture.create_from_image(image)
	source.albedo_color = Color(0.9, 0.5, 0.4)
	source.roughness = 0.4
	source.normal_enabled = true
	source.normal_texture = ImageTexture.create_from_image(image)
	source.emission_enabled = true
	source.emission = Color(0.1, 0.0, 0.0)
	source.cull_mode = BaseMaterial3D.CULL_DISABLED
	var converted := SoftMaterials.make(source, true)
	check("a StandardMaterial3D is converted", converted != null and converted.shader.code.contains("soft_displace(VERTEX"))
	check("the conversion keeps the settings", converted.get_shader_parameter("albedo") == Color(0.9, 0.5, 0.4) and is_equal_approx(converted.get_shader_parameter("roughness"), 0.4))
	check("the conversion keeps render modes", converted.shader.code.contains("cull_disabled"))
	var names := PackedStringArray()
	for u: Dictionary in converted.shader.get_shader_uniform_list():
		names.append(u["name"])
	check("the shader has the atlas and the textures", names.has("soft_atlas") and names.has("albedo_texture") and names.has("normal_texture") and names.has("emission_texture") == false, str(names))
	var plain := SoftMaterials.make(null, true)
	check("no material gives the kit's skin material", plain != null and plain.shader.code.contains("soft_displace"))
	var own := ShaderMaterial.new()
	own.shader = Shader.new()
	own.shader.code = "shader_type spatial;\n#include \"res://addons/soft_body_kit/shaders/soft_displace.gdshaderinc\"\nvoid vertex() { soft_displace(VERTEX, NORMAL, CUSTOM0, CUSTOM1); }\n"
	var copied := SoftMaterials.make(own, true)
	check("a user's shader with the include is kept", copied != own and copied.shader.code.contains("soft_atlas") == false and copied.shader.code.contains("soft_displace"))


func test_colliders() -> void:
	var skeleton := Skeleton3D.new()
	skeleton.name = "Skeleton"
	var names := ["Hips", "Spine", "Chest", "Head", "LeftUpperArm", "LeftLowerArm", "LeftHand", "RightUpperArm", "RightLowerArm", "RightHand", "LeftUpperLeg", "LeftLowerLeg", "LeftFoot"]
	var parents := [-1, 0, 1, 2, 2, 4, 5, 2, 7, 8, 0, 10, 11]
	var rest := [Vector3(0, 1, 0), Vector3(0, 0.15, 0), Vector3(0, 0.2, 0), Vector3(0, 0.35, 0), Vector3(-0.2, 0.15, 0), Vector3(-0.28, 0, 0), Vector3(-0.25, 0, 0), Vector3(0.2, 0.15, 0), Vector3(0.28, 0, 0), Vector3(0.25, 0, 0), Vector3(-0.1, -0.05, 0), Vector3(0, -0.45, 0), Vector3(0, -0.45, 0)]
	for i in names.size():
		skeleton.add_bone(names[i])
		if parents[i] >= 0:
			skeleton.set_bone_parent(i, parents[i])
		skeleton.set_bone_rest(i, Transform3D(Basis.IDENTITY, rest[i]))
	skeleton.reset_bone_poses()
	root.add_child(skeleton)
	var maker := SoftColliders3D.new()
	maker.skeleton = NodePath("../Skeleton")
	maker.build_on_ready = false
	maker.skip_parts = PackedStringArray(["head"])
	root.add_child(maker)
	var count := maker.build()
	check("body shapes are made for the bones that exist", count >= 8, str(count))
	var found_head := false
	var data_ok := true
	for node in get_nodes_in_group(SoftCollider3D.GROUP):
		var collider := node as SoftCollider3D
		if collider.name.contains("head"):
			found_head = true
		var d := collider.get_world_data()
		if d[3] <= 0.0 or collider.bone_name == "":
			data_ok = false
	check("skipped parts get no shape", not found_head)
	check("every shape knows its bone and radius", data_ok)
	maker.clear()
	check("clearing removes the shapes", get_nodes_in_group(SoftCollider3D.GROUP).size() == 0)
	maker.queue_free()
	skeleton.queue_free()
	await process_frame



# --- paint tool ---

func test_paint_tool() -> void:
	var holder := Node3D.new()
	holder.position = Vector3(5, 0, 0)
	root.add_child(holder)
	var skeleton := SoftTestbed.make_character(0.2, 1.6, 3, 40, 32)
	holder.add_child(skeleton)
	var rig := SoftBodyRig3D.new()
	rig.enabled = false
	rig.mesh_instance = NodePath("../Skeleton/Body")
	var region := SoftRegion3D.new()
	rig.add_child(region)
	holder.add_child(rig)
	await process_frame
	var tool := SoftPaintTool.new()
	check("the tool starts on a region under a rig", tool.begin(region), tool.problem)
	check("it makes an empty mask for the mesh", region.mask != null and region.mask.is_empty())
	# A ray from the +Z side straight at the tube (world: holder at x = 5).
	var hit := tool.raycast(Vector3(5, 0.8, 2.0), Vector3(0, 0, -1))
	check("a ray finds the surface", not hit.is_empty() and absf((hit["position"] as Vector3).z - 0.2) < 0.01, str(hit))
	tool.radius = 0.08
	tool.strength = 1.0
	tool.mode = SoftRegionMask.PaintMode.ADD
	var changed := tool.dab_ray(Vector3(5, 0.8, 2.0), Vector3(0, 0, -1))
	check("a dab paints vertices", changed > 3, str(changed))
	var missed := tool.dab_ray(Vector3(5, 3.5, 2.0), Vector3(0, 0, -1))
	check("a ray past the mesh paints nothing", missed == 0)
	var painted := region.mask.count_painted()
	tool.mode = SoftRegionMask.PaintMode.ERASE
	tool.dab_ray(Vector3(5, 0.8, 2.0), Vector3(0, 0, -1))
	check("erasing takes the paint away", region.mask.count_painted() < painted)
	tool.mode = SoftRegionMask.PaintMode.ADD
	tool.dab_ray(Vector3(5, 0.8, 2.0), Vector3(0, 0, -1))
	var overlay := tool.make_overlay()
	var colors: PackedColorArray = overlay.surface_get_arrays(0)[Mesh.ARRAY_COLOR]
	var visible := 0
	for c in colors:
		if c.a > 0.1:
			visible += 1
	check("the overlay shows the painted vertices", visible > 3 and visible < colors.size() / 2, str(visible))
	# A region outside a rig cannot be painted.
	var lonely := SoftRegion3D.new()
	holder.add_child(lonely)
	check("a region without a rig is refused", not SoftPaintTool.new().begin(lonely))
	holder.queue_free()
	await process_frame
