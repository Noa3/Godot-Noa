extends SceneTree
## Checks of the Destruction Kit without a window (needs Jolt Physics, which Godot-Noa has built in):
##   godot --headless --path misc/noa/packages/destruction_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

var failures := 0
var holder: Node3D


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func settle(frames: int) -> void:
	for i in frames:
		await physics_frame


func _initialize() -> void:
	await process_frame
	holder = Node3D.new()
	root.add_child(holder)
	test_fracture()
	await test_wall()
	await test_limits()
	await test_dust()
	await test_contact()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(1 if failures > 0 else 0)


## Volume of a closed mesh by tetrahedra (Godot's clockwise triangles: the sign is flipped).
func mesh_volume(mesh: Mesh) -> float:
	var total := 0.0
	for s in mesh.get_surface_count():
		var arrays := mesh.surface_get_arrays(s)
		var v: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		var index = arrays[Mesh.ARRAY_INDEX]
		var count: int = v.size() if index == null or index.is_empty() else index.size()
		for c in range(0, count, 3):
			var ids := [c, c + 1, c + 2]
			if index != null and not index.is_empty():
				ids = [index[c], index[c + 1], index[c + 2]]
			total += -(v[ids[0]] as Vector3).dot((v[ids[1]] as Vector3).cross(v[ids[2]])) / 6.0
	return total


## A closed surface has no net vector area (the sum of the triangle normals times their areas is zero).
func net_area_ratio(mesh: ArrayMesh) -> float:
	var net := Vector3.ZERO
	var total := 0.0
	for s in mesh.get_surface_count():
		var v: PackedVector3Array = mesh.surface_get_arrays(s)[Mesh.ARRAY_VERTEX]
		for c in range(0, v.size(), 3):
			var n := (v[c + 2] - v[c]).cross(v[c + 1] - v[c]) * 0.5
			net += n
			total += n.length()
	return net.length() / maxf(total, 1e-9)


func test_fracture() -> void:
	var box := BoxMesh.new()
	box.size = Vector3(4, 3, 0.3)
	var shapes := {
		"wall": box,
		"sphere": SphereMesh.new(),
		"cylinder": CylinderMesh.new(),
	}
	for name in shapes:
		var mesh: Mesh = shapes[name]
		var data := FractureTool.fracture(mesh, 24, 1)
		check(data != null, "%s: fracture returns data" % name)
		if data == null:
			continue
		check(data.get_piece_count() >= 20 and data.get_piece_count() <= 24, "%s: about 24 pieces (%d)" % [name, data.get_piece_count()])
		check(FractureTool.last_warnings.is_empty(), "%s: no warnings (%s)" % [name, str(FractureTool.last_warnings.slice(0, 2))])
		var whole := mesh_volume(mesh)
		check(absf(data.get_total_volume() - whole) < whole * 1e-4, "%s: the pieces add up to the volume of the mesh (%.5f of %.5f)" % [name, data.get_total_volume(), whole])
		var open := 0
		for piece_mesh in data.piece_meshes:
			if net_area_ratio(piece_mesh) > 1e-4:
				open += 1
		check(open == 0, "%s: every piece is a closed solid (%d are not)" % [name, open])
		check(data.get_bond_count() > data.get_piece_count() / 2, "%s: touching pieces are bonded (%d bonds)" % [name, data.get_bond_count()])
		for b in data.get_bond_count():
			check(data.bond_a[b] < data.get_piece_count() and data.bond_b[b] < data.get_piece_count() and data.bond_areas[b] > 0.0, "%s: bond %d is valid" % [name, b])
			if failures > 8:
				break
		for shape in data.piece_shapes:
			check(shape.points.size() >= 4, "%s: a piece has a convex shape" % name)
			if failures > 8:
				break
	# The same seed gives the same pieces.
	var a := FractureTool.fracture(box, 12, 7)
	var b := FractureTool.fracture(box, 12, 7)
	var c := FractureTool.fracture(box, 12, 8)
	check(a.piece_origins == b.piece_origins, "the same seed gives the same pieces")
	check(a.piece_origins != c.piece_origins, "another seed gives other pieces")
	# Clustered: more small pieces near the focus.
	var clustered := FractureTool.fracture(box, 40, 3, FractureTool.Pattern.CLUSTERED, Vector3(-1.5, 0, 0), 1.0)
	var near := 0
	var far := 0
	for origin in clustered.piece_origins:
		if origin.x < 0.0:
			near += 1
		else:
			far += 1
	check(near > far, "a clustered pattern puts more pieces near the focus (%d near, %d far)" % [near, far])
	# A single material and several.
	check(FractureTool.fracture(ArrayMesh.new(), 8, 1) == null, "an empty mesh gives no data")


func make_wall(pieces := 40, anchor := Destructible3D.Anchor.BOTTOM) -> Destructible3D:
	var wall := Destructible3D.new()
	var box := BoxMesh.new()
	box.size = Vector3(4, 3, 0.3)
	wall.source_mesh = box
	wall.piece_count = pieces
	wall.anchor = anchor
	wall.strength = Destructible3D.Strength.BRICK
	wall.mass = 600.0
	holder.add_child(wall)
	wall.fracture_in_editor()
	return wall


func test_wall() -> void:
	var ground := StaticBody3D.new()
	var ground_shape := CollisionShape3D.new()
	var ground_box := BoxShape3D.new()
	ground_box.size = Vector3(100, 1, 100)
	ground_shape.shape = ground_box
	ground_shape.position.y = -0.5
	ground.add_child(ground_shape)
	holder.add_child(ground)
	var wall := make_wall()
	wall.position = Vector3(0, 1.5, 0)
	await settle(3)
	check(wall.fracture_data != null and wall.fracture_data.get_piece_count() > 30, "the wall is fractured (%d pieces)" % wall.fracture_data.get_piece_count())
	check(not wall.is_broken(), "an intact wall is not broken")
	check(wall.damage(Vector3(0, 3, 0), 1.0) == 0 and not wall.is_broken(), "a hit below the threshold does nothing")
	# The intact wall costs one mesh and one shape.
	var meshes := 0
	var shapes := 0
	for child in wall.get_children(true):
		if child is MeshInstance3D:
			meshes += 1
		if child is CollisionShape3D:
			shapes += 1
	check(meshes == 1 and shapes == 1, "an intact wall has one mesh and one shape (%d, %d)" % [meshes, shapes])

	var broke_count := [0]
	var damaged_count := [0]
	wall.broke.connect(func(n: int) -> void: broke_count[0] += n)
	wall.damaged.connect(func(_p: Vector3, _i: float) -> void: damaged_count[0] += 1)
	# A hard hit at the top middle: the pieces there come off, the foot stays.
	var released := wall.damage(Vector3(0, 3.0, 0), 900.0, 1.2)
	check(released > 0, "a hard hit releases pieces (%d)" % released)
	check(wall.is_broken() and damaged_count[0] == 1 and broke_count[0] == released, "signals fire (damaged %d, broke %d)" % [damaged_count[0], broke_count[0]])
	check(wall.get_standing_piece_count() + released == wall.fracture_data.get_piece_count(), "standing + released = all pieces")
	# Everything that is still standing is held: connected to an anchored piece over live bonds.
	check(held_ok(wall), "all standing pieces are connected to the ground")
	check(wall.get_standing_piece_count() > wall.fracture_data.get_piece_count() / 2, "most of the wall still stands (%d of %d)" % [wall.get_standing_piece_count(), wall.fracture_data.get_piece_count()])
	await settle(40)
	var manager := DestructionManager.instance
	check(manager != null, "the first break creates the DestructionManager")
	# (Pieces that fall on the wall's own foot can knock out more, so there may be more than released.)
	check(manager.get_loose_piece_count() >= 1, "the loose pieces are registered (%d, %d released by the hit)" % [manager.get_loose_piece_count(), released])
	var debris_bodies := 0
	for child in holder.get_children():
		if child is RigidBody3D and child != wall and child.name.begins_with("Debris"):
			debris_bodies += 1
	check(debris_bodies > 0 and debris_bodies <= released, "loose pieces became rigid bodies (%d)" % debris_bodies)
	# The released pieces fell, did not stay in the wall's place.
	var fell := 0
	for record in manager.records:
		if is_instance_valid(record.body) and record.body.global_position.y < 3.0:
			fell += 1
	check(fell == manager.get_body_count(), "debris bodies keep moving down from the hit")
	# Hitting again at the foot does nothing more than hitting the same spot (bonds were weakened).
	var before := wall.get_standing_piece_count()
	wall.damage(Vector3(0, 0.1, 0), 5.0, 0.5)
	check(wall.get_standing_piece_count() >= before - 2, "a weak hit at the foot does not bring the wall down")
	wall.queue_free()
	for record in manager.records:
		if is_instance_valid(record.body):
			record.body.queue_free()
	manager.records.clear()
	await settle(3)


## True when every piece that stands on the body is connected to an anchored piece over live bonds.
func held_ok(wall: Destructible3D) -> bool:
	var data := wall.fracture_data
	var seen := PackedByteArray()
	seen.resize(data.get_piece_count())
	var stack: Array[int] = []
	for i in data.get_piece_count():
		if wall._alive[i] == 1 and wall._anchored[i] == 1:
			seen[i] = 1
			stack.append(i)
	while not stack.is_empty():
		var piece: int = stack.pop_back()
		for b in wall._bond_lists[piece]:
			if wall._bond_alive[b] == 0:
				continue
			var other: int = data.bond_b[b] if data.bond_a[b] == piece else data.bond_a[b]
			if wall._alive[other] == 1 and seen[other] == 0:
				seen[other] = 1
				stack.append(other)
	for i in data.get_piece_count():
		if wall._alive[i] == 1 and seen[i] == 0:
			return false
	return true


func clear_debris(manager: DestructionManager) -> void:
	for record in manager.records:
		if is_instance_valid(record.body):
			record.body.queue_free()
	manager.records.clear()


func test_limits() -> void:
	var manager := DestructionManager.instance
	clear_debris(manager)
	# A wall that falls apart completely: with no anchor every piece but the biggest comes off.
	var wall := make_wall(60, Destructible3D.Anchor.NONE)
	wall.position = Vector3(20, 3, 0)
	wall.gravity_scale = 0.0
	await settle(3)
	var released := wall.shatter_at(Vector3(20, 3, 0), 10.0)
	check(released >= wall.fracture_data.get_piece_count() - 2, "shattering with no anchor frees nearly all pieces (%d of %d)" % [released, wall.fracture_data.get_piece_count()])
	check(wall.get_standing_piece_count() >= 1, "one piece stays on the body")
	await settle(30)
	check(manager.get_loose_piece_count() > 20, "many loose pieces exist (%d)" % manager.get_loose_piece_count())
	# The limit: keep 20, the rest fades.
	ProjectSettings.set_setting(DestructionSettings.SETTING_MAX_PIECES, 20)
	manager.enforce_limits()
	check(manager.get_loose_piece_count() <= 20, "the limit holds: at most 20 loose pieces (%d)" % manager.get_loose_piece_count())
	for i in 4:
		manager.update(0.25)
	await settle(2)
	check(manager.get_body_count() <= 20, "faded pieces are gone (%d bodies)" % manager.get_body_count())
	ProjectSettings.set_setting(DestructionSettings.SETTING_MAX_PIECES, 0)
	# The lifetime: everything fades out after the lifetime of the quality level.
	DestructionSettings.set_quality(DestructionSettings.Quality.LOW)
	manager.update(DestructionSettings.get_lifetime() + 1.0)
	for i in 4:
		manager.update(0.25)
	await settle(2)
	check(manager.get_body_count() == 0, "after the lifetime no loose body is left (%d)" % manager.get_body_count())
	wall.queue_free()
	await settle(2)
	DestructionSettings.set_quality(DestructionSettings.Quality.HIGH)


func test_dust() -> void:
	var manager := DestructionManager.instance
	clear_debris(manager)
	var results := {}
	for quality in [DestructionSettings.Quality.LOW, DestructionSettings.Quality.ULTRA]:
		DestructionSettings.set_quality(quality)
		var wall := make_wall(80, Destructible3D.Anchor.NONE)
		wall.position = Vector3(40, 3, 0)
		wall.gravity_scale = 0.0
		wall.small_fraction = 0.8
		var dust := [0]
		wall.piece_dust.connect(func(_p: Vector3, _s: float) -> void: dust[0] += 1)
		await settle(3)
		wall.shatter_at(Vector3(40, 3, 0), 10.0)
		await settle(40)
		results[quality] = [dust[0], manager.get_loose_piece_count()]
		wall.queue_free()
		clear_debris(manager)
		await settle(3)
	print("dust at LOW: %d (loose %d), at ULTRA: %d (loose %d)" % [results[0][0], results[0][1], results[3][0], results[3][1]])
	check(results[0][0] > 0, "on the low quality level small pieces turn to dust")
	check(results[3][0] == 0, "on the ultra level no piece turns to dust")
	check(results[0][1] < results[3][1], "the low level makes fewer loose pieces")
	DestructionSettings.set_quality(DestructionSettings.Quality.HIGH)


func test_contact() -> void:
	var manager := DestructionManager.instance
	clear_debris(manager)
	var wall := make_wall(40, Destructible3D.Anchor.BOTTOM)
	wall.position = Vector3(60, 1.5, 0)
	var hits := [0]
	var strongest := [0.0]
	wall.damaged.connect(func(_p: Vector3, impulse: float) -> void:
		hits[0] += 1
		strongest[0] = maxf(strongest[0], impulse))
	await settle(5)
	# A heavy ball flies into the wall at 12 m/s.
	var ball := RigidBody3D.new()
	var shape := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = 0.4
	shape.shape = sphere
	ball.add_child(shape)
	ball.mass = 60.0
	ball.gravity_scale = 0.0
	ball.position = Vector3(60, 2.5, 5)
	holder.add_child(ball)
	ball.linear_velocity = Vector3(0, 0, -12)
	await settle(60)
	print("contact test: damaged %d times, strongest impulse %.1f, standing %d of %d" % [hits[0], strongest[0], wall.get_standing_piece_count(), wall.fracture_data.get_piece_count()])
	check(hits[0] > 0, "a ball that hits the wall damages it by contact")
	check(wall.is_broken() and wall.get_standing_piece_count() < wall.fracture_data.get_piece_count(), "the ball knocked pieces out of the wall")
	ball.queue_free()
	wall.queue_free()
	clear_debris(manager)
	await settle(2)
