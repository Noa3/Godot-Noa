extends SceneTree
## Checks of the Spline Kit without a window:
##   godot --headless --path misc/noa/packages/spline_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	test_geometry()
	test_corners_and_caps()
	test_texture_modes()
	test_line_node()
	await test_trail()
	test_sweep()
	await test_spline_mesh()
	await test_ground()
	await test_scatter()
	await test_spline_path()
	await test_junction()
	await test_follower()
	await test_2d()
	test_demo_skid()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func flat_settings(extra := {}) -> Dictionary:
	var s := {"view_aligned": false, "normal": Vector3.UP, "texture_mode": RibbonGeometry.TextureMode.STRETCH}
	s.merge(extra, true)
	return s


func test_geometry() -> void:
	var pts := PackedVector3Array([Vector3(0, 0, 0), Vector3(2, 0, 0), Vector3(4, 0, 0)])
	var widths := PackedFloat32Array([1.0, 1.0, 1.0])
	var colors := PackedColorArray([Color.WHITE, Color.WHITE, Color.WHITE])
	var built := RibbonGeometry.build(pts, widths, colors, flat_settings())
	check(not built.is_empty(), "straight line builds")
	check(is_equal_approx(built["length"], 4.0), "length 4")
	var verts: PackedVector3Array = built["arrays"][Mesh.ARRAY_VERTEX]
	check(verts.size() == 8, "2 segments x 4 vertices, got %d" % verts.size())
	for v in verts:
		check(is_equal_approx(absf(v.z), 0.5), "half width 0.5 at %s" % v)
	# Every triangle faces up (counter-clockwise normal pointing down, Godot's front faces are clockwise).
	var idx: PackedInt32Array = built["arrays"][Mesh.ARRAY_INDEX]
	for t in range(0, idx.size(), 3):
		var n := (verts[idx[t + 1]] - verts[idx[t]]).cross(verts[idx[t + 2]] - verts[idx[t]])
		check(n.y < 0.0, "triangle %d faces the normal side" % (t / 3))
	var uvs: PackedVector2Array = built["arrays"][Mesh.ARRAY_TEX_UV]
	var umax := 0.0
	for uv in uvs:
		umax = maxf(umax, uv.x)
	check(is_equal_approx(umax, 1.0), "stretch ends at u=1")
	# Too few points.
	check(RibbonGeometry.build(PackedVector3Array([Vector3.ZERO]), widths, colors, flat_settings()).is_empty(), "one point is empty")
	check(RibbonGeometry.build(PackedVector3Array([Vector3.ZERO, Vector3.ZERO]), widths, colors, flat_settings()).is_empty(), "two equal points are empty")


func vertex_count(points: PackedVector3Array, extra := {}) -> int:
	var widths := PackedFloat32Array()
	var colors := PackedColorArray()
	for i in points.size():
		widths.push_back(1.0)
		colors.push_back(Color.WHITE)
	var built := RibbonGeometry.build(points, widths, colors, flat_settings(extra))
	return 0 if built.is_empty() else built["vertex_count"]


func test_corners_and_caps() -> void:
	var corner := PackedVector3Array([Vector3(0, 0, 0), Vector3(2, 0, 0), Vector3(2, 0, 2)])
	var sharp := vertex_count(corner)
	var round_corner := vertex_count(corner, {"corner_vertices": 4})
	check(round_corner > sharp, "rounded corners add vertices (%d > %d)" % [round_corner, sharp])
	var capped := vertex_count(corner, {"end_cap_vertices": 4})
	check(capped > sharp, "end caps add vertices")
	# The outside of a right-angle corner is a circle of radius half the width around the corner point.
	var widths := PackedFloat32Array([1.0, 1.0, 1.0])
	var colors := PackedColorArray([Color.WHITE, Color.WHITE, Color.WHITE])
	var built := RibbonGeometry.build(corner, widths, colors, flat_settings({"corner_vertices": 6}))
	var verts: PackedVector3Array = built["arrays"][Mesh.ARRAY_VERTEX]
	# With the arc, no vertex sticks out further than the width from the corner point except the inner miter vertex.
	var outside := 0
	for v in verts:
		if v.distance_to(Vector3(2, 0, 0)) > 0.5 + 1e-4:
			outside += 1
	check(outside > 0 and outside < verts.size(), "only the inner miter vertices are beyond the half width")
	# A closed line has no caps and as many segments as points.
	var square := PackedVector3Array([Vector3(0, 0, 0), Vector3(2, 0, 0), Vector3(2, 0, 2), Vector3(0, 0, 2)])
	var closed := RibbonGeometry.build(square, PackedFloat32Array([1, 1, 1, 1]), PackedColorArray([Color.WHITE, Color.WHITE, Color.WHITE, Color.WHITE]), flat_settings({"loop": true}))
	check(is_equal_approx(closed["length"], 8.0), "closed square has length 8")
	check(closed["vertex_count"] == 16, "closed square: 4 segments x 4 vertices, got %d" % closed["vertex_count"])


func texture_u(points: PackedVector3Array, mode: int, scale := Vector2.ONE) -> PackedFloat32Array:
	var widths := PackedFloat32Array()
	var colors := PackedColorArray()
	for i in points.size():
		widths.push_back(1.0)
		colors.push_back(Color.WHITE)
	var built := RibbonGeometry.build(points, widths, colors, flat_settings({"texture_mode": mode, "texture_scale": scale}))
	var uvs: PackedVector2Array = built["arrays"][Mesh.ARRAY_TEX_UV]
	var result := PackedFloat32Array()
	for i in range(0, uvs.size(), 4):
		result.push_back(uvs[i].x)
		result.push_back(uvs[i + 2].x)
	return result


func test_texture_modes() -> void:
	var pts := PackedVector3Array([Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(4, 0, 0)])
	var stretch := texture_u(pts, RibbonGeometry.TextureMode.STRETCH)
	check(is_equal_approx(stretch[1], 0.25) and is_equal_approx(stretch[3], 1.0), "stretch: u by length %s" % stretch)
	var tile := texture_u(pts, RibbonGeometry.TextureMode.TILE, Vector2(2, 1))
	check(is_equal_approx(tile[1], 2.0) and is_equal_approx(tile[3], 8.0), "tile: u = meters x scale %s" % tile)
	var distribute := texture_u(pts, RibbonGeometry.TextureMode.DISTRIBUTE_PER_SEGMENT)
	check(is_equal_approx(distribute[1], 0.5) and is_equal_approx(distribute[3], 1.0), "distribute: u by index %s" % distribute)
	var repeat := texture_u(pts, RibbonGeometry.TextureMode.REPEAT_PER_SEGMENT, Vector2(3, 1))
	check(is_equal_approx(repeat[0], 0.0) and is_equal_approx(repeat[1], 3.0) and is_equal_approx(repeat[2], 0.0) and is_equal_approx(repeat[3], 3.0), "repeat: every segment 0..scale %s" % repeat)


func test_line_node() -> void:
	var line := RibbonLine3D.new()
	line.alignment = RibbonLine3D.Alignment.TRANSFORM_Z
	root.add_child(line)
	line.positions = PackedVector3Array([Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(2, 1, 0)])
	line.rebuild()
	check(line.get_vertex_count() == 8, "line node builds 8 vertices, got %d" % line.get_vertex_count())
	check(is_equal_approx(line.get_length(), 1.0 + sqrt(2.0)), "line length")
	check(line.mesh.get_surface_count() == 1, "one surface")
	check(line.material_override != null, "default material set")
	line.blend_mode = RibbonLine3D.BlendMode.ADD
	check(line.material_override.shader.resource_path.ends_with("ribbon_add.gdshader"), "add blend uses the add shader")
	line.simplify(0.01)
	check(line.get_position_count() == 3, "simplify keeps a real corner")
	line.positions = PackedVector3Array([Vector3(0, 0, 0), Vector3(1, 0, 0.001), Vector3(2, 0, 0)])
	line.simplify(0.01)
	check(line.get_position_count() == 2, "simplify drops a point on the line")
	var path := Curve3D.new()
	path.add_point(Vector3.ZERO)
	path.add_point(Vector3(10, 0, 0))
	line.set_positions_from_curve(path, 1.0)
	check(line.get_position_count() >= 10, "points from a straight curve: %d" % line.get_position_count())
	line.queue_free()


func test_trail() -> void:
	var mover := Node3D.new()
	root.add_child(mover)
	var trail := RibbonTrail3D.new()
	trail.time = 1.0
	trail.min_vertex_distance = 0.5
	mover.add_child(trail)
	var finished := [false]
	trail.finished.connect(func(): finished[0] = true)
	# Walk 4 meters in 40 steps of 0.1 s.
	for i in 40:
		mover.global_position = Vector3(i * 0.1, 0, 0)
		trail._process(0.1)
	var count := trail.get_point_count()
	check(count >= 2 and count <= 5, "trail keeps about time x speed / distance points, got %d" % count)
	check(trail.get_length() > 0.9 and trail.get_length() < 1.6, "trail is about 1 s x 1 m/s long, got %.2f" % trail.get_length())
	# The head is where the mover is.
	var head: Vector3 = trail._collect_points()[0]
	check(head.is_equal_approx(mover.global_position), "head follows the mover")
	# Stop emitting: the trail shrinks away and reports it.
	trail.emitting = false
	for i in 30:
		trail._process(0.1)
	check(finished[0], "finished is emitted once the trail has gone")
	check(trail.get_length() == 0.0, "no mesh left")
	trail.queue_free()
	mover.queue_free()


func straight_frames(count: int, step: float) -> Array[Transform3D]:
	var frames: Array[Transform3D] = []
	# x right (+Z), y up, -z forward (+X): the frame Curve3D gives for a path along +X.
	var basis := Basis(Vector3(0, 0, 1), Vector3(0, 1, 0), Vector3(-1, 0, 0))
	for i in count:
		frames.push_back(Transform3D(basis, Vector3(i * step, 0, 0)))
	return frames


func faces_follow_normals(surface: SplineSweep.Surface) -> bool:
	for t in range(0, surface.indices.size(), 3):
		var a := surface.indices[t]
		var b := surface.indices[t + 1]
		var c := surface.indices[t + 2]
		var face := (surface.vertices[b] - surface.vertices[a]).cross(surface.vertices[c] - surface.vertices[a])
		var n := surface.normals[a] + surface.normals[b] + surface.normals[c]
		if face.dot(n) >= 0.0:
			return false
	return true


func test_sweep() -> void:
	var frames := straight_frames(5, 1.0)
	var distances := PackedFloat32Array([0, 1, 2, 3, 4])
	var road := SplineProfile.road(6.0, 0.2, 0.3)
	check(road.get_edge_count() == 7, "road has 7 edges")
	check(road.get_surface_count() == 2, "road has 2 surfaces")
	var surfaces := SplineSweep.sweep(road, frames, distances, PackedFloat32Array(), PackedFloat32Array(), {"uv_scale": Vector2(4, 1)})
	check(surfaces.size() == 2, "two surfaces out")
	var top: SplineSweep.Surface = surfaces[0]
	check(top.vertices.size() == 10, "road top: 2 vertices x 5 rings, got %d" % top.vertices.size())
	check(top.indices.size() == 4 * 6, "road top: 4 quads, got %d indices" % top.indices.size())
	check(faces_follow_normals(top), "road top faces follow the normals")
	for n in top.normals:
		check(n.is_equal_approx(Vector3.UP), "road top normal up, got %s" % n)
		break
	var curbs: SplineSweep.Surface = surfaces[1]
	check(curbs.vertices.size() == 6 * 2 * 5, "curbs: 6 edges x 2 x 5 rings, got %d" % curbs.vertices.size())
	check(faces_follow_normals(curbs), "curb faces follow the normals")
	# Left outer face of the road: normal points to the left (-Z here).
	check(curbs.normals[0].is_equal_approx(Vector3(0, 0, -1)), "outer left curb faces left, got %s" % curbs.normals[0])
	# Width: road top spans -3 .. 3 in Z.
	var zmin := 0.0
	var zmax := 0.0
	for v in top.vertices:
		zmin = minf(zmin, v.z)
		zmax = maxf(zmax, v.z)
	check(is_equal_approx(zmin, -3.0) and is_equal_approx(zmax, 3.0), "road top spans 6 m")
	# u runs along the curve: 4 m per repeat -> u of the last ring is 1.
	check(is_equal_approx(top.uvs[top.uvs.size() - 1].x, 1.0), "u at 4 m is 1")
	check(is_equal_approx(top.uvs[0].y, 0.0) and is_equal_approx(top.uvs[1].y, 1.0), "v across the road top is 0..1")

	# Pipe: closed and smooth, outward normals, with end caps.
	var pipe := SplineProfile.pipe(0.5, 8)
	var tube := SplineSweep.sweep(pipe, frames, distances, PackedFloat32Array(), PackedFloat32Array(), {})
	var pipe_surface: SplineSweep.Surface = tube[0]
	var outward := true
	for i in 8 * 2 * 5:
		var v := pipe_surface.vertices[i]
		var radial := Vector3(0, v.y, v.z)
		if radial.length() > 0.1 and radial.normalized().dot(pipe_surface.normals[i]) < 0.7:
			outward = false
	check(outward, "pipe normals point outward")
	check(faces_follow_normals(pipe_surface), "pipe faces follow the normals (caps included)")
	check(pipe_surface.vertices.size() > 8 * 2 * 5, "pipe has caps")
	# Scale along the curve.
	var scaled := SplineSweep.sweep(SplineProfile.flat(2.0), frames, distances, PackedFloat32Array([1, 2, 3, 2, 1]), PackedFloat32Array(), {})
	var widest := 0.0
	for v in (scaled[0] as SplineSweep.Surface).vertices:
		widest = maxf(widest, absf(v.z))
	check(is_equal_approx(widest, 3.0), "width scale 3 gives half width 3")
	# Closed loop adds one ring that joins the first.
	var loop := SplineSweep.sweep(SplineProfile.flat(2.0), frames, distances, PackedFloat32Array(), PackedFloat32Array(), {"closed_loop": true})
	check((loop[0] as SplineSweep.Surface).vertices.size() == 12, "closed loop: 6 rings")


func test_spline_mesh() -> void:
	var path := Path3D.new()
	path.curve = Curve3D.new()
	path.curve.add_point(Vector3(0, 0, 0))
	path.curve.add_point(Vector3(20, 0, 0))
	root.add_child(path)
	var road := SplineMesh3D.new()
	road.profile = SplineProfile.road()
	path.add_child(road)
	road.rebuild()
	check(is_equal_approx(road.get_curve_length(), 20.0), "curve length 20")
	check(road.mesh.get_surface_count() == 2, "road mesh has 2 surfaces")
	check(road.get_triangle_count() == 20 * 2 * 7, "triangles: 20 segments x 7 edges x 2, got %d" % road.get_triangle_count())
	road.materials = [StandardMaterial3D.new(), null]
	road.rebuild()
	check(road.mesh.surface_get_material(0) != null and road.mesh.surface_get_material(1) == null, "materials by surface number")
	# Changing the curve rebuilds.
	path.curve.add_point(Vector3(20, 0, 20))
	road.rebuild()
	check(is_equal_approx(road.get_curve_length(), 40.0), "length 40 after adding a point")
	# A coarser step makes fewer triangles.
	var before := road.get_triangle_count()
	road.segment_length = 4.0
	road.rebuild()
	check(road.get_triangle_count() < before / 2, "segment length 4 has fewer triangles")
	# Partial range.
	road.segment_length = 1.0
	road.range_end = 0.5
	road.rebuild()
	var half_count := road.get_triangle_count()
	road.range_end = 1.0
	road.rebuild()
	check(half_count < road.get_triangle_count(), "half the range has fewer triangles")
	# Sections with LOD and collision.
	road.section_length = 10.0
	road.lod_distance = 30.0
	road.generate_collision = true
	road.rebuild()
	check(road.get_section_count() == 4, "40 m in 10 m sections = 4, got %d" % road.get_section_count())
	var internals := road.get_children(true)
	var sections := 0
	var bodies := 0
	for c in internals:
		if c.name.begins_with("SplineSection"):
			sections += 1
		elif c.name.begins_with("SplineBody"):
			bodies += 1
	check(sections == 5, "4 fine sections + 1 coarse chunk = 5 mesh nodes, got %d" % sections)
	check(road.get_lod_chunk_count() == 1, "one coarse chunk for 40 m")
	check(bodies == 4, "4 collision bodies, got %d" % bodies)
	check(road.mesh.get_surface_count() == 0, "own mesh is empty with sections")
	check(road.bake_mesh().get_surface_count() == 2, "bake_mesh gives the whole road")
	# Detail levels follow the camera: near = fine, far = one coarse chunk.
	road.update_lod(road.to_global(Vector3(0, 1, 0)))
	check(road.get_coarse_chunk_count() == 0, "camera near the road keeps fine sections")
	road.update_lod(road.to_global(Vector3(0, 1, 500)))
	check(road.get_coarse_chunk_count() == 1, "camera far away shows the coarse chunk")
	var visible_fine := 0
	var visible_coarse := 0
	for c in road.get_children(true):
		if c.name.begins_with("SplineSection") and c.visible:
			if str(c.name).ends_with("B"):
				visible_coarse += 1
			else:
				visible_fine += 1
	check(visible_fine == 0 and visible_coarse == 1, "far: 1 draw node instead of 4, got %d/%d" % [visible_fine, visible_coarse])
	# Automatic sections: a long road is cut by itself, a short one is not.
	var long_path := Path3D.new()
	long_path.curve = Curve3D.new()
	for i in 21:
		long_path.curve.add_point(Vector3(0, 0, -i * 100.0))
	root.add_child(long_path)
	var long_road := SplineMesh3D.new()
	long_road.profile = SplineProfile.road(6.0, 0.1, 0.3)
	long_road.segment_length = 2.0
	long_path.add_child(long_road)
	long_road.rebuild()
	check(long_road.get_section_count() == 40, "2 km automatic = 40 sections of 50 m, got %d" % long_road.get_section_count())
	check(long_road.get_lod_chunk_count() == 5, "2 km automatic = 5 chunks of 400 m, got %d" % long_road.get_lod_chunk_count())
	long_road.update_lod(long_road.to_global(Vector3(0, 2, 10)))
	var draw_nodes := 0
	for c in long_road.get_children(true):
		if c.name.begins_with("SplineSection") and c.visible:
			draw_nodes += 1
	check(draw_nodes < 15, "near the start only a few mesh nodes are drawn, got %d" % draw_nodes)
	long_road.auto_detail = false
	long_road.rebuild()
	check(long_road.get_section_count() == 1, "without auto_detail 0 means one mesh")
	long_path.queue_free()
	# Closed curve.
	var ring := Path3D.new()
	ring.curve = Curve3D.new()
	for a in 8:
		var angle := TAU * a / 8.0
		var p := Vector3(cos(angle), 0, sin(angle)) * 10.0
		var tangent := Vector3(-sin(angle), 0, cos(angle)) * 10.0 * 0.5523
		ring.curve.add_point(p, -tangent * 0.7, tangent * 0.7)
	ring.curve.closed = true
	root.add_child(ring)
	var rim := SplineMesh3D.new()
	rim.profile = SplineProfile.box(0.2, 0.2, true)
	rim.segment_length = 0.5
	ring.add_child(rim)
	rim.rebuild()
	check(rim.get_curve_length() > 55.0 and rim.get_curve_length() < 70.0, "ring length about 2 pi r, got %.1f" % rim.get_curve_length())
	check(rim.mesh.get_surface_count() == 1, "closed ring is one surface (no caps)")
	path.queue_free()
	ring.queue_free()


class FakeGround:
	extends Node
	## y = 0.1 x + a bump: a stand-in for BBTerrain.
	func get_height_at(world: Vector3) -> float:
		return world.x * 0.1 + 0.5 * sin(world.z * 0.5)


func line_path(points: Array, closed := false) -> Path3D:
	var path := Path3D.new()
	path.curve = Curve3D.new()
	for p in points:
		path.curve.add_point(p)
	path.curve.closed = closed
	root.add_child(path)
	return path


func test_ground() -> void:
	var fake := FakeGround.new()
	fake.name = "FakeGround"
	root.add_child(fake)
	var path := line_path([Vector3(0, 0, 0), Vector3(20, 0, 0), Vector3(40, 0, 6)])
	var road := SplineMesh3D.new()
	road.profile = SplineProfile.road(6.0, 0.1, 0.3, 2.0)
	check(road.profile.get_edge_count() == 9, "road with shoulder has 9 edges")
	check(road.profile.get_surface_count() == 3, "road with shoulder has 3 surfaces")
	road.ground_mode = SplineGround.Mode.METHOD
	road.ground_node = NodePath("/root/FakeGround")
	road.ground_smoothing = 0.0
	road.ground_offset = 0.0
	road.segment_length = 1.0
	path.add_child(road)
	road.rebuild()
	check(road.mesh.get_surface_count() == 3, "three surfaces with shoulder")
	# The center line of the driving surface follows the ground.
	var top: Array = road.mesh.surface_get_arrays(0)
	var vertices: PackedVector3Array = top[Mesh.ARRAY_VERTEX]
	var worst := 0.0
	for v in vertices:
		var ground_y := v.x * 0.1 + 0.5 * sin(v.z * 0.5)
		# the road top is flat across, so compare with the ground at the center line: its height at the same x, z of the center.
		worst = maxf(worst, absf(v.y - (v.x * 0.1 + 0.5 * sin(v.z * 0.5))))
	check(worst < 3.0, "road top is near the ground (worst %.2f)" % worst)
	# The shoulder's outer vertices lie on the ground (offset -0.03).
	var shoulder: Array = road.mesh.surface_get_arrays(2)
	var sv: PackedVector3Array = shoulder[Mesh.ARRAY_VERTEX]
	var touching := 0
	for v in sv:
		if absf(v.y - (v.x * 0.1 + 0.5 * sin(v.z * 0.5) - 0.03)) < 0.001:
			touching += 1
	check(touching >= sv.size() / 2, "half of the shoulder's vertices are on the ground, got %d of %d" % [touching, sv.size()])
	# Normals of shoulder edges are unit length and point upward.
	var normals: PackedVector3Array = shoulder[Mesh.ARRAY_NORMAL]
	var up_ok := true
	for n in normals:
		if absf(n.length() - 1.0) > 0.01 or n.y < 0.3:
			up_ok = false
	check(up_ok, "shoulder normals point up")
	# Without a ground the road is flat on the curve.
	road.ground_mode = SplineGround.Mode.NONE
	road.rebuild()
	var flat_top: Array = road.mesh.surface_get_arrays(0)
	var flat_v: PackedVector3Array = flat_top[Mesh.ARRAY_VERTEX]
	check(absf(flat_v[0].y) < 0.001, "no ground: road stays at the curve height")
	path.queue_free()
	fake.queue_free()


func make_post() -> SplinePiece:
	var piece := SplinePiece.new()
	piece.mesh = BoxMesh.new()
	return piece


func test_scatter() -> void:
	var path := line_path([Vector3(0, 0, 0), Vector3(20, 0, 0)])
	var scatter := SplineScatter3D.new()
	scatter.body = make_post()
	scatter.spacing = 2.5
	path.add_child(scatter)
	scatter.rebuild()
	check(scatter.get_object_count() == 9, "20 m / 2.5 m = 9 posts, got %d" % scatter.get_object_count())
	var plan := scatter.get_plan()
	check((plan[0]["transform"] as Transform3D).origin.is_equal_approx(Vector3.ZERO), "first post at the start")
	check((plan[8]["transform"] as Transform3D).origin.distance_to(Vector3(20, 0, 0)) < 0.01, "last post on the end")
	# Uneven spacing is made even: 21 m / 2.5 = 8.4 -> 8 steps of 2.625.
	scatter.spacing = 3.0
	scatter.rebuild()
	check(scatter.get_object_count() == 8, "20 m / 3 m rounds to 7 steps = 8 posts, got %d" % scatter.get_object_count())
	scatter.even_spacing = false
	scatter.rebuild()
	check(scatter.get_object_count() == 7, "uneven: 0, 3 ... 18 = 7 posts, got %d" % scatter.get_object_count())
	scatter.even_spacing = true
	scatter.spacing = 2.5
	# Both sides, lateral offset.
	scatter.side = SplineScatter3D.Side.BOTH
	scatter.lateral_offset = 3.0
	scatter.rebuild()
	check(scatter.get_object_count() == 18, "both sides doubles, got %d" % scatter.get_object_count())
	var zs := []
	for entry in scatter.get_plan():
		zs.push_back(snappedf((entry["transform"] as Transform3D).origin.z, 0.01))
	check(zs.has(3.0) and zs.has(-3.0), "posts at +-3 m to the side %s" % [zs.slice(0, 3)])
	# Start and end pieces replace the first and last body piece.
	scatter.side = SplineScatter3D.Side.CENTER
	scatter.start_piece = make_post()
	scatter.end_piece = make_post()
	scatter.rebuild()
	check(scatter.get_object_count() == 9, "start and end replace, still 9, got %d" % scatter.get_object_count())
	var roles := {}
	for entry in scatter.get_plan():
		roles[entry["role"]] = roles.get(entry["role"], 0) + 1
	check(roles.get(&"start", 0) == 1 and roles.get(&"end", 0) == 1 and roles.get(&"body", 0) == 7, "roles %s" % [roles])
	# Seeded randomness repeats.
	scatter.random_yaw_degrees = 45.0
	scatter.scale_min = 0.8
	scatter.scale_max = 1.2
	scatter.rebuild()
	var first := (scatter.get_plan()[1]["transform"] as Transform3D)
	scatter.rebuild()
	check((scatter.get_plan()[1]["transform"] as Transform3D).is_equal_approx(first), "same seed, same result")
	scatter.seed = 99
	scatter.rebuild()
	check(not (scatter.get_plan()[1]["transform"] as Transform3D).is_equal_approx(first), "other seed, other result")
	scatter.random_yaw_degrees = 0.0
	scatter.scale_min = 1.0
	scatter.scale_max = 1.0
	# MultiMesh nodes: one per piece and section.
	scatter.section_length = 8.0
	scatter.rebuild()
	var multis := 0
	var instances := 0
	for c in scatter.get_children(true):
		if c is MultiMeshInstance3D:
			multis += 1
			instances += c.multimesh.instance_count
	check(multis >= 3 and instances == 9, "sections split the MultiMesh (%d nodes, %d instances)" % [multis, instances])
	# Scene pieces become nodes.
	var scene := PackedScene.new()
	var lamp := Node3D.new()
	lamp.name = "Lamp"
	scene.pack(lamp)
	lamp.free()
	scatter.body.scene = scene
	scatter.start_piece = null
	scatter.end_piece = null
	scatter.rebuild()
	var lamps := 0
	for c in scatter.get_children(true):
		if c.name.begins_with("SplineScatterbody"):
			lamps += 1
	check(lamps == 9, "scene pieces are instanced, got %d" % lamps)
	path.queue_free()

	# Corners: an L-shaped path.
	var bent := line_path([Vector3(0, 0, 0), Vector3(10, 0, 0), Vector3(10, 0, 10)])
	var corner_scatter := SplineScatter3D.new()
	corner_scatter.body = make_post()
	corner_scatter.corner_piece = make_post()
	corner_scatter.spacing = 2.5
	corner_scatter.corner_clearance = 1.0
	bent.add_child(corner_scatter)
	corner_scatter.rebuild()
	var corners := 0
	var corner_at := Vector3.ZERO
	for entry in corner_scatter.get_plan():
		if entry["role"] == &"corner":
			corners += 1
			corner_at = (entry["transform"] as Transform3D).origin
	check(corners == 1, "one corner piece, got %d" % corners)
	check(corner_at.distance_to(Vector3(10, 0, 0)) < 0.6, "corner piece at the corner, got %s" % corner_at)
	check(corner_scatter.get_object_count() == 9, "posts 0..20 every 2.5 (9) with the corner one replaced by the piece (stays 9), got %d" % corner_scatter.get_object_count())
	bent.queue_free()

	# Ground: posts stand on the ground.
	var fake := FakeGround.new()
	fake.name = "FakeGround2"
	root.add_child(fake)
	var ground_path := line_path([Vector3(0, 0, 0), Vector3(20, 0, 0)])
	var grounded := SplineScatter3D.new()
	grounded.body = make_post()
	grounded.ground_mode = SplineGround.Mode.METHOD
	grounded.ground_node = NodePath("/root/FakeGround2")
	grounded.height_offset = 0.5
	ground_path.add_child(grounded)
	grounded.rebuild()
	var on_ground := true
	for entry in grounded.get_plan():
		var o: Vector3 = (entry["transform"] as Transform3D).origin
		if absf(o.y - (o.x * 0.1 + 0.5 * sin(o.z * 0.5) + 0.5)) > 0.001:
			on_ground = false
	check(on_ground, "posts stand on the ground plus the height offset")
	ground_path.queue_free()
	fake.queue_free()


func test_spline_path() -> void:
	var root := Node3D.new()
	get_root().add_child(root)
	var sp := SplinePath3D.new()
	sp.curve = Curve3D.new()
	root.add_child(sp)
	await process_frame
	for p in [Vector3(0, 0, 0), Vector3(10, 0, 5), Vector3(20, 0, 0), Vector3(30, 0, 5)]:
		sp.curve.add_point(p)
	check(sp.point_modes.size() == 4 and sp.point_widths.size() == 4, "per-point arrays follow added points, got %d/%d" % [sp.point_modes.size(), sp.point_widths.size()])
	check(sp.get_point_mode(1) == SplinePath3D.TangentMode.SMOOTH, "new points are Smooth")
	check(sp.curve.get_point_out(1).length() > 1.0 and sp.curve.get_point_in(1).is_equal_approx(-sp.curve.get_point_out(1)), "smooth point has mirrored handles")
	check(absf(sp.curve.get_point_out(1).normalized().dot(Vector3(1, 0, 0)) - 1.0) < 0.001, "smooth tangent points from the previous to the next point")
	# Linear
	sp.set_point_mode(1, SplinePath3D.TangentMode.LINEAR)
	check(sp.curve.get_point_in(1) == Vector3.ZERO and sp.curve.get_point_out(1) == Vector3.ZERO, "linear point has no handles")
	sp.set_point_mode(1, SplinePath3D.TangentMode.SMOOTH)
	# Widths and inserting/removing points through Godot's own curve API.
	for i in 4:
		sp.set_point_width(i, float(i + 1))
	sp.curve.add_point(Vector3(15, 0, 4), Vector3.ZERO, Vector3.ZERO, 2)
	check(sp.point_modes.size() == 5 and is_equal_approx(sp.point_widths[2], 2.5) and is_equal_approx(sp.point_widths[3], 3.0), "inserting a point inserts its data in the right place, widths %s" % str(sp.point_widths))
	sp.curve.remove_point(2)
	check(sp.point_widths == PackedFloat32Array([1, 2, 3, 4]), "removing a point removes its data, widths %s" % str(sp.point_widths))
	# Mirrored and aligned
	sp.point_modes[1] = SplinePath3D.TangentMode.MIRRORED
	sp.curve.set_point_out(1, Vector3(3, 1, 2))
	check(sp.curve.get_point_in(1).is_equal_approx(Vector3(-3, -1, -2)), "mirrored: in handle follows out handle")
	sp.set_point_mode(1, SplinePath3D.TangentMode.ALIGNED)
	sp.curve.set_point_in(1, Vector3(-6, 0, 0))
	var out1 := sp.curve.get_point_out(1)
	check(is_equal_approx(out1.length(), Vector3(3, 1, 2).length()) and out1.normalized().is_equal_approx(Vector3(1, 0, 0)), "aligned: out handle keeps its length and turns opposite")
	sp.set_all_modes(SplinePath3D.TangentMode.SMOOTH)
	# Width along the curve
	sp.point_widths = PackedFloat32Array([1, 1, 3, 3])
	check(is_equal_approx(sp.get_width_scale(0.0), 1.0) and is_equal_approx(sp.get_width_scale(sp.curve.get_baked_length()), 3.0), "width at the ends")
	var mid := sp.get_width_scale(sp.curve.get_baked_length() * 0.5)
	check(mid > 1.3 and mid < 2.7, "width in the middle is between, got %.2f" % mid)
	sp.point_widths = PackedFloat32Array([1, 2, 3, 4])
	# Insert without changing the shape
	var before := PackedVector3Array()
	for i in 21:
		before.push_back(sp.curve.sample_baked(sp.curve.get_baked_length() * i / 20.0))
	var length_before := sp.curve.get_baked_length()
	var at := sp.insert_point_at_offset(length_before * 0.4)
	check(sp.curve.point_count == 5 and at >= 1 and at <= 3, "insert_point_at_offset adds one point, index %d" % at)
	check(absf(sp.curve.get_baked_length() - length_before) < 0.2, "insert keeps the length, %.3f vs %.3f" % [sp.curve.get_baked_length(), length_before])
	var worst := 0.0
	for i in 21:
		var q := sp.curve.sample_baked(sp.curve.get_baked_length() * i / 20.0)
		worst = maxf(worst, q.distance_to(before[i]))
	check(worst < 0.3, "insert keeps the shape, worst %.3f" % worst)
	check(sp.point_widths[at] > sp.point_widths[at - 1] and sp.point_widths[at] < sp.point_widths[at + 1], "inserted width lies between its neighbors")
	# Subdivide, reverse, snapshot
	sp.subdivide()
	check(sp.curve.point_count == 9 and sp.point_modes.size() == 9, "subdivide doubles the segments, got %d" % sp.curve.point_count)
	var first := sp.curve.get_point_position(0)
	var last := sp.curve.get_point_position(sp.curve.point_count - 1)
	var snap := sp.snapshot()
	sp.reverse()
	check(sp.curve.get_point_position(0).is_equal_approx(last) and sp.curve.get_point_position(8).is_equal_approx(first), "reverse swaps the ends")
	check(is_equal_approx(sp.point_widths[0], snap["widths"][8]), "reverse swaps the widths")
	sp.restore(snap)
	check(sp.curve.get_point_position(0).is_equal_approx(first) and sp.point_widths == snap["widths"], "restore puts the snapshot back")
	# Grid
	var grid := SplinePath3D.new()
	grid.curve = Curve3D.new()
	grid.snap_grid = 1.0
	root.add_child(grid)
	await process_frame
	grid.curve.add_point(Vector3(0, 0, 0))
	grid.curve.add_point(Vector3(5, 0, 0))
	grid.curve.set_point_position(1, Vector3(5.3, 0.2, 2.7))
	check(grid.curve.get_point_position(1).is_equal_approx(Vector3(5, 0, 3)), "grid snapping, got %s" % str(grid.curve.get_point_position(1)))
	# Ground
	var terrain := FakeGround.new()
	root.add_child(terrain)
	var grounded := SplinePath3D.new()
	grounded.curve = Curve3D.new()
	root.add_child(grounded)
	grounded.snap_to_ground = true
	grounded.ground_mode = SplineGround.Mode.METHOD
	grounded.ground_node = grounded.get_path_to(terrain)
	grounded.ground_offset = 0.5
	await process_frame
	grounded.curve.add_point(Vector3(0, 9, 0))
	grounded.curve.add_point(Vector3(10, 9, 0))
	grounded.curve.set_point_position(1, Vector3(20, 7, 4))
	var expected := terrain.get_height_at(Vector3(20, 7, 4)) + 0.5
	check(absf(grounded.curve.get_point_position(1).y - expected) < 0.001, "moved point snaps to the ground, y %.3f vs %.3f" % [grounded.curve.get_point_position(1).y, expected])
	grounded.curve.set_point_position(0, Vector3(0, 30, 0))
	grounded.snap_all_to_ground()
	check(absf(grounded.curve.get_point_position(0).y - (terrain.get_height_at(Vector3.ZERO) + 0.5)) < 0.001, "snap_all_to_ground")
	# The mesh follows the per-point width.
	var wide := SplinePath3D.new()
	wide.curve = Curve3D.new()
	root.add_child(wide)
	await process_frame
	wide.curve.add_point(Vector3(0, 0, 0))
	wide.curve.add_point(Vector3(0, 0, -40))
	wide.set_all_modes(SplinePath3D.TangentMode.LINEAR)
	var strip := SplineMesh3D.new()
	strip.profile = SplineProfile.flat(2.0)
	strip.segment_length = 2.0
	wide.add_child(strip)
	strip.rebuild()
	var narrow_box := strip.mesh.get_aabb().size.x
	wide.set_point_width(1, 3.0)
	strip.rebuild()
	var wide_box := strip.mesh.get_aabb().size.x
	check(absf(narrow_box - 2.0) < 0.01 and absf(wide_box - 6.0) < 0.05, "mesh width follows point width: %.2f -> %.2f" % [narrow_box, wide_box])
	root.queue_free()


func test_junction() -> void:
	var root := Node3D.new()
	get_root().add_child(root)
	var roads: Array[SplinePath3D] = []
	# Three roads end around the origin: west, east and south.
	var ends := [Vector3(-9, 0, 0.5), Vector3(8, 0, -0.5), Vector3(1.0, 0, 10)]
	var starts := [Vector3(-60, 0, 0), Vector3(60, 0, 0), Vector3(0, 0, 70)]
	for i in 3:
		var sp := SplinePath3D.new()
		sp.curve = Curve3D.new()
		root.add_child(sp)
		sp.curve.add_point(starts[i])
		sp.curve.add_point(ends[i])
		roads.append(sp)
	var junction := SplineJunction3D.new()
	junction.width = 6.0
	root.add_child(junction)
	await process_frame
	for sp in roads:
		junction.connections.append(junction.get_path_to(sp))
	junction.connections = junction.connections
	junction.rebuild()
	check(junction.get_mouth_count() == 3, "three mouths, got %d" % junction.get_mouth_count())
	check(junction.get_triangle_count() >= 3 * 8, "junction has triangles, got %d" % junction.get_triangle_count())
	var mesh: ArrayMesh = junction.get_child(0, true).mesh
	var arrays := mesh.surface_get_arrays(0)
	var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var idx: PackedInt32Array = arrays[Mesh.ARRAY_INDEX]
	var up_faces := 0
	var area := 0.0
	for t in idx.size() / 3:
		var p0 := verts[idx[t * 3]]
		var p1 := verts[idx[t * 3 + 1]]
		var p2 := verts[idx[t * 3 + 2]]
		var n := (p2 - p0).cross(p1 - p0)
		if n.y > 0.0:
			up_faces += 1
		area += absf(n.y) * 0.5
	check(up_faces == idx.size() / 3, "all junction faces point up (%d of %d)" % [up_faces, idx.size() / 3])
	check(area > 40.0 and area < 400.0, "junction area is sensible, got %.1f" % area)
	var box := mesh.get_aabb()
	check(box.grow(0.1).has_point(Vector3(-9, 0, 3.5)) or box.grow(0.5).has_point(Vector3(-9, 0, -2.5)), "the west mouth corner lies in the junction")
	# Moving a road rebuilds the junction.
	var tri_before := junction.get_triangle_count()
	junction.mouth_distance = 5.0
	junction.snap_paths()
	for i in 3:
		var end_point := roads[i].curve.get_point_position(1)
		check(absf(end_point.length() - 5.0) < 0.05, "snap_paths puts road %d at 5 m, got %.2f" % [i, end_point.length()])
		# The curve arrives radially: the handle on the road side points away from the node.
		var handle := roads[i].curve.get_point_in(1)
		check(handle.normalized().dot(end_point.normalized()) > 0.99, "snapped road %d arrives straight" % i)
	check(roads[0].get_point_mode(1) == SplinePath3D.TangentMode.ALIGNED, "snapped end is an aligned point")
	# Curbs and shoulders continue round the corners when a road has a road profile.
	var road_mesh := SplineMesh3D.new()
	road_mesh.profile = SplineProfile.road(6.0, 0.15, 0.3, 2.0)
	roads[0].add_child(road_mesh)
	junction.rebuild()
	var edge: MeshInstance3D = null
	for c in junction.get_children(true):
		if c.name == "SplineJunctionEdge":
			edge = c
	check(edge != null and edge.mesh != null and edge.mesh.get_surface_count() == 2, "junction has curb and shoulder surfaces")
	if edge != null and edge.mesh != null:
		check(edge.mesh.get_aabb().size.y > 0.1, "curb stands up, height %.2f" % edge.mesh.get_aabb().size.y)
	road_mesh.queue_free()
	# A plain Path3D works too, and a two-road junction is a bend or a straight piece.
	var plain := Path3D.new()
	plain.curve = Curve3D.new()
	plain.curve.add_point(Vector3(0, 0, -50))
	plain.curve.add_point(Vector3(0, 0, -5))
	root.add_child(plain)
	var two := SplineJunction3D.new()
	root.add_child(two)
	await process_frame
	two.connections = [two.get_path_to(plain), two.get_path_to(roads[2])]
	two.rebuild()
	check(two.get_mouth_count() == 2 and two.get_triangle_count() > 0, "two roads make a joint")
	root.queue_free()


func straight_path(length: float) -> Path3D:
	var p := Path3D.new()
	p.curve = Curve3D.new()
	p.curve.add_point(Vector3.ZERO)
	p.curve.add_point(Vector3(0, 0, -length))
	return p


func test_follower() -> void:
	var root := Node3D.new()
	get_root().add_child(root)
	var path := straight_path(100.0)
	root.add_child(path)
	var f := SplineFollower3D.new()
	f.speed = 10.0
	f.autoplay = false
	path.add_child(f)
	await process_frame
	for i in 4:
		f.advance(0.5)
	check(absf(f.distance - 20.0) < 0.01, "distance after 2 s at 10 m/s, got %.3f" % f.distance)
	check(f.global_position.is_equal_approx(Vector3(0, 0, -20)), "node sits on the curve, got %s" % str(f.global_position))
	check((-f.global_transform.basis.z).is_equal_approx(Vector3(0, 0, -1)), "node looks along the curve")
	check(absf(f.get_progress() - 0.2) < 0.001 and absf(f.get_remaining() - 80.0) < 0.01, "progress and remaining")
	# Even speed on a curve: equal distances in equal times.
	var arc := Path3D.new()
	arc.curve = Curve3D.new()
	arc.curve.add_point(Vector3(0, 0, 0), Vector3.ZERO, Vector3(0, 0, -20))
	arc.curve.add_point(Vector3(30, 0, -30), Vector3(-10, 0, 0), Vector3.ZERO)
	root.add_child(arc)
	var g := SplineFollower3D.new()
	g.speed = 6.0
	g.autoplay = false
	arc.add_child(g)
	await process_frame
	var last := g.global_position
	var worst := 0.0
	var best := 100.0
	for i in 20:
		g.advance(0.1)
		var step := g.global_position.distance_to(last)
		worst = maxf(worst, step)
		best = minf(best, step)
		last = g.global_position
	check(worst < 0.62 and best > 0.55, "even speed on a curve, steps %.3f..%.3f for 0.6" % [best, worst])
	# End behaviors.
	var ends := {"reached": 0, "looped": 0}
	f.reached_end.connect(func(): ends["reached"] += 1)
	f.looped.connect(func(): ends["looped"] += 1)
	f.distance = 95.0
	f.play()
	f.advance(1.0)
	check(f.distance == 100.0 and ends["reached"] == 1 and not f.is_playing(), "stop at the end, signal once")
	f.loop_mode = SplineFollower3D.LoopMode.LOOP
	f.distance = 95.0
	f.play()
	f.advance(1.0)
	check(absf(f.distance - 5.0) < 0.01 and ends["looped"] == 1, "loop wraps, got %.2f" % f.distance)
	f.loop_mode = SplineFollower3D.LoopMode.PING_PONG
	f.distance = 95.0
	f.advance(1.0)
	check(absf(f.distance - 95.0) < 0.01, "ping-pong bounces back to 95, got %.2f" % f.distance)
	f.advance(1.0)
	check(f.distance < 90.0 and f.get_current_speed() < 0.0, "ping-pong moves backwards afterwards")
	f.loop_mode = SplineFollower3D.LoopMode.STOP
	# Ramp and speed curve.
	var h := SplineFollower3D.new()
	h.autoplay = false
	h.speed = 10.0
	h.acceleration = 5.0
	path.add_child(h)
	await process_frame
	h.advance(1.0)
	check(absf(h.get_current_speed() - 5.0) < 0.001 and absf(h.distance - 5.0) < 0.001, "acceleration ramps the speed")
	h.distance = 0.0
	h.acceleration = 0.0
	h.speed_curve = Curve.new()
	h.speed_curve.add_point(Vector2(0, 0.5))
	h.speed_curve.add_point(Vector2(1, 0.5))
	h.advance(1.0)
	check(absf(h.distance - 5.0) < 0.05, "speed curve halves the speed, got %.2f" % h.distance)
	# Nearest point.
	var nearest := h.get_nearest_distance(Vector3(3, 0, -40))
	check(absf(nearest - 40.0) < 0.5, "nearest point at 40 m, got %.2f" % nearest)
	h.snap_to_nearest(Vector3(2, 0, -70))
	check(absf(h.distance - 70.0) < 0.5, "snap to nearest")
	# Offsets.
	h.lateral_offset = 2.0
	h.height_offset = 1.0
	h.distance = 10.0
	check(h.global_position.distance_to(Vector3(2, 1, -10)) < 0.01, "lateral and height offset, got %s" % str(h.global_position))
	# A growing curve: the follower waits at the end and moves on.
	var short_path := straight_path(10.0)
	root.add_child(short_path)
	var w := SplineFollower3D.new()
	w.autoplay = false
	w.speed = 5.0
	w.wait_for_growth = true
	short_path.add_child(w)
	await process_frame
	w.play()
	w.advance(3.0)
	check(w.distance == 10.0 and w.is_playing(), "waits at the end")
	short_path.curve.add_point(Vector3(0, 0, -40))
	w.advance(2.0)
	check(absf(w.distance - 20.0) < 0.05, "moves on when the curve grew, got %.2f" % w.distance)
	# Growing and trimming a SplinePath3D.
	var snake := SplinePath3D.new()
	snake.curve = Curve3D.new()
	root.add_child(snake)
	await process_frame
	var added := 0
	for i in 20:
		if snake.append_point(Vector3(0, 0, -i * 0.5), 2.0) >= 0:
			added += 1
	check(added == 5 and snake.curve.point_count == 5, "append_point honors the minimum distance, added %d" % added)
	var removed := snake.trim_start(5.0)
	check(removed >= 1 and snake.curve.point_count >= 2 and snake.point_modes.size() == snake.curve.point_count, "trim_start drops old points, removed %d" % removed)
	root.queue_free()


func test_2d() -> void:
	var root := Node2D.new()
	get_root().add_child(root)
	var sp := SplinePath2D.new()
	sp.curve = Curve2D.new()
	root.add_child(sp)
	await process_frame
	for p in [Vector2(0, 0), Vector2(100, 50), Vector2(200, 0), Vector2(300, 50)]:
		sp.curve.add_point(p)
	check(sp.point_modes.size() == 4 and sp.point_widths.size() == 4, "2D: per-point arrays follow added points")
	check(sp.curve.get_point_out(1).length() > 1.0 and sp.curve.get_point_in(1).is_equal_approx(-sp.curve.get_point_out(1)), "2D: smooth point has mirrored handles")
	sp.set_point_mode(1, SplinePath2D.TangentMode.LINEAR)
	check(sp.curve.get_point_in(1) == Vector2.ZERO and sp.curve.get_point_out(1) == Vector2.ZERO, "2D: linear point has no handles")
	sp.set_point_mode(1, SplinePath2D.TangentMode.SMOOTH)
	for i in 4:
		sp.set_point_width(i, float(i + 1))
	sp.curve.add_point(Vector2(150, 40), Vector2.ZERO, Vector2.ZERO, 2)
	check(sp.point_modes.size() == 5 and is_equal_approx(sp.point_widths[2], 2.5), "2D: inserting a point inserts its data, widths %s" % str(sp.point_widths))
	sp.curve.remove_point(2)
	check(sp.point_widths == PackedFloat32Array([1, 2, 3, 4]), "2D: removing a point removes its data")
	var snap := sp.snapshot()
	var before := sp.curve.point_count
	sp.subdivide()
	check(sp.curve.point_count == before * 2 - 1 and sp.point_widths.size() == sp.curve.point_count, "2D: subdivide")
	sp.restore(snap)
	check(sp.curve.point_count == before and sp.point_widths == PackedFloat32Array([1, 2, 3, 4]), "2D: restore")
	var first := sp.curve.get_point_position(0)
	sp.reverse()
	check(sp.curve.get_point_position(sp.curve.point_count - 1).is_equal_approx(first) and is_equal_approx(sp.point_widths[0], 4.0), "2D: reverse")
	sp.reverse()
	# append / trim
	var n := sp.curve.point_count
	sp.append_point(Vector2(400, 0), 5.0)
	check(sp.curve.point_count == n + 1 and sp.point_modes.size() == n + 1, "2D: append_point")
	sp.trim_start(50.0)
	check(sp.point_modes.size() == sp.curve.point_count, "2D: trim_start keeps arrays in step")
	# SplineLine2D
	var line := SplineLine2D.new()
	line.width = 10.0
	line.segment_length = 10.0
	sp.add_child(line)
	await process_frame
	check(line.points.size() > 10, "2D: line has points, got %d" % line.points.size())
	check(line.width_curve != null and line.width_curve.sample_baked(1.0) > line.width_curve.sample_baked(0.0), "2D: line width follows point widths")
	var before_points := line.points.size()
	sp.append_point(Vector2(500, 60), 5.0)
	await process_frame
	await process_frame
	check(line.points.size() > before_points, "2D: line follows a growing curve")
	# SplineFollower2D
	var plain := Path2D.new()
	plain.curve = Curve2D.new()
	plain.curve.add_point(Vector2(0, 0))
	plain.curve.add_point(Vector2(100, 0))
	root.add_child(plain)
	var f := SplineFollower2D.new()
	f.speed = 10.0
	f.autoplay = false
	plain.add_child(f)
	await process_frame
	for i in 4:
		f.advance(0.5)
	check(absf(f.distance - 20.0) < 0.01 and f.global_position.distance_to(Vector2(20, 0)) < 0.3, "2D: follower moved 20 px, at %s" % str(f.global_position))
	check(absf(f.global_rotation) < 0.001, "2D: follower faces along the curve")
	f.speed = 1000.0
	var reached := [false]
	f.reached_end.connect(func(): reached[0] = true)
	f.advance(1.0)
	check(reached[0] and absf(f.distance - 100.0) < 0.01, "2D: follower stops at the end and signals")
	f.loop_mode = SplineFollower2D.LoopMode.LOOP
	f.play()
	f.distance = 95.0
	f.advance(0.01)
	check(f.distance < 20.0, "2D: follower loops")
	f.lateral_offset = 7.0
	check(f.get_frame_at(10.0).origin.distance_to(Vector2(10, 7)) < 0.5, "2D: lateral offset is right of travel, got %s" % str(f.get_frame_at(10.0).origin))
	check(absf(f.get_nearest_distance(Vector2(40, 30)) - 40.0) < 0.5, "2D: nearest distance")
	# Scatter
	var piece := SplinePiece2D.new()
	piece.texture = ImageTexture.create_from_image(Image.create(4, 4, false, Image.FORMAT_RGBA8))
	var sc := SplineScatter2D.new()
	sc.body = piece
	sc.spacing = 25.0
	plain.add_child(sc)
	await process_frame
	check(sc.get_object_count() == 5, "2D: scatter even spacing 100/25 -> 5, got %d" % sc.get_object_count())
	var plan := sc.get_plan()
	check(plan[1]["transform"].origin.distance_to(Vector2(25, 0)) < 0.5, "2D: scatter positions")
	check(sc.get_child_count(true) == 1 and sc.get_child(0, true) is MultiMeshInstance2D, "2D: scatter uses one MultiMesh")
	sc.side = SplineScatter2D.Side.BOTH
	sc.lateral_offset = 10.0
	sc.rebuild()
	check(sc.get_object_count() == 10, "2D: both sides doubles the objects, got %d" % sc.get_object_count())
	var ys := []
	for e in sc.get_plan():
		ys.append(snappedf(e["transform"].origin.y, 0.01))
	check(ys.has(10.0) and ys.has(-10.0), "2D: sides are +-10 px, got %s" % str(ys))
	sc.side = SplineScatter2D.Side.CENTER
	sc.start_piece = piece
	sc.end_piece = piece
	sc.rebuild()
	check(sc.get_object_count() >= 5, "2D: start/end pieces")
	root.queue_free()


func test_demo_skid() -> void:
	# The demo's skid marks must be dark along their whole length (a fresh Gradient ends in white).
	var gradient := preload("res://addons/spline_kit/demo/spline_demo.gd").skid_gradient()
	var worst := 0.0
	for i in 21:
		var c := gradient.sample(i / 20.0)
		worst = maxf(worst, maxf(c.r, maxf(c.g, c.b)))
	check(worst < 0.1, "skid gradient stays dark, brightest channel %.2f" % worst)
