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
	check(sections == 8, "4 sections x (fine + coarse) = 8 mesh nodes, got %d" % sections)
	check(bodies == 4, "4 collision bodies, got %d" % bodies)
	check(road.mesh.get_surface_count() == 0, "own mesh is empty with sections")
	check(road.bake_mesh().get_surface_count() == 2, "bake_mesh gives the whole road")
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
