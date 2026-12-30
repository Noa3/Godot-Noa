extends SceneTree
## Checks of the Decal Kit without a window:
##   godot --headless --path misc/noa/packages/decal_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

var failures := 0
var _root3d: Node3D


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func near(a: float, b: float, tolerance: float = 1e-3) -> bool:
	return absf(a - b) <= tolerance


func _initialize() -> void:
	await process_frame
	_root3d = Node3D.new()
	root.add_child(_root3d)
	var camera := Camera3D.new()
	camera.current = true
	_root3d.add_child(camera)
	await process_frame
	test_library()
	test_surface()
	test_textures()
	test_mesh_builder()
	await test_manager()
	await test_skeleton()
	await test_origin_shift()
	await test_trail()
	await test_puddles()
	test_ribbon_builder()
	test_ribbon_strand()
	await test_ribbon_node()
	await test_ribbon_noisy()
	await test_path_strip()
	test_examples()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


# A style with one tiny texture, so that tests do not wait for the example textures.
func simple_style(width: float = 0.3, mode: int = DecalStyle.Mode.PROJECTED) -> DecalStyle:
	var image := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	image.fill(Color(0.5, 0.2, 0.2, 1.0))
	var style := DecalStyle.new()
	style.variants.append(DecalVariant.from_textures(ImageTexture.create_from_image(image)))
	style.size_min = width
	style.size_max = width
	style.mode = mode
	return style


func new_manager(library: DecalLibrary = null) -> DecalManager:
	DecalManager._instance = null
	var manager := DecalManager.new()
	manager.library = library
	manager.follow_surface_weather = false
	_root3d.add_child(manager)
	return manager


func new_ground(size: float = 40.0) -> StaticBody3D:
	var body := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(size, 1.0, size)
	shape.shape = box
	shape.position = Vector3(0, -0.5, 0)
	body.add_child(shape)
	var mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(size, size)
	mesh.mesh = plane
	body.add_child(mesh)
	_root3d.add_child(body)
	return body


func test_library() -> void:
	var lib := DecalLibrary.new()
	var generic := simple_style()
	var wood := simple_style()
	var wet := simple_style()
	var wet_wood := simple_style()
	lib.add(&"bullet", generic)
	lib.add(&"bullet", wood, &"wood")
	lib.add(&"bullet", wet, &"", DecalEntry.Weather.WET)
	lib.add(&"bullet", wet_wood, &"wood", DecalEntry.Weather.WET)
	check(lib.find_style(&"bullet") == generic, "library: generic")
	check(lib.find_style(&"bullet", &"wood") == wood, "library: surface")
	check(lib.find_style(&"bullet", &"metal") == generic, "library: unknown surface falls back")
	check(lib.find_style(&"bullet", &"metal", DecalEntry.Weather.WET) == wet, "library: weather")
	check(lib.find_style(&"bullet", &"wood", DecalEntry.Weather.WET) == wet_wood, "library: surface and weather")
	check(lib.find_style(&"bullet", &"wood", DecalEntry.Weather.SNOW) == wood, "library: other weather does not match")
	check(lib.find_style(&"blood") == null, "library: unknown kind")
	check(lib.surface_for_material("Wood_Planks_01") == &"wood", "library: material hint")
	check(lib.surface_for_material("Lava") == &"", "library: no hint")
	var style := simple_style()
	check(style.is_usable(), "style usable")
	var many := DecalStyle.new()
	check(not many.is_usable(), "empty style not usable")
	var counts := {0: 0, 1: 0}
	var two := simple_style()
	two.variants.append(DecalVariant.from_textures(ImageTexture.create_from_image(Image.create(4, 4, false, Image.FORMAT_RGBA8))))
	two.variants[1].weight = 3.0
	for i in range(400):
		var pick := two.pick_variant(float(i) / 400.0)
		counts[0 if pick == two.variants[0] else 1] += 1
	check(counts[1] > counts[0] * 2, "variant weights")
	check(two.variant_at(1) == two.variants[1] and two.variant_at(2) == two.variants[0], "variant_at wraps")


func test_surface() -> void:
	var lib := DecalLibrary.new()
	var body := StaticBody3D.new()
	_root3d.add_child(body)
	check(DecalSurface.of(body, lib) == &"", "surface: none")
	body.set_meta("decal_surface", &"metal")
	check(DecalSurface.of(body) == &"metal", "surface: meta")
	var child := Node3D.new()
	body.add_child(child)
	check(DecalSurface.of(child) == &"metal", "surface: parent's tag")
	var other := Node3D.new()
	other.add_to_group("surface_wood")
	_root3d.add_child(other)
	check(DecalSurface.of(other) == &"wood", "surface: group")
	var mesh_body := StaticBody3D.new()
	var mesh := MeshInstance3D.new()
	mesh.mesh = BoxMesh.new()
	var material := StandardMaterial3D.new()
	material.resource_name = "Brick_Wall"
	mesh.material_override = material
	mesh_body.add_child(mesh)
	_root3d.add_child(mesh_body)
	check(DecalSurface.of(mesh_body, lib) == &"stone", "surface: material hint")
	for node in [body, other, mesh_body]:
		node.queue_free()


func test_textures() -> void:
	var a := DecalTextures.bullet_hole(1, 64)
	var b := DecalTextures.bullet_hole(2, 64)
	var a2 := DecalTextures.bullet_hole(1, 64)
	check(a.albedo.get_width() == 64 and a.normal.get_height() == 64 and a.orm.get_width() == 64, "textures: size")
	var ia := a.albedo.get_image()
	check(ia.get_pixel(32, 32).a > 0.5, "textures: bullet hole covers its center")
	check(ia.get_pixel(1, 1).a < 0.05, "textures: bullet hole leaves the corner free")
	check(ia.get_data() == a2.albedo.get_image().get_data(), "textures: same seed, same picture")
	check(ia.get_data() != b.albedo.get_image().get_data(), "textures: other seed, other picture")
	var left := DecalTextures.footprint(true, &"dry", 64).albedo.get_image()
	var right := DecalTextures.footprint(false, &"dry", 64).albedo.get_image()
	var mirrored := true
	for y in range(0, 64, 7):
		for x in range(0, 64, 5):
			if not near(left.get_pixel(x, y).a, right.get_pixel(63 - x, y).a, 0.03):
				mirrored = false
	check(mirrored, "textures: left footprint mirrors the right one")
	for variant in [DecalTextures.blood_splat(1, 64), DecalTextures.scorch(1, 64), DecalTextures.tyre_track(64), DecalTextures.puddle(1, 64), DecalTextures.crack(1, 64), DecalTextures.dirt(1, 64)]:
		var covered := 0.0
		var image: Image = variant.albedo.get_image()
		for y in range(0, 64, 4):
			for x in range(0, 64, 4):
				covered += image.get_pixel(x, y).a
		check(covered > 3.0, "textures: something is drawn")
	# The tyre track pattern repeats eight times along its length, so pieces line up.
	var tyre := DecalTextures.tyre_track(64).albedo.get_image()
	var periodic := true
	for x in range(0, 64, 3):
		for y in range(0, 40, 7):
			if absf(tyre.get_pixel(x, y).a - tyre.get_pixel(x, y + 8).a) > 0.15:
				periodic = false
	check(periodic, "textures: tyre track pattern repeats along its length")


func area_of(mesh: ArrayMesh) -> float:
	var arrays := mesh.surface_get_arrays(0)
	var v: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var idx: PackedInt32Array = arrays[Mesh.ARRAY_INDEX]
	var area := 0.0
	for t in range(idx.size() / 3):
		area += (v[idx[t * 3 + 1]] - v[idx[t * 3]]).cross(v[idx[t * 3 + 2]] - v[idx[t * 3]]).length() * 0.5
	return area


func test_mesh_builder() -> void:
	DecalMeshBuilder.clear_cache()
	var plane := MeshInstance3D.new()
	var plane_mesh := PlaneMesh.new()
	plane_mesh.size = Vector2(10, 10)
	plane_mesh.subdivide_width = 7
	plane_mesh.subdivide_depth = 7
	plane.mesh = plane_mesh
	_root3d.add_child(plane)
	var xf := Transform3D(Basis.IDENTITY, Vector3(0, 0, 0))
	var mesh := DecalMeshBuilder.build([plane], xf, Vector3(2, 1, 2), {"offset": 0.0, "upper_fade": 0.0, "lower_fade": 0.0})
	check(mesh != null, "builder: plane hit")
	if mesh != null:
		check(near(area_of(mesh), 4.0, 0.01), "builder: area of a 2x2 box on a plane (%s)" % area_of(mesh))
		var arrays := mesh.surface_get_arrays(0)
		var inside := true
		for v in (arrays[Mesh.ARRAY_VERTEX] as PackedVector3Array):
			if absf(v.x) > 1.0001 or absf(v.z) > 1.0001 or absf(v.y) > 0.0001:
				inside = false
		check(inside, "builder: all vertices lie inside the box")
		var uvs: PackedVector2Array = arrays[Mesh.ARRAY_TEX_UV]
		var uv_ok := true
		for uv in uvs:
			if uv.x < -0.001 or uv.x > 1.001 or uv.y < -0.001 or uv.y > 1.001:
				uv_ok = false
		check(uv_ok, "builder: UVs run from 0 to 1")
		check(near(uvs[0].x, (arrays[Mesh.ARRAY_VERTEX] as PackedVector3Array)[0].x / 2.0 + 0.5, 1e-4), "builder: UV follows x like the engine's Decal")
	# Rotated box, same area.
	var turned := Transform3D(Basis(Vector3.UP, 0.6), Vector3(1.3, 0, -0.7))
	var m2 := DecalMeshBuilder.build([plane], turned, Vector3(2, 1, 2), {"offset": 0.0})
	check(m2 != null and near(area_of(m2), 4.0, 0.01), "builder: turned box, same area")
	# Half off the plane.
	var edge := Transform3D(Basis.IDENTITY, Vector3(5, 0, 0))
	var m3 := DecalMeshBuilder.build([plane], edge, Vector3(2, 1, 2), {"offset": 0.0})
	check(m3 != null and near(area_of(m3), 2.0, 0.01), "builder: box on the edge of the plane covers half")
	# Away from the plane, or too high above: nothing.
	check(DecalMeshBuilder.build([plane], Transform3D(Basis.IDENTITY, Vector3(0, 3, 0)), Vector3(2, 1, 2)) == null, "builder: nothing out of reach")
	# A wall (steeper than max angle) gets nothing from a decal that looks down.
	var wall := MeshInstance3D.new()
	wall.mesh = plane_mesh
	wall.rotation = Vector3(PI / 2.0, 0, 0)
	_root3d.add_child(wall)
	var against_wall := DecalMeshBuilder.build([wall], Transform3D(Basis.IDENTITY, Vector3(0, 0, 0)), Vector3(2, 1, 2), {"max_angle": 60.0})
	check(against_wall == null, "builder: steep surface is skipped")
	wall.queue_free()
	# Sphere: grid and brute force agree.
	var ball := MeshInstance3D.new()
	var sphere := SphereMesh.new()
	sphere.radius = 2.0
	sphere.height = 4.0
	sphere.radial_segments = 96
	sphere.rings = 48
	ball.mesh = sphere
	_root3d.add_child(ball)
	var top := Transform3D(Basis.IDENTITY, Vector3(0.3, 2.0, 0.1))
	DecalMeshBuilder.use_grid = true
	var with_grid := DecalMeshBuilder.build([ball], top, Vector3(1.2, 1.0, 1.2), {"offset": 0.0})
	DecalMeshBuilder.use_grid = false
	var brute := DecalMeshBuilder.build([ball], top, Vector3(1.2, 1.0, 1.2), {"offset": 0.0})
	DecalMeshBuilder.use_grid = true
	check(with_grid != null and brute != null, "builder: sphere hit")
	if with_grid != null and brute != null:
		check(near(area_of(with_grid), area_of(brute), 1e-4), "builder: grid and brute force agree (%s vs %s)" % [area_of(with_grid), area_of(brute)])
		var a: PackedVector3Array = with_grid.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
		var on_sphere := true
		for v in a:
			if absf(v.length() - 2.0) > 0.03:
				on_sphere = false
		# Vertices are in the box space here: add the box origin back.
		var world_ok := true
		for v in a:
			if absf((v + top.origin).length() - 2.0) > 0.03:
				world_ok = false
		check(world_ok, "builder: vertices lie on the sphere's surface")
		check(near(area_of(with_grid), 1.44, 0.15), "builder: area of a 1.2 m box on a sphere (%s)" % area_of(with_grid))
	check(not DecalMeshBuilder.prepare(sphere, 100), "builder: prepare refuses meshes over the limit")
	DecalMeshBuilder.clear_cache()
	check(DecalMeshBuilder.prepare(sphere, 100000), "builder: prepare caches a mesh")
	# Vertex alpha fades at the box's upper and lower side.
	var faded := DecalMeshBuilder.build([plane], Transform3D(Basis.IDENTITY, Vector3(0, 0.0, 0)), Vector3(2, 1, 2), {"offset": 0.0, "upper_fade": 0.3, "lower_fade": 0.3})
	var colors: PackedColorArray = faded.surface_get_arrays(0)[Mesh.ARRAY_COLOR]
	check(colors[0].a > 0.99, "builder: full alpha in the middle of the box")
	var shifted := DecalMeshBuilder.build([plane], Transform3D(Basis.IDENTITY, Vector3(0, 0.45, 0)), Vector3(2, 1, 2), {"offset": 0.0, "upper_fade": 0.3, "lower_fade": 0.3})
	check(shifted != null and (shifted.surface_get_arrays(0)[Mesh.ARRAY_COLOR] as PackedColorArray)[0].a < 0.6, "builder: alpha fades near the lower side")
	ball.queue_free()
	plane.queue_free()


func test_manager() -> void:
	var lib := DecalLibrary.new()
	var style := simple_style()
	lib.add(&"bullet", style)
	var manager := new_manager(lib)
	await process_frame
	var node := manager.spawn(&"bullet", Vector3(1, 0, 1), Vector3.UP)
	check(node is Decal, "manager: spawns a Decal")
	check(manager.count == 1 and manager.count_of(&"bullet") == 1, "manager: counts")
	check(near((node as Decal).size.x, 0.3), "manager: width from the style")
	check(node.global_position.is_equal_approx(Vector3(1, 0, 1)), "manager: position")
	var up_axis := node.global_transform.basis.y
	check(up_axis.is_equal_approx(Vector3.UP), "manager: decal's y is the normal")
	check(manager.spawn(&"nothing", Vector3.ZERO, Vector3.UP) == null, "manager: unknown kind gives nothing")
	# Orientation: the top of the texture points along the given direction.
	var oriented := manager.spawn(&"bullet", Vector3(5, 0, 0), Vector3.UP, {"forward": Vector3(1, 0, 0)})
	check(oriented.global_transform.basis.z.is_equal_approx(Vector3(-1, 0, 0)), "manager: forward option")
	var sloped := manager.spawn(&"bullet", Vector3(7, 0, 0), Vector3(1, 1, 0))
	check(sloped.global_transform.basis.y.is_equal_approx(Vector3(1, 1, 0).normalized()), "manager: sloped surface")
	check(near(sloped.global_transform.basis.x.length(), 1.0) and near(sloped.global_transform.basis.determinant(), 1.0), "manager: transform is a rotation")
	# Clearing and the pool.
	manager.clear()
	check(manager.count == 0, "manager: clear")
	var reused := manager.spawn(&"bullet", Vector3(2, 0, 2), Vector3.UP)
	check(manager.count == 1, "manager: spawn after clear")
	# The pool hands out a node that was used before.
	manager.clear()
	var ids := {}
	for i in range(20):
		ids[manager.spawn(&"bullet", Vector3(i * 3, 0, 0), Vector3.UP).get_instance_id()] = true
	manager.clear()
	var reused_count := 0
	for i in range(20):
		if ids.has(manager.spawn(&"bullet", Vector3(i * 3, 0, 0), Vector3.UP).get_instance_id()):
			reused_count += 1
	check(reused_count == 20, "manager: decals come from the pool (%d of 20 reused)" % reused_count)
	manager.clear()
	# Budget: the oldest go first.
	manager.max_decals = 5
	for i in range(8):
		manager.spawn(&"bullet", Vector3(i * 3, 0, 0), Vector3.UP)
	check(manager.count == 5, "manager: budget keeps %d decals" % manager.count)
	var xs := []
	for n in manager.get_decals():
		xs.append(roundi(n.global_position.x))
	check(xs == [9, 12, 15, 18, 21], "manager: oldest decals make room %s" % str(xs))
	manager.clear()
	# Priority: important decals stay, and a weak newcomer is refused when only stronger ones are left.
	manager.max_decals = 2
	var strong := simple_style()
	strong.priority = 10.0
	lib.add(&"mark", strong)
	manager.spawn(&"mark", Vector3(0, 0, 0), Vector3.UP)
	manager.spawn(&"mark", Vector3(3, 0, 0), Vector3.UP)
	check(manager.spawn(&"bullet", Vector3(6, 0, 0), Vector3.UP) == null, "manager: low priority does not push out high priority")
	check(manager.count_of(&"mark") == 2, "manager: marks stay")
	manager.max_decals = 256
	manager.clear()
	# Overlap: at most max_overlap on one spot.
	manager.max_overlap = 3
	for i in range(8):
		manager.spawn(&"bullet", Vector3(0.02 * i, 0, 0), Vector3.UP)
	check(manager.count == 3, "manager: overlap limit keeps %d" % manager.count)
	manager.max_overlap = 6
	manager.clear()
	# Lifetime and fading.
	var short := simple_style()
	short.lifetime = 2.0
	short.fade_out = 1.0
	lib.add(&"short", short)
	var removed := []
	manager.decal_removed.connect(func(n: Node3D) -> void: removed.append(n))
	var fading := manager.spawn(&"short", Vector3(0, 0, 0), Vector3.UP) as Decal
	manager.tick(0.5)
	check(near(fading.modulate.a, 1.0), "manager: full before the fade")
	manager.tick(1.0)
	check(near(fading.modulate.a, 0.5, 0.02), "manager: half way through the fade (%s)" % fading.modulate.a)
	manager.tick(0.75)
	check(manager.count == 0 and removed.size() == 1, "manager: removed after its lifetime")
	check(not fading.is_inside_tree(), "manager: removed node leaves the tree")
	# Fade in.
	var soft := simple_style()
	soft.fade_in = 2.0
	lib.add(&"soft", soft)
	var coming := manager.spawn(&"soft", Vector3(0, 0, 0), Vector3.UP) as Decal
	manager.tick(0.0)
	manager.tick(1.0)
	check(near(coming.modulate.a, 0.5, 0.02), "manager: fade in")
	manager.clear()
	# Weather: wet ground picks wet styles and darkens decals, snow hides them.
	var dry := simple_style()
	var wet := simple_style()
	dry.wet_darkening = 1.0
	dry.hidden_by_snow = true
	lib.add(&"step", dry, &"", DecalEntry.Weather.DRY)
	lib.add(&"step", wet, &"", DecalEntry.Weather.WET)
	var dry_decal := manager.spawn(&"step", Vector3(0, 0, 0), Vector3.UP) as Decal
	check(dry_decal.modulate.r > 0.99, "weather: dry decal is not darkened")
	manager.wetness = 1.0
	manager.tick(0.0)
	check(near(dry_decal.modulate.r, 0.5, 0.01), "weather: wet ground darkens (%s)" % dry_decal.modulate.r)
	var wet_decal := manager.spawn(&"step", Vector3(3, 0, 0), Vector3.UP) as Decal
	check(near(wet_decal.modulate.r, 1.0, 0.01), "weather: the wet style is picked on wet ground and does not darken")
	manager.wetness = 0.0
	manager.snow = 1.0
	manager.tick(0.0)
	check(dry_decal.modulate.a < 0.01, "weather: snow covers the decal")
	manager.snow = 0.0
	manager.clear()
	# Techniques: mesh decal on a ground, auto switch when the budget in view is used.
	var ground := new_ground()
	await process_frame
	var mesh_style := simple_style(0.5, DecalStyle.Mode.MESH)
	lib.add(&"cut", mesh_style)
	var cut := manager.spawn(&"cut", Vector3(0, 0, 0), Vector3.UP, {"collider": ground})
	check(cut is MeshInstance3D, "manager: mesh decal")
	check(manager.visible_projected_count() == 0, "manager: a mesh decal costs no projected slot")
	var no_target := manager.spawn(&"cut", Vector3(0, 0, 0), Vector3.UP)
	check(no_target is Decal, "manager: mesh decal without a surface to cut falls back to a projected one")
	manager.clear()
	manager.max_visible_projected = 4
	var auto_style := simple_style(0.3, DecalStyle.Mode.AUTO)
	lib.add(&"auto", auto_style)
	var kinds := []
	for i in range(8):
		var spawned_node := manager.spawn(&"auto", Vector3(i * 2, 0, 0), Vector3.UP, {"collider": ground})
		kinds.append("M" if spawned_node is MeshInstance3D else "P")
	check(kinds.slice(0, 3) == ["P", "P", "P"] and kinds[7] == "M", "manager: AUTO switches to mesh decals when the budget is used %s" % str(kinds))
	# A fading mesh decal fades through a material of its own and leaves the shared one alone.
	manager.clear()
	var fading_mesh := simple_style(0.5, DecalStyle.Mode.MESH)
	fading_mesh.lifetime = 4.0
	fading_mesh.fade_out = 2.0
	lib.add(&"fading_cut", fading_mesh)
	var cut_a := manager.spawn(&"fading_cut", Vector3(0, 0, 0), Vector3.UP, {"collider": ground}) as MeshInstance3D
	var cut_b := manager.spawn(&"fading_cut", Vector3(3, 0, 0), Vector3.UP, {"collider": ground}) as MeshInstance3D
	check(cut_a.material_override == cut_b.material_override, "manager: mesh decals share one material")
	manager.tick(3.0)
	check((cut_a.material_override as StandardMaterial3D).albedo_color.a < 0.6 and (cut_a.material_override as StandardMaterial3D).albedo_color.a > 0.4, "manager: mesh decal fades through its colour (%s)" % (cut_a.material_override as StandardMaterial3D).albedo_color.a)
	manager.clear()
	# Mobile and Compatibility: at most per_mesh_limit projected decals on one thing, the rest are mesh decals.
	manager.max_visible_projected = 1000
	manager.per_mesh_limit = 3
	kinds.clear()
	for i in range(6):
		var spawned_node := manager.spawn(&"auto", Vector3(i * 2, 0, 0), Vector3.UP, {"collider": ground})
		kinds.append("M" if spawned_node is MeshInstance3D else "P")
	if RenderingServer.get_current_rendering_method() != "forward_plus":
		check(kinds == ["P", "P", "P", "M", "M", "M"], "manager: per-mesh limit switches to mesh decals %s" % str(kinds))
	manager.per_mesh_limit = 6
	manager.clear()
	# Budget by distance and count.
	manager.max_visible_projected = 3
	manager.max_distance = 50.0
	var camera: Camera3D = root.get_viewport().get_camera_3d()
	camera.global_position = Vector3(0, 2, 10)
	camera.look_at(Vector3(0, 0, 0))
	for i in range(6):
		manager.spawn(&"bullet", Vector3(i - 3, 0, 0), Vector3.UP)
	manager.spawn(&"bullet", Vector3(0, 0, -200), Vector3.UP)
	manager.tick(0.2)
	check(manager.visible_projected_count() == 3, "manager: at most 3 projected decals visible (%d)" % manager.visible_projected_count())
	var far_hidden := true
	for n in manager.get_decals():
		if n.global_position.z < -100 and n.visible:
			far_hidden = false
	check(far_hidden, "manager: far decals are hidden")
	# The nearest ones are the visible ones.
	var visible_distance := 0.0
	var hidden_distance := INF
	for n in manager.get_decals():
		var dist := n.global_position.distance_to(camera.global_position)
		if n.global_position.z < -100:
			continue
		if n.visible:
			visible_distance = maxf(visible_distance, dist)
		else:
			hidden_distance = minf(hidden_distance, dist)
	check(visible_distance <= hidden_distance, "manager: the nearest decals stay visible")
	manager.max_visible_projected = -1
	manager.clear()
	# Attached to what moves.
	var body := RigidBody3D.new()
	body.freeze = true
	_root3d.add_child(body)
	var attached := manager.spawn(&"bullet", Vector3(0, 5, 0), Vector3.UP, {"collider": body})
	check(attached.get_parent() == body, "manager: decals on a moving body belong to it")
	body.position = Vector3(10, 0, 0)
	check(attached.global_position.is_equal_approx(Vector3(10, 5, 0)), "manager: the decal moves with its body")
	body.queue_free()
	await process_frame
	manager.tick(0.0)
	check(manager.count == 0, "manager: decals of a freed body are dropped")
	# Pooled decals come back clean.
	manager.clear()
	var again := manager.spawn(&"bullet", Vector3(0, 0, 0), Vector3.UP) as Decal
	check(again.visible and near(again.modulate.a, 1.0), "manager: pooled decals come back visible and clear")
	manager.clear()
	# Smear: one decal stretched between two points.
	var smear := manager.spawn_line(&"bullet", Vector3(0, 0, 0), Vector3(4, 0, 0), Vector3.UP, {"size": 0.4})
	check(smear != null and near((smear as Decal).size.z, 4.0 * 1.05, 0.05), "manager: smear is as long as the path")
	check(smear.global_position.is_equal_approx(Vector3(2, 0, 0)), "manager: smear lies in the middle")
	manager.clear()
	ground.queue_free()
	manager.queue_free()
	await process_frame


func test_skeleton() -> void:
	var lib := DecalLibrary.new()
	lib.add(&"blood", simple_style())
	var manager := new_manager(lib)
	var holder := Node3D.new()
	_root3d.add_child(holder)
	var skeleton := Skeleton3D.new()
	holder.add_child(skeleton)
	skeleton.add_bone("hip")
	skeleton.add_bone("spine")
	skeleton.set_bone_parent(1, 0)
	skeleton.add_bone("head")
	skeleton.set_bone_parent(2, 1)
	skeleton.set_bone_rest(0, Transform3D(Basis.IDENTITY, Vector3(0, 0, 0)))
	skeleton.set_bone_rest(1, Transform3D(Basis.IDENTITY, Vector3(0, 1, 0)))
	skeleton.set_bone_rest(2, Transform3D(Basis.IDENTITY, Vector3(0, 1, 0)))
	skeleton.reset_bone_poses()
	await process_frame
	check(DecalManager.nearest_bone(skeleton, Vector3(0.1, 0.5, 0)) == 0, "skeleton: nearest bone (hip segment)")
	check(DecalManager.nearest_bone(skeleton, Vector3(0.1, 1.5, 0)) == 1, "skeleton: nearest bone (spine segment)")
	check(DecalManager.nearest_bone(skeleton, Vector3(0.0, 2.4, 0)) == 2, "skeleton: nearest bone (head)")
	var decal := manager.spawn(&"blood", Vector3(0.1, 1.5, 0), Vector3.RIGHT, {"collider": skeleton})
	check(decal != null and decal.get_parent() is BoneAttachment3D, "skeleton: the decal sits on a bone attachment")
	if decal != null and decal.get_parent() is BoneAttachment3D:
		check((decal.get_parent() as BoneAttachment3D).bone_idx == 1, "skeleton: on the spine")
		var second := manager.spawn(&"blood", Vector3(0.1, 1.6, 0.0), Vector3.RIGHT, {"collider": skeleton})
		check(second.get_parent() == decal.get_parent(), "skeleton: one attachment per bone")
		var before := decal.global_position
		check(before.is_equal_approx(Vector3(0.1, 1.5, 0)), "skeleton: placed where it hit")
		skeleton.set_bone_pose_rotation(0, Quaternion(Vector3.FORWARD, deg_to_rad(90.0)))
		skeleton.force_update_all_bone_transforms()
		await process_frame
		await process_frame
		var after := decal.global_position
		check(after.distance_to(before) > 0.5, "skeleton: the decal follows the animation (%s -> %s)" % [before, after])
	manager.clear()
	holder.queue_free()
	manager.queue_free()
	await process_frame


func test_origin_shift() -> void:
	var lib := DecalLibrary.new()
	lib.add(&"bullet", simple_style())
	var manager := new_manager(lib)
	await process_frame
	var camera: Camera3D = root.get_viewport().get_camera_3d()
	camera.global_position = Vector3(0, 2, 5)
	var first := manager.spawn(&"bullet", Vector3(0, 0, 0), Vector3.UP)
	# A floating origin shifts the camera and the world's nodes and tells the manager.
	for child in _root3d.get_children():
		if child is Node3D:
			child.position += Vector3(-1000, 0, 0)
	manager.shift_world(Vector3(-1000, 0, 0))
	manager.tick(0.2)
	check(first.is_inside_tree() and first.visible, "origin shift: the decal is still there and visible")
	check(first.global_position.is_equal_approx(Vector3(-1000, 0, 0)), "origin shift: the decal moved with the world (%s)" % first.global_position)
	var next := manager.spawn(&"bullet", Vector3(-1000, 0, 0.5), Vector3.UP)
	check(next != null and next.global_position.is_equal_approx(Vector3(-1000, 0, 0.5)), "origin shift: new decals use the shifted space")
	for child in _root3d.get_children():
		if child is Node3D:
			child.position -= Vector3(-1000, 0, 0)
	manager.shift_world(Vector3(1000, 0, 0))
	check(first.global_position.is_equal_approx(Vector3(0, 0, 0)), "origin shift: and back")
	# When the manager lies below the world root, the recentring moves the container itself: no double shift.
	var world := Node3D.new()
	_root3d.add_child(world)
	var inner := DecalManager.new()
	inner.library = lib
	inner.follow_surface_weather = false
	world.add_child(inner)
	await process_frame
	var made := inner.spawn(&"bullet", Vector3(3, 0, 0), Vector3.UP)
	world.position += Vector3(-500, 0, 0)
	inner.shift_world(Vector3(-500, 0, 0))
	check(made.global_position.is_equal_approx(Vector3(-497, 0, 0)), "origin shift: no double shift below the world root (%s)" % made.global_position)
	inner.clear()
	inner.queue_free()
	world.queue_free()
	manager.clear()
	manager.queue_free()
	await process_frame


func test_trail() -> void:
	var lib := DecalLibrary.new()
	var steps := simple_style(0.2)
	steps.variants.append(DecalVariant.from_textures(ImageTexture.create_from_image(Image.create(4, 4, false, Image.FORMAT_RGBA8))))
	steps.aspect = 1.5
	lib.add(&"footprint", steps)
	lib.add(&"tyre", simple_style(0.3))
	var manager := new_manager(lib)
	var ground := new_ground(100.0)
	var walker := Node3D.new()
	_root3d.add_child(walker)
	var trail := DecalTrail3D.new()
	trail.spacing = 1.0
	trail.side_offset = 0.2
	walker.add_child(trail)
	await physics_frame
	await physics_frame
	for i in range(30):
		walker.position.x += 0.25
		await physics_frame
	var made := manager.count_of(&"footprint")
	check(made >= 6 and made <= 8, "trail: one footprint per meter (%d for 7.5 m)" % made)
	var sides := []
	for n in manager.get_decals():
		sides.append(signf(n.global_position.z))
	var alternating := sides.size() > 3
	for i in range(1, sides.size()):
		if sides[i] == sides[i - 1]:
			alternating = false
	check(alternating, "trail: left and right foot alternate %s" % str(sides))
	check(near(absf((manager.get_decals()[0]).global_position.z), 0.2, 0.01), "trail: side offset")
	var first := manager.get_decals()[0] as Decal
	check(first.global_transform.basis.z.is_equal_approx(Vector3(-1, 0, 0)), "trail: footprints point the way the walker goes")
	manager.clear()
	# Standing still leaves nothing.
	for i in range(20):
		await physics_frame
	check(manager.count == 0, "trail: no decals while standing")
	# Strip mode with two tracks.
	trail.kind = &"tyre"
	trail.mode = DecalTrail3D.Mode.STRIP
	trail.track_width = 1.5
	trail.spacing = 2.0
	trail.reset()
	for i in range(40):
		walker.position.x += 0.25
		await physics_frame
	var pieces := manager.count_of(&"tyre")
	check(pieces >= 8 and pieces <= 10 and pieces % 2 == 0, "trail: two tracks per piece (%d)" % pieces)
	var piece := manager.get_decals()[0] as Decal
	check(near(piece.size.z, 2.0 * 1.08, 0.01), "trail: a piece is as long as the step plus an overlap")
	var zs := {}
	for n in manager.get_decals():
		zs[snappedf(n.global_position.z, 0.01)] = true
	check(zs.size() == 2 and zs.has(0.75) and zs.has(-0.75), "trail: tracks lie %s" % str(zs.keys()))
	# No ground, no decals.
	trail.active = false
	manager.clear()
	walker.position = Vector3(0, 50, 0)
	trail.active = true
	trail.reset()
	for i in range(20):
		walker.position.x += 0.5
		await physics_frame
	check(manager.count == 0, "trail: nothing in the air")
	manager.clear()
	ground.queue_free()
	walker.queue_free()
	manager.queue_free()
	await process_frame


func test_puddles() -> void:
	var lib := DecalLibrary.new()
	var manager := new_manager(lib)
	var ground := new_ground(60.0)
	await physics_frame
	var puddles := DecalPuddles3D.new()
	puddles.style = simple_style(1.0)
	puddles.puddle_count = 20
	puddles.extents = Vector2(30, 30)
	puddles.follow_weather = false
	_root3d.add_child(puddles)
	await physics_frame
	await physics_frame
	check(puddles.get_puddle_count() == 20, "puddles: all placed on flat ground (%d)" % puddles.get_puddle_count())
	var shown := func() -> int:
		var total := 0
		for child in puddles.get_children():
			if child is Decal and child.visible:
				total += 1
		return total
	check(shown.call() == 0, "puddles: none in dry weather")
	puddles.wetness = 0.6
	var middle: int = shown.call()
	puddles.wetness = 1.0
	var all: int = shown.call()
	check(middle > 0 and middle < 20, "puddles: some of them in light rain (%d)" % middle)
	check(all == 20, "puddles: all of them in heavy rain (%d)" % all)
	var first := puddles.get_child(0) as Decal
	puddles.wetness = 0.0
	check(not first.visible, "puddles: they dry up again")
	# Puddles follow the manager's wetness.
	puddles.follow_weather = true
	manager.wetness = 1.0
	puddles._timer = 1.0
	puddles._process(0.1)
	check(near(puddles.wetness, 1.0), "puddles: follow the wetness of the weather")
	# Placement is repeatable.
	puddles.wetness = 1.0
	var positions := []
	for child in puddles.get_children():
		positions.append(child.global_position)
	puddles.scatter()
	await process_frame
	var same := puddles.get_puddle_count() == positions.size()
	check(same, "puddles: scatter again gives the same number")
	puddles.queue_free()
	ground.queue_free()
	manager.queue_free()
	await process_frame


func test_examples() -> void:
	var start := Time.get_ticks_msec()
	var lib := DecalExamples.library()
	var took := Time.get_ticks_msec() - start
	print("examples library built in %d ms" % took)
	check(lib.find_style(&"bullet", &"wood") != null and lib.find_style(&"bullet", &"wood") != lib.find_style(&"bullet", &"metal"), "examples: bullets by surface")
	check(lib.find_style(&"footprint", &"", DecalEntry.Weather.WET) != lib.find_style(&"footprint", &"", DecalEntry.Weather.DRY), "examples: footprints by weather")
	check(lib.find_style(&"footprint", &"", DecalEntry.Weather.SNOW) != lib.find_style(&"footprint"), "examples: snow footprints")
	var rubber := lib.find_ribbon(&"tyre")
	check(rubber != null and rubber.is_usable(), "examples: tyre ribbon")
	check(lib.find_ribbon(&"tyre", &"dirt") != rubber and lib.find_ribbon(&"tyre", &"dirt").berm > 0.0, "examples: mud has a raised edge")
	check(lib.find_ribbon(&"tyre", &"", DecalEntry.Weather.SNOW) != rubber, "examples: snow tyre ribbon")
	check(lib.find_ribbon(&"tyre", &"dirt", DecalEntry.Weather.SNOW) == lib.find_ribbon(&"tyre", &"", DecalEntry.Weather.SNOW), "examples: snow beats the surface")
	for kind in [&"bullet", &"blood", &"scorch", &"dirt", &"crack", &"footprint", &"tyre", &"puddle"]:
		var style := lib.find_style(kind)
		check(style != null and style.is_usable(), "examples: %s" % kind)
	check(DecalExamples.library() == lib, "examples: built once")


# --- ribbons ----------------------------------------------------------------------------

func plain_ribbon_style() -> RibbonStyle:
	var image := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	image.fill(Color(0.1, 0.1, 0.1, 1.0))
	var style := RibbonStyle.new()
	style.albedo = ImageTexture.create_from_image(image)
	style.width = 0.4
	style.tile_length = 2.0
	style.sample_spacing = 0.25
	style.fade_in_length = 1.0
	style.fade_out_length = 1.0
	style.lifetime = 10.0
	style.fade_out = 2.0
	return style


func test_ribbon_builder() -> void:
	var points := PackedVector3Array([Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(2, 0, 0.5), Vector3(3, 0, 1.5), Vector3(3.5, 0, 3)])
	var smooth := RibbonBuilder.smooth(points, 4)
	check(smooth.size() == (points.size() - 1) * 4 + 1, "ribbon: smoothed point count (%d)" % smooth.size())
	var through := true
	for i in range(points.size()):
		through = through and smooth[i * 4].is_equal_approx(points[i])
	check(through, "ribbon: the smoothed curve runs through every point")
	var chord := 0.0
	var length := 0.0
	for i in range(points.size() - 1):
		chord += points[i].distance_to(points[i + 1])
	for i in range(smooth.size() - 1):
		length += smooth[i].distance_to(smooth[i + 1])
	check(length >= chord - 1e-4 and length < chord * 1.1, "ribbon: smoothing keeps the length (%f vs %f)" % [length, chord])
	# Points on a circle of radius 5 have curvature 0.2.
	var circle := []
	for k in range(3):
		var a := k * 0.2
		circle.append(Vector3(cos(a), 0, sin(a)) * 5.0)
	check(near(RibbonBuilder.curvature(circle[0], circle[1], circle[2]), 0.2, 0.005), "ribbon: curvature of a circle")
	check(near(RibbonBuilder.curvature(Vector3.ZERO, Vector3(1, 0, 0), Vector3(2, 0, 0)), 0.0), "ribbon: a straight line does not turn")
	check(near(RibbonBuilder.limit_width(1.0, 4.0), 0.2125), "ribbon: the half width is limited at a tight bend")
	check(near(RibbonBuilder.limit_width(0.2, 0.5), 0.2), "ribbon: wide curves do not narrow it")


func flat_ground(height: float = 0.0) -> Callable:
	return func(point: Vector3) -> Dictionary:
		return {"position": Vector3(point.x, height, point.z), "normal": Vector3.UP}


func test_ribbon_strand() -> void:
	var style := plain_ribbon_style()
	var holder := Node3D.new()
	_root3d.add_child(holder)
	var strand := RibbonStrand.new(style, holder, flat_ground(0.0))
	# A quarter circle of radius 6, in 0.25 m steps.
	var radius := 6.0
	var count := int(radius * PI * 0.5 / 0.25)
	for i in range(count + 1):
		var a := float(i) / count * PI * 0.5
		strand.add_point(Vector3(sin(a) * radius, 0.0, -cos(a) * radius + radius), 0.4, 1.0)
		strand.set_tip(Vector3(sin(a) * radius, 0.0, -cos(a) * radius + radius), 0.4, 1.0, 0.0, 0.0)
	check(strand.sections.size() >= 2, "strand: the long path is cut into sections (%d)" % strand.sections.size())
	check(strand.get_section_count() > strand.sections.size(), "strand: and has a head that grows")
	strand.finish(1.0)
	check(strand.finished and strand.get_section_count() == strand.sections.size(), "strand: finished, no head left")
	# Neighboring sections share their edge row exactly.
	var shared := true
	var stride := style.cross_segments + 1
	for i in range(strand.sections.size() - 1):
		var a: RibbonBuilder.Data = strand.sections[i].data
		var b: RibbonBuilder.Data = strand.sections[i + 1].data
		for j in range(stride):
			shared = shared and (a.vertices[(a.rows - 1) * stride + j] + a.origin).is_equal_approx(b.vertices[j] + b.origin)
		shared = shared and near(a.dists[a.rows - 1], b.dists[0], 1e-5)
	check(shared, "strand: sections share their edge row (no gap, no overlap)")
	# V grows steadily and equals the distance over the tile length: the texture does not jump.
	var steady := true
	var last_v := -1.0
	var max_step := 0.0
	var total_rows := 0
	var all_finite := true
	for section in strand.sections:
		var data: RibbonBuilder.Data = section.data
		total_rows += data.rows
		for r in range(data.rows):
			var v := data.uvs[r * stride].y
			steady = steady and near(v, data.dists[r] / style.tile_length, 1e-4) and v >= last_v - 1e-5
			if last_v >= 0.0:
				max_step = maxf(max_step, v - last_v)
			last_v = v
			for j in range(stride):
				var p := data.vertices[r * stride + j]
				all_finite = all_finite and is_finite(p.x) and is_finite(p.y) and is_finite(p.z)
	check(steady, "strand: V follows the travelled length")
	check(max_step < 0.1 * 1.0 / style.tile_length * 2.0 + 0.05, "strand: no jump of V (largest step %f)" % max_step)
	check(all_finite, "strand: all vertices are finite")
	check(total_rows > count, "strand: smoothing adds rows (%d for %d points)" % [total_rows, count + 1])
	# The strip is as wide as asked: the distance of the edges from the center line of the middle rows.
	var first: RibbonBuilder.Data = strand.sections[0].data
	var mid := first.rows / 2
	var width := first.vertices[mid * stride].distance_to(first.vertices[mid * stride + stride - 1])
	check(near(width, 0.4, 0.02), "strand: width of the track (%f)" % width)
	# Fade in at the start, fade out at the end.
	check(first.colors[0].a < 0.01, "strand: starts transparent")
	var last_section: RibbonStrand.Section = strand.sections[strand.sections.size() - 1]
	check(last_section.data.colors[(last_section.data.rows - 1) * stride].a < 0.01, "strand: ends transparent")
	check(first.colors[(first.rows - 1) * stride].a > 0.5 or first.rows < 6, "strand: full strength in between")
	# Age: sections fade and are removed.
	var before := strand.sections.size()
	strand.update(5.0)
	check(strand.sections.size() == before and strand.sections[0].fade > 0.99, "strand: young sections are untouched")
	strand.update(9.0)
	check(strand.sections[0].fade < 0.6, "strand: old sections fade (%f)" % strand.sections[0].fade)
	strand.update(12.5)
	check(strand.sections.is_empty(), "strand: faded sections are removed")
	strand.free_all()
	# Ground: the ribbon lies on bumpy ground, height follows the ground function.
	var bumpy := func(point: Vector3) -> Dictionary:
		var h := 0.2 * sin(point.x * 2.0)
		return {"position": Vector3(point.x, h, point.z), "normal": Vector3(-0.4 * cos(point.x * 2.0), 1.0, 0.0).normalized()}
	var bumpy_style := plain_ribbon_style()
	bumpy_style.ground_per_vertex = true
	var on_bumps := RibbonStrand.new(bumpy_style, holder, bumpy)
	for i in range(20):
		on_bumps.add_point(Vector3(i * 0.25, 0.0, 0.0), 0.4, 1.0)
	on_bumps.finish()
	var data: RibbonBuilder.Data = on_bumps.sections[0].data
	var on_ground := true
	for k in range(data.vertices.size()):
		var v := data.vertices[k] + data.origin
		on_ground = on_ground and near(v.y, 0.2 * sin(v.x * 2.0), 1e-4)
	check(on_ground, "strand: every vertex lies on the ground (a ray for each vertex)")
	on_bumps.free_all()
	# One ray per row: the sides lie in the plane of the ground at the middle, close enough for a narrow track.
	var cheap := RibbonStrand.new(style, holder, bumpy)
	for i in range(20):
		cheap.add_point(Vector3(i * 0.25, 0.0, 0.0), 0.4, 1.0)
	cheap.finish()
	var cheap_data: RibbonBuilder.Data = cheap.sections[0].data
	var worst := 0.0
	for k in range(cheap_data.vertices.size()):
		var v := cheap_data.vertices[k] + cheap_data.origin
		worst = maxf(worst, absf(v.y - 0.2 * sin(v.x * 2.0)))
	check(worst < 0.01, "strand: one ray per row keeps the sides on the ground to a centimeter (%f)" % worst)
	cheap.free_all()
	# A tight bend does not fold the inner edge over.
	var tight := RibbonStrand.new(style, holder, flat_ground())
	for i in range(13):
		var a := float(i) / 12.0 * PI
		tight.add_point(Vector3(cos(a), 0, sin(a)) * 0.3, 0.8, 1.0)
	tight.finish()
	var folded := false
	var tight_data: RibbonBuilder.Data = tight.sections[0].data
	for r in range(4, tight_data.rows - 4):
		var center := tight_data.vertices[r * stride + 1]
		var left := tight_data.vertices[r * stride]
		var right := tight_data.vertices[r * stride + 2]
		folded = folded or (left - center).length() > 0.3 * 0.9 or (right - center).length() > 0.3 * 0.9
	check(not folded, "strand: the width is limited in a tight bend")
	tight.free_all()
	# Many points cost a bounded head: the head has few rows however long the ribbon is.
	var long := RibbonStrand.new(style, holder, flat_ground())
	for i in range(2000):
		long.add_point(Vector3(i * 0.25, 0, 0), 0.4, 1.0)
	check(long._head != null and long._head.data.rows < 80, "strand: the head stays short (%d rows)" % long._head.data.rows)
	check(long.sections.size() > 50, "strand: 500 m make sections (%d)" % long.sections.size())
	long.free_all()
	holder.free()


func test_ribbon_node() -> void:
	var lib := DecalLibrary.new()
	var dry := plain_ribbon_style()
	var mud := plain_ribbon_style()
	mud.width = 0.6
	lib.add_ribbon(&"tyre", dry)
	lib.add_ribbon(&"tyre", mud, &"dirt")
	check(lib.find_ribbon(&"tyre") == dry and lib.find_ribbon(&"tyre", &"dirt") == mud and lib.find_ribbon(&"tyre", &"stone") == dry, "ribbon library: style by surface")
	var manager := new_manager(lib)
	var ground := new_ground(200.0)
	var car := Node3D.new()
	_root3d.add_child(car)
	car.position = Vector3(0, 0.3, 0)
	var ribbon := DecalRibbon3D.new()
	car.add_child(ribbon)
	await physics_frame
	await physics_frame
	for i in range(60):
		car.position.x += 0.1
		car.position.z = sin(car.position.x * 0.5) * 2.0
		await physics_frame
	check(ribbon.get_strand_count() == 1, "ribbon node: one ribbon for one drive (%d)" % ribbon.get_strand_count())
	check(ribbon.get_current_strand() != null and ribbon.get_current_strand().get_length() > 4.0, "ribbon node: grows while driving")
	check(ribbon.get_section_count() >= 2, "ribbon node: sections (%d)" % ribbon.get_section_count())
	# Standing still ends the ribbon.
	for i in range(5):
		await physics_frame
	check(ribbon.get_current_strand() == null and ribbon.get_strand_count() == 1, "ribbon node: standing still ends the ribbon")
	# Driving on makes a second one that does not continue the first.
	for i in range(20):
		car.position.x += 0.1
		await physics_frame
	check(ribbon.get_strand_count() == 2, "ribbon node: a new ribbon after standing (%d)" % ribbon.get_strand_count())
	# Another surface: the ribbon is continued with the other style, at the same edge, with the same distance.
	ground.set_meta("decal_surface", &"dirt")
	# (the surface under the wheel is looked up again after a second at the latest)
	for i in range(90):
		car.position.x += 0.1
		await physics_frame
	check(ribbon.get_strand_count() == 3, "ribbon node: new surface, new style (%d)" % ribbon.get_strand_count())
	check(ribbon._strands.size() > 2 and ribbon._strands[2].style == mud and not ribbon._strands[2].fade_in, "ribbon node: continues without fading in")
	check(ribbon._strands.size() > 2 and ribbon._strands[2]._dist_start > 0.0 and near(ribbon._strands[2]._dist_start, ribbon._strands[1].get_end_distance(), 1e-4), "ribbon node: the texture runs on")
	# In the air for longer than the grace time: the ribbon ends.
	car.position.y = 30.0
	for i in range(30):
		car.position.x += 0.1
		await physics_frame
	check(ribbon.get_current_strand() == null, "ribbon node: no ground for a while, no ribbon")
	# The budget removes the oldest sections.
	car.position.y = 0.3
	ribbon.max_sections = 6
	for i in range(160):
		car.position.x += 0.12
		await physics_frame
	var dying := 0
	for strand in ribbon._strands:
		dying += strand.get_dying_count()
	check(dying > 0, "ribbon node: over budget, the oldest sections go (%d dying)" % dying)
	ribbon.clear()
	check(ribbon.get_section_count() == 0, "ribbon node: clear")
	# The meshes live in the manager's container, which moves with the world.
	manager.shift_world(Vector3(100, 0, 0))
	check(manager.get_container().position.x == 100.0, "ribbon node: meshes are in the container that is shifted")
	manager.queue_free()
	ground.queue_free()
	car.queue_free()
	await process_frame


func test_path_strip() -> void:
	var lib := DecalLibrary.new()
	lib.add_ribbon(&"tyre", plain_ribbon_style())
	var manager := new_manager(lib)
	var ground := new_ground(200.0)
	var path := Path3D.new()
	var curve := Curve3D.new()
	for p in [Vector3(0, 0, 0), Vector3(4, 0, 2), Vector3(8, 0, -2), Vector3(12, 0, 0)]:
		curve.add_point(p)
	curve.bake_interval = 0.25
	path.curve = curve
	_root3d.add_child(path)
	var strip := DecalPathStrip3D.new()
	strip.path = path
	strip.build_on_ready = false
	strip.side_offset = 0.5
	_root3d.add_child(strip)
	await physics_frame
	await physics_frame
	await strip.rebuild()
	var strand := strip.get_strand()
	check(strand != null and strand.finished, "path strip: builds a finished ribbon")
	check(strand != null and strand.get_length() > 12.0 and strand.get_length() < 20.0, "path strip: as long as the curve")
	var offset_ok := strand != null and absf(strand.get_last_point().z - 0.0) <= 0.51 and strand.get_last_point().z != 0.0
	check(offset_ok, "path strip: side offset moves the ribbon sideways (%s)" % str(strand.get_last_point() if strand != null else null))
	strip.clear()
	check(strip.get_strand() == null, "path strip: clear")
	strip.queue_free()
	path.queue_free()
	manager.queue_free()
	ground.queue_free()
	await process_frame


# A car that hops, whose wheel is inside the car's own collision shape, with jumpy load, a ray that misses now and then
# and a wheel that wobbles sideways: the ribbon stays one ribbon, lies on the ground and has calm edges.
func test_ribbon_noisy() -> void:
	var lib := DecalLibrary.new()
	lib.add_ribbon(&"tyre", plain_ribbon_style())
	var manager := new_manager(lib)
	var ground := new_ground(400.0)
	var car := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	# The ray of the wheel starts above this box and would hit its top, if the car were not left out.
	box.size = Vector3(2.0, 0.5, 4.0)
	shape.shape = box
	shape.position.y = 0.4
	car.add_child(shape)
	_root3d.add_child(car)
	var ribbon := DecalRibbon3D.new()
	ribbon.position = Vector3(0.8, 0.4, 0.0)
	car.add_child(ribbon)
	await physics_frame
	await physics_frame
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var base_x := 0.0
	for i in range(420):
		base_x += 0.1
		car.position.x = base_x
		car.position.z = rng.randf_range(-0.015, 0.015)
		car.position.y = 0.0
		ribbon.wheel_load = rng.randf_range(0.2, 1.8)
		ribbon.slip = float(rng.randf() < 0.3)
		# The wheel leaves the ground for one or two frames now and then.
		if i % 23 < 2 and i > 30:
			car.position.y = 40.0
		await physics_frame
	check(ribbon.get_strand_count() == 1, "noisy ribbon: one ribbon in spite of hops (%d)" % ribbon.get_strand_count())
	var strand := ribbon.get_current_strand()
	var calm := true
	var on_ground := true
	var worst_width_step := 0.0
	var worst_bend := 0.0
	var rows := 0
	var all_sections: Array = []
	if strand != null:
		all_sections.append_array(strand.sections)
		var stride := 3
		for section in all_sections:
			var data: RibbonBuilder.Data = section.data
			for r in range(1, data.rows - 1):
				rows += 1
				var left := data.vertices[r * stride] + data.origin
				var middle := data.vertices[r * stride + 1] + data.origin
				var right := data.vertices[r * stride + 2] + data.origin
				on_ground = on_ground and absf(middle.y) < 0.05
				var before := data.vertices[(r - 1) * stride + 1] + data.origin
				var after := data.vertices[(r + 1) * stride + 1] + data.origin
				var second := (after - 2.0 * middle + before)
				second.y = 0.0
				worst_bend = maxf(worst_bend, second.length())
				var width_here := left.distance_to(right)
				var width_before := (data.vertices[(r - 1) * stride] + data.origin).distance_to(data.vertices[(r - 1) * stride + 2] + data.origin)
				worst_width_step = maxf(worst_width_step, absf(width_here - width_before))
	check(rows > 20, "noisy ribbon: has rows (%d)" % rows)
	check(on_ground, "noisy ribbon: lies on the ground, not on the car's own body")
	check(worst_bend < 0.08, "noisy ribbon: the middle line is calm (largest kink %f m)" % worst_bend)
	check(worst_width_step < 0.03, "noisy ribbon: the width changes gently from row to row (%f m)" % worst_width_step)
	ribbon.clear()
	car.queue_free()
	ground.queue_free()
	manager.queue_free()
	await process_frame
