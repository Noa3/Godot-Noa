extends SceneTree
## Checks of the Level Kit without a window:
##   godot --headless --path misc/noa/packages/level_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func near(a: float, b: float, eps := 1e-4) -> bool:
	return absf(a - b) <= eps * maxf(1.0, absf(b))


func _initialize() -> void:
	await process_frame
	_test_shapes()
	_test_extrude()
	_test_inset()
	_test_subdivide()
	_test_loop_cut()
	_test_bevel()
	_test_weld_delete_flip()
	_test_uv()
	_test_build()
	_test_save_load()
	_test_selection()
	await _test_picking()
	_test_session()
	_test_model()
	await _test_block_and_bake()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func _test_model() -> void:
	var box := LevelModel.box(Vector3(2, 3, 4))
	check(box.top().size() == 1 and box.bottom().size() == 1 and box.front().size() == 1 and box.back().size() == 1, "box: one face per side by direction")
	check(box.mesh.face_normal(box.top()[0]).is_equal_approx(Vector3.UP), "top() faces up")
	check(box.faces_at_height(3.0).size() == 1, "faces_at_height finds the top")
	var report := box.check()
	check(report["ok"] and report["watertight"] and report["shells"] == 1 and report["faces"] == 6, "clean box: ok, closed, one shell")
	check(near(report["volume"], 24.0) and near(report["aabb"]["size"][2], 4.0), "report holds volume and size")
	var parsed: Variant = JSON.parse_string(LevelCheck.to_json(report))
	check(parsed is Dictionary and parsed["ok"] == true, "the report is valid JSON")
	# niche: a recess in the front, still closed and clean
	var wall := LevelModel.box(Vector3(6, 3, 0.4))
	wall.niche(0.5, 0.2, wall.front())
	check(wall.check()["ok"] and wall.mesh.faces.size() > 6, "niche keeps the wall closed")
	var deepest := INF
	for f in wall.mesh.faces.size():
		deepest = minf(deepest, wall.mesh.face_center(f).z)
	check(near(deepest, -0.2), "niche is 0.2 deep, got %f" % deepest)
	# inset + extrude_out through last_faces makes a raised panel
	var panel := LevelModel.box(Vector3(2, 1, 2))
	panel.inset(0.3, panel.top()).extrude_out(0.5)
	check(panel.check()["ok"] and near(panel.mesh.get_aabb().size.y, 1.5), "inset then extrude_out raises a panel")
	# bevel every sharp edge of a box
	var beveled := LevelModel.box(Vector3(2, 2, 2))
	check(beveled.sharp_edges().size() == 12, "a box has 12 sharp edges")
	beveled.bevel(0.1)
	check(beveled.check()["ok"] and beveled.mesh.faces.size() > 6, "bevel of all sharp edges stays clean")
	# two pieces: two shells, still fine; a mirrored one keeps outward faces
	var two := LevelModel.box(Vector3(1, 1, 1)).append(LevelModel.box(Vector3(1, 1, 1)), Vector3(3, 0, 0))
	check(two.check()["shells"] == 2 and two.check()["ok"], "append: two clean shells")
	var mirrored := LevelModel.stairs(Vector3(2, 2, 4), 4).scale(Vector3(-1, 1, 1))
	check(mirrored.mesh.signed_volume() > 0.0 and mirrored.check()["ok"], "a mirrored model still faces outwards")
	# problems are found and explained
	var holed := LevelModel.box(Vector3(2, 2, 2))
	holed.delete(holed.top())
	var holes := holed.check()
	check(not holes["ok"] and holes["open_edges"] == 4 and not holed.report().is_empty(), "a deleted face is reported as 4 open edges")
	check(holed.check(false)["open_edges"] == 4 and holed.check(false)["ok"], "an open mesh is fine when it is meant to be open")
	var inside_out := LevelModel.box(Vector3(2, 2, 2))
	inside_out.flip(inside_out.all_faces())
	var flipped := inside_out.check()
	check(not flipped["ok"] and flipped["volume"] < 0.0, "a model turned inside out is reported")
	var one_flipped := LevelModel.box(Vector3(2, 2, 2))
	one_flipped.flip([0])
	check(one_flipped.check()["inconsistent_edges"] > 0, "one flipped face makes edges run twice in the same direction")
	var dup := LevelModel.box(Vector3(1, 1, 1))
	dup.mesh.add_vertex(dup.mesh.positions[0])
	var dup_report := dup.check()
	check(dup_report["duplicate_vertices"] == 1 and dup_report["unused_vertices"] == 1, "duplicate and unused vertex are counted")
	dup.clean()
	check(dup.check()["unused_vertices"] == 0, "clean removes unused vertices")
	check(LevelModel.box(Vector3(1, 1, 1)).faces_text().split("\n").size() == 6, "faces_text has one line per face")
	check(LevelModel.arch(Vector3(8, 5, 1), 12).check()["ok"] and LevelModel.cylinder(Vector3(2, 2, 2), 12).check()["ok"], "arch and cylinder are clean")


func _test_shapes() -> void:
	var box := LevelShapes.box(Vector3(2, 3, 4))
	check(box.faces.size() == 6 and box.positions.size() == 8, "box has 6 faces and 8 vertices")
	check(box.is_watertight(), "box is watertight")
	check(near(box.signed_volume(), 24.0), "box volume 2*3*4, got %f" % box.signed_volume())
	check(near(box.get_aabb().position.y, 0.0) and near(box.get_aabb().size.y, 3.0), "box stands on the floor")
	for f in box.faces.size():
		var outward := box.face_center(f) - Vector3(0, 1.5, 0)
		check(box.face_normal(f).dot(outward) > 0.0, "box face %d points outwards" % f)
	var plane := LevelShapes.plane(Vector2(4, 4))
	check(plane.faces.size() == 1 and plane.face_normal(0).is_equal_approx(Vector3.UP), "plane faces up")
	var ramp := LevelShapes.ramp(Vector3(2, 1, 4))
	check(ramp.is_watertight() and near(ramp.signed_volume(), 4.0), "ramp volume 0.5*1*4*2, got %f" % ramp.signed_volume())
	var stairs := LevelShapes.stairs(Vector3(2, 2, 4), 8)
	check(stairs.is_watertight(), "stairs are watertight")
	# 8 steps: step i is (i+1)/8 of the height, each 0.5 deep, 2 wide: 2 * sum((i+1)*0.25) * 0.5 = 9
	check(near(stairs.signed_volume(), 2.0 * 0.5 * 0.25 * 36.0), "stairs volume, got %f" % stairs.signed_volume())
	var top := stairs.get_aabb()
	check(near(top.size.y, 2.0) and near(top.size.z, 4.0) and near(top.size.x, 2.0), "stairs fill their size, got %s" % top)
	# the stairs rise towards -Z: the highest vertex is at the back
	var highest := stairs.positions[0]
	for p in stairs.positions:
		if p.y > highest.y:
			highest = p
	check(highest.z < 0.0, "stairs rise towards -Z")
	var arch := LevelShapes.arch(Vector3(4, 4, 0.5), 12, true)
	check(arch.is_watertight(), "arch is watertight")
	var opening := 0.5 * PI * 1.0 * 1.0 + 2.0 * 2.2 # half circle r=1 plus the 2 wide, 2.2 high part
	check(near(arch.signed_volume(), (16.0 - opening) * 0.5, 0.02), "arch volume, got %f" % arch.signed_volume())
	var door := LevelShapes.arch(Vector3(3, 3, 0.4), 0, false)
	check(door.is_watertight() and near(door.signed_volume(), (9.0 - 1.5 * 2.4) * 0.4), "doorway volume, got %f" % door.signed_volume())
	var cylinder := LevelShapes.prism_round(Vector3(2, 3, 2), 16)
	check(cylinder.is_watertight() and cylinder.signed_volume() > 0.0, "cylinder is a closed solid")
	var circle := 0.5 * 16.0 * sin(TAU / 16.0)
	check(near(cylinder.signed_volume(), circle * 3.0), "cylinder volume, got %f" % cylinder.signed_volume())
	check(near(cylinder.get_aabb().position.y, 0.0), "cylinder stands on the floor")
	for kind in LevelShapes.KINDS:
		var shape := LevelShapes.create(kind)
		check(shape.faces.size() > 0, "create(%s) makes faces" % kind)
		check(kind == "plane" or shape.is_watertight(), "create(%s) is watertight" % kind)


func _test_extrude() -> void:
	var m := LevelShapes.box(Vector3(2, 2, 2))
	var top := _face_towards(m, Vector3.UP)
	LevelOps.extrude(m, [top], Vector3(0, 1.5, 0))
	check(m.is_watertight(), "extrude keeps the mesh closed")
	check(near(m.signed_volume(), 8.0 + 4.0 * 1.5), "extrude adds area * distance, got %f" % m.signed_volume())
	check(m.faces.size() == 10, "extrude of one face adds four sides")
	# two neighbouring faces extruded together do not get a wall between them
	var m2 := LevelShapes.stairs(Vector3(2, 2, 4), 4)
	var before := m2.signed_volume()
	var tops: Array = []
	for f in m2.faces.size():
		if m2.face_normal(f).dot(Vector3.UP) > 0.99:
			tops.append(f)
	LevelOps.extrude(m2, tops, Vector3(0, 0.5, 0))
	check(m2.is_watertight(), "extruding all treads keeps the mesh closed")
	check(m2.signed_volume() > before, "extruding the treads adds volume")
	# negative extrude digs
	var m3 := LevelShapes.box(Vector3(2, 2, 2))
	LevelOps.extrude(m3, [_face_towards(m3, Vector3.UP)], Vector3(0, -0.5, 0))
	check(m3.is_watertight() and near(m3.signed_volume(), 8.0 - 2.0), "extrude inwards removes volume, got %f" % m3.signed_volume())


func _test_inset() -> void:
	var m := LevelShapes.box(Vector3(2, 2, 2))
	var top := _face_towards(m, Vector3.UP)
	LevelOps.inset(m, [top], 0.25)
	check(m.is_watertight() and m.faces.size() == 10, "inset adds a ring of four faces")
	check(near(m.face_area(top), 1.5 * 1.5), "inset face is 1.5 x 1.5, got %f" % m.face_area(top))
	check(near(m.signed_volume(), 8.0), "inset does not change the volume")
	# too much inset is limited, not inverted
	LevelOps.inset(m, [top], 10.0)
	check(m.face_area(top) >= 0.0 and m.face_normal(top).dot(Vector3.UP) > 0.99, "huge inset stays upright")
	# a hole through a wall: inset, push in, and the cap is gone
	var wall := LevelShapes.box(Vector3(4, 3, 0.5))
	var front := _face_towards(wall, Vector3.BACK)
	LevelOps.inset(wall, [front], 0.5)
	LevelOps.extrude(wall, [front], Vector3(0, 0, -0.3))
	check(wall.is_watertight() and near(wall.signed_volume(), 6.0 - 3.0 * 2.0 * 0.3), "a recess is the opening's area times its depth, got %f" % wall.signed_volume())


func _test_subdivide() -> void:
	var m := LevelShapes.box(Vector3(2, 2, 2))
	var top := _face_towards(m, Vector3.UP)
	var result := LevelOps.subdivide(m, [top])
	check(result.size() == 4 and m.faces.size() == 9, "subdivide splits a quad in four")
	check(m.is_watertight() and near(m.signed_volume(), 8.0), "subdivide keeps closed and the volume")
	# the neighbour of a subdivided face got the edge points (no T-junction), so it has five corners
	var five := 0
	for loop: PackedInt32Array in m.faces:
		if loop.size() == 5:
			five += 1
	check(five == 4, "the four side faces got an extra edge point, got %d" % five)


func _test_loop_cut() -> void:
	var m := LevelShapes.box(Vector3(2, 2, 2))
	# an edge on the top face running along X
	var edge := _edge_between(m, Vector3.UP, Vector3.BACK)
	var cuts := LevelOps.loop_cut(m, edge.x, edge.y, 0.5)
	check(cuts.size() == 4, "a loop around a box passes four faces, got %d" % cuts.size())
	check(m.faces.size() == 10 and m.is_watertight(), "loop cut adds four faces, stays closed")
	check(near(m.signed_volume(), 8.0), "loop cut keeps the volume")
	# the loop around the box cuts the four long edges at x = 0
	var all_mid := true
	for cut: Vector2i in cuts:
		if absf(m.positions[cut.x].x) > 1e-5 or absf(m.positions[cut.y].x) > 1e-5:
			all_mid = false
	check(all_mid, "cut vertices lie halfway along their edges")
	var third := LevelShapes.box(Vector3(2, 2, 2))
	var third_edge := _edge_between(third, Vector3.UP, Vector3.BACK)
	var third_cuts := LevelOps.loop_cut(third, third_edge.x, third_edge.y, 0.25)
	var xs := {}
	for cut: Vector2i in third_cuts:
		xs[snappedf(absf(third.positions[cut.x].x), 0.001)] = true
	check(xs.size() == 1 and xs.has(0.5), "a fraction of 0.25 cuts a quarter along, got %s" % [xs.keys()])
	# a loop on a mesh that is not all quads stops where the quads end and stays closed
	var s := LevelShapes.stairs(Vector3(2, 2, 4), 4)
	var step_edge: Vector2i
	for e: Vector2i in s.unique_edges():
		if absf(s.positions[e.x].y - s.positions[e.y].y) < 1e-6 and absf(s.positions[e.x].x - s.positions[e.y].x) > 1.0 and s.positions[e.x].y > 1.9:
			step_edge = e
	var stair_cuts := LevelOps.loop_cut(s, step_edge.x, step_edge.y, 0.5)
	check(stair_cuts.size() >= 1 and s.is_watertight(), "loop cut across stairs stays closed")
	check(LevelOps.loop_cut(LevelShapes.plane(Vector2(2, 2)), 0, 1).size() == 1, "a single quad can be cut")
	var empty := LevelOps.loop_cut(LevelShapes.box(Vector3.ONE), 0, 7)
	check(empty.is_empty(), "a pair of vertices that is not an edge cuts nothing")


func _test_bevel() -> void:
	var m := LevelShapes.box(Vector3(2, 2, 2))
	var edge := _edge_between(m, Vector3.UP, Vector3.BACK)
	var strip := LevelOps.bevel_edge(m, edge.x, edge.y, 0.25)
	check(strip >= 0 and m.is_watertight(), "bevel of a box edge stays closed")
	check(near(m.signed_volume(), 8.0 - 0.5 * 0.25 * 0.25 * 2.0), "bevel removes a triangle prism, got %f" % m.signed_volume())
	var n := m.face_normal(strip)
	check(near(n.y, n.z) and n.y > 0.0, "the strip faces up and forward at 45 degrees, got %s" % n)
	# all twelve edges, one after the other
	var all := LevelShapes.box(Vector3(2, 2, 2))
	var done := LevelOps.bevel_edges(all, all.unique_edges(), 0.2)
	check(done.size() >= 1 and all.is_watertight(), "bevelling all edges stays closed (%d strips)" % done.size())
	check(all.signed_volume() < 8.0 and all.signed_volume() > 6.0, "bevelling all edges removes some volume, got %f" % all.signed_volume())
	# corner vertices of higher valence: bevel an edge of the stairs, where a vertex touches four faces
	var s := LevelShapes.stairs(Vector3(2, 2, 4), 4)
	var worked := 0
	for e: Vector2i in s.unique_edges():
		var copy := s.clone()
		if LevelOps.bevel_edge(copy, e.x, e.y, 0.05) >= 0:
			worked += 1
			check(copy.is_watertight(), "bevel of stair edge %s stays closed" % e)
	check(worked > 10, "most stair edges can be bevelled, got %d" % worked)
	# a flat plane has no two faces at an edge
	check(LevelOps.bevel_edge(LevelShapes.plane(Vector2(2, 2)), 0, 1, 0.1) == -1, "an open edge cannot be bevelled")


func _test_weld_delete_flip() -> void:
	var m := LevelMesh.new()
	var a := m.add_vertex(Vector3(0, 0, 0))
	var b := m.add_vertex(Vector3(1, 0, 0))
	var c := m.add_vertex(Vector3(1, 0, -1))
	var d := m.add_vertex(Vector3(0, 0, -1))
	m.add_face(PackedInt32Array([a, b, c, d]))
	var e := m.add_vertex(Vector3(1, 0, 0.0001))
	var f := m.add_vertex(Vector3(2, 0, 0))
	var g := m.add_vertex(Vector3(2, 0, -1))
	var h := m.add_vertex(Vector3(1, 0, -1.0001))
	m.add_face(PackedInt32Array([e, f, g, h]))
	check(LevelOps.weld(m, 0.001) == 2, "weld joins the two doubled corners")
	check(m.positions.size() == 6 and m.faces.size() == 2, "weld leaves six vertices and both faces")
	LevelOps.flip_faces(m, [0])
	check(m.face_normal(0).y < 0.0 and m.face_normal(1).y > 0.0, "flip turns one face over")
	LevelOps.delete_faces(m, [0])
	check(m.faces.size() == 1 and m.positions.size() == 4, "delete removes the face and its unused vertices")
	# a face squeezed to a line disappears
	var thin := LevelMesh.new()
	thin.add_vertex(Vector3.ZERO)
	thin.add_vertex(Vector3(0, 0, 0.00001))
	thin.add_vertex(Vector3(1, 0, 0))
	thin.add_face(PackedInt32Array([0, 1, 2]))
	thin.add_vertex(Vector3(1, 0, 0.00001))
	LevelOps.weld(thin, 0.001)
	check(thin.faces.is_empty(), "weld removes a face that collapsed to a line")


func _test_uv() -> void:
	var m := LevelShapes.box(Vector3(2, 2, 2))
	var top := _face_towards(m, Vector3.UP)
	var a := LevelUV.uv_at(m, top, Vector3(0, 2, 0))
	var b := LevelUV.uv_at(m, top, Vector3(1, 2, 2))
	check((b - a).is_equal_approx(Vector2(1, 2)) or (b - a).is_equal_approx(Vector2(1, -2)), "floor texture runs one repeat per meter, got %s" % (b - a))
	m.face_uv_scale[top] = Vector2(2, 2)
	var c := LevelUV.uv_at(m, top, Vector3(1, 2, 2))
	check((c - a).length() > (b - a).length() * 1.9, "scale doubles the repeats")
	LevelUV.fit(m, top)
	var lo := Vector2(INF, INF)
	var hi := Vector2(-INF, -INF)
	for v in m.faces[top]:
		var uv := LevelUV.uv_at(m, top, m.positions[v])
		lo = lo.min(uv)
		hi = hi.max(uv)
	check(lo.is_equal_approx(Vector2.ZERO) and hi.is_equal_approx(Vector2.ONE), "fit covers 0..1, got %s .. %s" % [lo, hi])
	# a wall keeps its texture upright: v runs downwards, u runs along the wall
	var wall := _face_towards(m, Vector3.BACK)
	LevelUV.reset(m, wall)
	var up := LevelUV.uv_at(m, wall, Vector3(0, 2, 1)) - LevelUV.uv_at(m, wall, Vector3(0, 0, 1))
	check(absf(up.x) < 1e-5 and up.y < 0.0, "on a wall v decreases going up, got %s" % up)
	var ax := LevelUV.axes(m, wall)
	check((ax[0] as Vector3).cross(ax[1]).dot(m.face_normal(wall)) < -0.99, "the wall's texture is not mirrored")
	var floor_axes := LevelUV.axes(m, top)
	check((floor_axes[0] as Vector3).cross(floor_axes[1]).dot(m.face_normal(top)) < -0.99, "the floor's texture is not mirrored")
	var bottom := _face_towards(m, Vector3.DOWN)
	var bottom_axes := LevelUV.axes(m, bottom)
	check((bottom_axes[0] as Vector3).cross(bottom_axes[1]).dot(m.face_normal(bottom)) < -0.99, "the ceiling's texture is not mirrored")
	m.face_uv_rotation[wall] = 90.0
	var turned := LevelUV.uv_at(m, wall, Vector3(0, 2, 1)) - LevelUV.uv_at(m, wall, Vector3(0, 0, 1))
	check(absf(turned.y) < 1e-5 and absf(absf(turned.x) - 2.0) < 1e-4, "rotating by 90 degrees turns the direction, got %s" % turned)
	m.face_uv_mode[wall] = LevelMesh.UV_FACE
	check((LevelUV.axes(m, wall)[0] as Vector3).is_normalized(), "face-aligned axes are unit vectors")
	check(LevelUV.tangent_of(m, wall).is_normalized(), "tangent is a unit vector")


func _test_build() -> void:
	var m := LevelShapes.box(Vector3(2, 2, 2))
	m.face_material[_face_towards(m, Vector3.UP)] = 1
	var red := StandardMaterial3D.new()
	var blue := StandardMaterial3D.new()
	var mesh := LevelBuild.to_array_mesh(m, [red, blue])
	check(mesh.get_surface_count() == 2, "two material slots make two surfaces, got %d" % mesh.get_surface_count())
	check(mesh.surface_get_material(0) == red and mesh.surface_get_material(1) == blue, "surfaces carry the materials")
	var arrays := mesh.surface_get_arrays(1)
	check((arrays[Mesh.ARRAY_VERTEX] as PackedVector3Array).size() == 6, "a quad is two triangles with six flat vertices")
	check((arrays[Mesh.ARRAY_TANGENT] as PackedFloat32Array).size() == 6 * 4, "tangents are made")
	var n: Vector3 = (arrays[Mesh.ARRAY_NORMAL] as PackedVector3Array)[0]
	check(n.dot(Vector3.UP) > 0.999, "the top face has an upward normal")
	check(near(mesh.get_aabb().size.x, 2.0), "mesh has the size of the block")
	# the triangles of a concave face (the arch front) cover its area, wound the way the face points
	var arch := LevelShapes.arch(Vector3(4, 4, 0.5), 8, true)
	var tris := LevelBuild.triangulate_face(arch, 0)
	var area := 0.0
	var normal_ok := true
	var loop: PackedInt32Array = arch.faces[0]
	for t in range(0, tris.size(), 3):
		var pa := arch.positions[loop[tris[t]]]
		var pb := arch.positions[loop[tris[t + 1]]]
		var pc := arch.positions[loop[tris[t + 2]]]
		var cross := (pb - pa).cross(pc - pa)
		area += cross.length() * 0.5
		if cross.dot(arch.face_normal(0)) <= 0.0:
			normal_ok = false
	check(near(area, arch.face_area(0), 0.001) and normal_ok, "arch front is triangulated with the right winding, area %f vs %f" % [area, arch.face_area(0)])
	# smooth shading: the normals along a cylinder wall point away from the axis
	var cyl := LevelShapes.prism_round(Vector3(2, 2, 2), 16)
	var cm := LevelBuild.to_array_mesh(cyl, [])
	var radial_ok := true
	for s in cm.get_surface_count():
		var arr := cm.surface_get_arrays(s)
		var vs: PackedVector3Array = arr[Mesh.ARRAY_VERTEX]
		var ns: PackedVector3Array = arr[Mesh.ARRAY_NORMAL]
		for i in vs.size():
			if absf(ns[i].y) < 0.1:
				var radial := Vector3(vs[i].x, 0, vs[i].z).normalized()
				if ns[i].dot(radial) < 0.999:
					radial_ok = false
	check(radial_ok, "smooth cylinder walls have radial normals")
	# lightmap coordinates
	var lm := LevelBuild.to_array_mesh(m, [red, blue], true, 0.2)
	check(lm.get_surface_count() == 2, "lightmap unwrap keeps the surfaces, got %d" % lm.get_surface_count())
	var has_uv2 := true
	for s in lm.get_surface_count():
		if (lm.surface_get_arrays(s)[Mesh.ARRAY_TEX_UV2] as PackedVector2Array).is_empty():
			has_uv2 = false
	check(has_uv2, "baked meshes have UV2")
	check(lm.surface_get_material(0) == red and lm.surface_get_material(1) == blue, "lightmap unwrap keeps the materials")
	# collision
	var trimesh := LevelBuild.collision_shape(m, LevelBuild.Collision.TRIMESH) as ConcavePolygonShape3D
	check(trimesh != null and trimesh.data.size() == 36, "trimesh collision has 12 triangles")
	var convex := LevelBuild.collision_shape(m, LevelBuild.Collision.CONVEX) as ConvexPolygonShape3D
	check(convex != null and convex.points.size() == 8, "convex collision has the 8 corners")
	check(LevelBuild.collision_shape(m, LevelBuild.Collision.NONE) == null, "no collision when asked for none")


func _test_save_load() -> void:
	var m := LevelShapes.stairs(Vector3(2, 2, 4), 5)
	m.face_uv_scale[3] = Vector2(0.5, 2)
	m.face_smooth[4] = 2
	var path := "user://level_kit_test.tres"
	check(ResourceSaver.save(m, path) == OK, "a LevelMesh can be saved")
	var back := ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE) as LevelMesh
	check(back != null and back.faces.size() == m.faces.size() and back.positions == m.positions, "a saved LevelMesh loads back with the same shape")
	check(back != null and back.face_uv_scale[3] == Vector2(0.5, 2) and back.face_smooth[4] == 2, "per-face settings survive saving")
	check(back != null and back.is_watertight(), "the loaded mesh is closed")
	var snap := m.snapshot()
	LevelOps.extrude(m, [0], Vector3(0, 0, 1))
	m.restore(snap)
	check(m.faces.size() == back.faces.size() and m.positions == back.positions, "restore goes back to the snapshot")
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))


func _test_selection() -> void:
	var m := LevelShapes.box(Vector3(2, 2, 2))
	var sel := LevelSelection.new()
	sel.mode = LevelSelection.Mode.FACE
	var top := _face_towards(m, Vector3.UP)
	sel.set_element(top, false, false)
	check(sel.count() == 1 and sel.active_face == top, "click selects one face")
	sel.set_element(_face_towards(m, Vector3.BACK), true, false)
	check(sel.count() == 2, "adding selects a second face")
	sel.set_element(top, false, true)
	check(sel.count() == 1 and not sel.faces.has(top), "toggling removes a selected face")
	sel.set_element(top, false, false)
	check(sel.count() == 1 and sel.faces.has(top), "a plain click replaces the selection")
	check(sel.moving_vertices(m).size() == 4, "a face moves its four vertices")
	check(near(sel.pivot(m).y, 2.0) and sel.average_normal(m).is_equal_approx(Vector3.UP), "pivot and normal of the top face")
	sel.switch_mode(LevelSelection.Mode.EDGE, m)
	check(sel.edges.size() == 4, "face to edge mode gives its four edges, got %d" % sel.edges.size())
	sel.switch_mode(LevelSelection.Mode.VERTEX, m)
	check(sel.vertices.size() == 4, "edge to vertex mode gives its four corners")
	sel.switch_mode(LevelSelection.Mode.FACE, m)
	check(sel.faces.size() == 1 and sel.faces.has(top), "vertex to face mode gives back the face the vertices surround")
	sel.grow(m)
	check(sel.faces.size() == 5, "grow adds the four neighbours, got %d" % sel.faces.size())
	sel.invert(m)
	check(sel.faces.size() == 1 and sel.faces.has(_face_towards(m, Vector3.DOWN)), "invert leaves the bottom face")
	sel.select_all(m)
	check(sel.faces.size() == 6, "select all")
	sel.clear()
	sel.mode = LevelSelection.Mode.EDGE
	sel.select_all(m)
	check(sel.edges.size() == 12, "a box has twelve edges")
	sel.sanitize(LevelShapes.plane(Vector2.ONE))
	check(sel.edges.size() < 12, "sanitize drops edges that no longer exist")


func _test_picking() -> void:
	var root := Node3D.new()
	get_root().add_child(root)
	var camera := Camera3D.new()
	root.add_child(camera)
	camera.position = Vector3(0, 1, 6)
	await process_frame
	var m := LevelShapes.box(Vector3(2, 2, 2))
	var xform := Transform3D.IDENTITY
	# front-top-right corner of the box (1, 2, 1)
	var corner := camera.unproject_position(Vector3(1, 2, 1))
	var v := LevelPick.vertex(m, camera, xform, corner + Vector2(3, -2))
	check(v >= 0 and m.positions[v].is_equal_approx(Vector3(1, 2, 1)), "picks the vertex near the click")
	check(LevelPick.vertex(m, camera, xform, corner + Vector2(60, 60)) == -1, "no vertex far from the click")
	var mid := camera.unproject_position(Vector3(0, 2, 1))
	var e := LevelPick.edge(m, camera, xform, mid + Vector2(0, -0.5), 3.0)
	check(e.x >= 0 and absf(m.positions[e.x].y - 2.0) < 1e-5 and absf(m.positions[e.y].z - 1.0) < 1e-5, "picks the top front edge")
	var front := LevelPick.face(m, camera, xform, camera.unproject_position(Vector3(0, 1, 1)))
	check(front >= 0 and m.face_normal(front).is_equal_approx(Vector3.BACK), "picks the front face")
	var far_side := LevelPick.face(m, camera, xform, camera.unproject_position(Vector3(0, 1, 1)))
	check(far_side == front, "the nearest face wins over the one behind it")
	check(LevelPick.face(m, camera, xform, Vector2(2, 2)) == -1, "no face in the sky")
	# the same with the block moved: the transform is applied
	var moved := Transform3D(Basis.IDENTITY, Vector3(3, 0, 0))
	check(LevelPick.face(m, camera, moved, camera.unproject_position(Vector3(3, 1, 1))) >= 0, "picking follows the block's transform")
	var rect := Rect2(camera.unproject_position(Vector3(-1.2, 2.2, 1.2)), Vector2.ZERO).expand(camera.unproject_position(Vector3(1.2, -0.2, 1.2)))
	var inside := LevelPick.in_rect(m, camera, xform, rect, LevelSelection.Mode.VERTEX)
	check(inside.size() >= 4, "a rectangle around the front selects at least its four corners, got %d" % inside.size())
	var faces_in := LevelPick.in_rect(m, camera, xform, rect, LevelSelection.Mode.FACE)
	check(faces_in.has(front), "the rectangle selects the front face by its middle")
	root.queue_free()
	await process_frame


func _test_session() -> void:
	var block := LevelBlock3D.new()
	block.level_mesh = LevelShapes.box(Vector3(2, 2, 2))
	var session := LevelEditSession.new()
	session.block = block
	var steps: Array = []
	session.record = func(label: String, before: Dictionary, after: Dictionary) -> void: steps.append([label, before, after])
	var m := block.level_mesh
	session.set_mode(LevelSelection.Mode.FACE)
	check(session.sub_object_mode(), "a mode other than object is sub-object editing")
	var top := _face_towards(m, Vector3.UP)
	session.selection.set_element(top, false, false)
	check(session.extrude(0.5, false) and m.is_watertight() and near(m.signed_volume(), 8.0 + 4.0 * 0.5), "extrude goes along the face normal")
	check(steps.size() == 1 and steps[0][0] == "Extrude Faces", "an edit is recorded for undo")
	check(session.selection.faces.has(top), "the extruded face stays selected")
	var restored := m.clone()
	restored.restore(steps[0][1])
	check(near(restored.signed_volume(), 8.0) and restored.faces.size() == 6, "the recorded 'before' snapshot is the old mesh")
	check(session.inset(0.2) and near(m.face_area(top), 1.6 * 1.6), "inset shrinks the selected face")
	check(session.subdivide() and session.selection.faces.size() == 4 and m.is_watertight(), "subdivide selects the four new faces")
	# edge mode: loop cut and bevel
	session.set_mode(LevelSelection.Mode.EDGE)
	session.selection.clear()
	var edge := _edge_between(m, Vector3.DOWN, Vector3.BACK)
	session.selection.set_element(LevelMesh.edge_key(edge.x, edge.y), false, false)
	var faces_before := m.faces.size()
	check(session.loop_cut(0.5) and m.faces.size() > faces_before and m.is_watertight(), "loop cut through the selected edge")
	check(session.selection.edges.size() >= 4, "the cut's edges become the selection, got %d" % session.selection.edges.size())
	var volume := m.signed_volume()
	var corner_edge := _edge_between(m, Vector3.DOWN, Vector3.LEFT)
	session.selection.clear()
	session.selection.set_element(LevelMesh.edge_key(corner_edge.x, corner_edge.y), false, false)
	check(session.bevel(0.1) and m.is_watertight() and m.signed_volume() < volume, "bevel the selected edge")
	# vertex mode move, flip, delete
	session.set_mode(LevelSelection.Mode.VERTEX)
	session.selection.clear()
	session.selection.set_element(0, false, false)
	var p0 := m.positions[0]
	check(session.move_by(Vector3(0, 0, 0.25)) and m.positions[0].is_equal_approx(p0 + Vector3(0, 0, 0.25)), "move by numbers moves the selected vertex")
	# handles: the closest point on an axis to a ray
	check(near(LevelEditSession.closest_on_axis(Vector3.ZERO, Vector3.RIGHT, Vector3(3, 5, 0), Vector3.DOWN), 3.0), "the ray above x = 3 meets the X axis at 3")
	check(near(LevelEditSession.closest_on_axis(Vector3(1, 0, 0), Vector3.UP, Vector3(0, 4, 5), Vector3(1, 0, -1).normalized()), 4.0), "closest point on a vertical axis")
	check(is_nan(LevelEditSession.closest_on_axis(Vector3.ZERO, Vector3.RIGHT, Vector3(0, 1, 0), Vector3.RIGHT)), "a ray parallel to the axis has no answer")
	var drag_mesh := LevelShapes.box(Vector3(2, 2, 2))
	var drag_session := LevelEditSession.new()
	var drag_block := LevelBlock3D.new()
	drag_block.level_mesh = drag_mesh
	drag_session.block = drag_block
	var drag_steps: Array = []
	drag_session.record = func(label: String, before: Dictionary, after: Dictionary) -> void: drag_steps.append([label, before, after])
	drag_session.set_mode(LevelSelection.Mode.FACE)
	var drag_top := _face_towards(drag_mesh, Vector3.UP)
	drag_session.selection.set_element(drag_top, false, false)
	drag_session.begin_drag(drag_mesh)
	drag_session.drag_to(drag_mesh, Vector3.UP, Vector3(0, 10, 5), Vector3(0, 0, -1))
	drag_session.drag_to(drag_mesh, Vector3.UP, Vector3(0, 12.7, 5), Vector3(0, 0, -1))
	check(near(drag_mesh.get_aabb().size.y, 2.0 + 2.7), "dragging follows the ray, got %f" % drag_mesh.get_aabb().size.y)
	drag_session.snap_step = 0.5
	drag_session.drag_to(drag_mesh, Vector3.UP, Vector3(0, 12.7, 5), Vector3(0, 0, -1))
	check(near(drag_mesh.get_aabb().size.y, 2.0 + 2.5), "with snapping the move is a multiple of the step, got %f" % drag_mesh.get_aabb().size.y)
	drag_session.end_drag(drag_block, false)
	check(drag_steps.size() == 1 and drag_steps[0][2]["positions"] != drag_steps[0][1]["positions"], "ending a drag records one undo step")
	drag_session.begin_drag(drag_mesh)
	drag_session.drag_to(drag_mesh, Vector3.UP, Vector3(0, 5, 5), Vector3(0, 0, -1))
	drag_session.drag_to(drag_mesh, Vector3.UP, Vector3(0, 9, 5), Vector3(0, 0, -1))
	drag_session.end_drag(drag_block, true)
	check(near(drag_mesh.get_aabb().size.y, 4.5) and drag_steps.size() == 1, "cancelling a drag restores the mesh")
	# surface
	var surf_mesh := LevelShapes.box(Vector3(2, 2, 2))
	var surf_block := LevelBlock3D.new()
	surf_block.level_mesh = surf_mesh
	var surf := LevelEditSession.new()
	surf.block = surf_block
	surf.set_mode(LevelSelection.Mode.FACE)
	var a_face := _face_towards(surf_mesh, Vector3.UP)
	var b_face := _face_towards(surf_mesh, Vector3.BACK)
	surf.selection.set_element(a_face, false, false)
	surf.selection.set_element(b_face, true, false)
	check(surf.set_surface({"scale": Vector2(2, 3), "rotation": 45.0, "offset": Vector2(0.25, 0.5), "smooth": 2}), "set the texture placement of the selected faces")
	check(surf_mesh.face_uv_scale[a_face] == Vector2(2, 3) and surf_mesh.face_uv_rotation[b_face] == 45.0 and surf_mesh.face_smooth[a_face] == 2, "both selected faces changed")
	check(surf.set_material_slot(3) and surf_mesh.face_material[a_face] == 3, "material slot")
	surf.selection.faces.erase(b_face)
	surf.selection.set_element(a_face, false, false)
	surf.selection.set_element(b_face, true, false)
	surf.selection.active_face = a_face
	surf_mesh.face_uv_rotation[a_face] = 10.0
	check(surf.copy_from_active() and surf_mesh.face_uv_rotation[b_face] == 10.0 and surf_mesh.face_material[b_face] == 3, "copy gives the active face's texture to the others")
	check(surf.fit_texture(), "fit")
	check(surf.reset_texture() and surf_mesh.face_uv_scale[a_face] == Vector2.ONE, "reset")
	# operations without a fitting selection do nothing
	var empty := LevelEditSession.new()
	empty.block = surf_block
	empty.set_mode(LevelSelection.Mode.FACE)
	check(not empty.extrude(1.0, false) and not empty.delete_selected() and not empty.bevel(0.1), "nothing selected, nothing happens")
	empty.set_mode(-1)
	check(not empty.sub_object_mode() and empty.selection.is_empty(), "object mode leaves mesh editing")
	for node in [block, drag_block, surf_block]:
		node.free()


func _test_block_and_bake() -> void:
	var root := Node3D.new()
	root.name = "Level"
	get_root().add_child(root)
	var block := LevelBlock3D.new()
	block.name = "Hall"
	block.level_mesh = LevelShapes.box(Vector3(4, 3, 4))
	block.position = Vector3(1, 0, 2)
	var marker := Marker3D.new()
	marker.name = "Marker"
	block.add_child(marker)
	root.add_child(block)
	await process_frame
	check(block.mesh != null and block.mesh.get_surface_count() == 1, "a block draws its mesh once it is in the tree")
	check(block.get_child_count(true) == 2 and block.get_child_count() == 1, "the collision body is an internal child")
	var body := block.get_child(-1, true) as StaticBody3D
	check(body != null and body.get_child(0) is CollisionShape3D, "the collision body holds one shape")
	# editing the data rebuilds, many edits in one frame make one rebuild
	var before := block.mesh
	LevelOps.extrude(block.level_mesh, [_face_towards(block.level_mesh, Vector3.UP)], Vector3(0, 1, 0))
	LevelOps.inset(block.level_mesh, [_face_towards(block.level_mesh, Vector3.UP)], 0.2)
	await process_frame
	check(block.mesh != before and near(block.mesh.get_aabb().size.y, 4.0), "an edit rebuilds the mesh")
	var blocks := LevelBake.find_blocks(root)
	check(blocks.size() == 1, "find_blocks finds the block")
	var baked := LevelBake.bake(block, true, 0.25)
	check(baked.get_script() == null and baked.get_class() == "MeshInstance3D", "the baked node has no script")
	check(baked.name == &"Hall" and baked.position == Vector3(1, 0, 2), "the baked node keeps name and place")
	var uv2 := baked.mesh.surface_get_arrays(0)[Mesh.ARRAY_TEX_UV2] as PackedVector2Array
	check(not uv2.is_empty(), "the baked mesh has lightmap coordinates")
	check(baked.get_child_count() == 1 and baked.get_child(0) is StaticBody3D, "the baked node has a collision body")
	LevelBake.swap_in_tree(block, baked)
	check(baked.get_parent() == root and block.get_parent() == null, "the baked node takes the block's place")
	check(baked.get_node_or_null("Marker") != null, "the block's own children move over")
	LevelBake.swap_in_tree(baked, block)
	check(block.get_parent() == root and block.get_node_or_null("Marker") != null, "swapping back (undo) restores the block")
	check(block.get_child_count() == 1 and baked.get_child_count() == 1, "undo leaves the baked body on the baked node, got %d and %d" % [block.get_child_count(), baked.get_child_count()])
	baked.free()
	block.collision = LevelBuild.Collision.NONE
	check(block.get_child_count(true) == 1, "collision none removes the body")
	root.queue_free()
	await process_frame


## The face whose normal points most along direction.
func _face_towards(m: LevelMesh, direction: Vector3) -> int:
	var best := 0
	var best_dot := -2.0
	for f in m.faces.size():
		var d := m.face_normal(f).dot(direction)
		if d > best_dot:
			best_dot = d
			best = f
	return best


## An edge shared by the faces that point most along a and b.
func _edge_between(m: LevelMesh, a: Vector3, b: Vector3) -> Vector2i:
	var fa := _face_towards(m, a)
	var fb := _face_towards(m, b)
	var edges: Dictionary = m.edge_face_map()
	for key: int in edges:
		var users: Array = edges[key]
		if users.has(fa) and users.has(fb):
			return Vector2i(key >> 32, key & 0xFFFFFFFF)
	return Vector2i(-1, -1)
