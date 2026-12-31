extends SceneTree

# HairGroom checks without a window: godot --headless --path tests/hair_groom
# data/ holds grooms made by Blender (make_test_data.py) as Alembic and USD text, plus the world positions Blender itself computed
# (expected.json). Both readers must give those positions. Prints "RESULT: PASS" or the failed checks, exit code 1 on failure.
# The checks of the editor importer run when the project was imported once: godot --headless --import --path tests/hair_groom

var failures := 0
var checks := 0
var expected: Dictionary

func check(cond: bool, what: String) -> void:
	checks += 1
	if not cond:
		failures += 1
		print("FAIL: ", what)

func near(a: float, b: float, eps := 0.0001) -> bool:
	return absf(a - b) <= eps

func max_error(groom: HairGroom, key: String) -> float:
	var want: Array = expected[key]
	var pts := groom.points
	if pts.size() != want.size():
		return INF
	var worst := 0.0
	for i in pts.size():
		var w: Array = want[i]
		worst = maxf(worst, pts[i].distance_to(Vector3(w[0], w[1], w[2])))
	return worst

func write_text(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)

func _initialize() -> void:
	_run.call_deferred()

func _run() -> void:
	expected = JSON.parse_string(FileAccess.get_file_as_string("res://data/expected.json"))
	test_blender_files()
	test_options()
	test_hand_written_usd()
	test_bad_files()
	test_editing()
	test_ribbon_mesh()
	test_lod_node()
	test_cards()
	test_resource_and_importer()
	print("%d checks, %d failed" % [checks, failures])
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	quit(0 if failures == 0 else 1)

func test_blender_files() -> void:
	for stem in ["hair", "hair_xform"]:
		for ext in ["usda", "abc"]:
			var path := "res://data/%s.%s" % [stem, ext]
			var g := HairGroom.load_from_file(path)
			check(g != null, path + " loads")
			if g == null:
				continue
			check(g.is_valid(), path + " is valid")
			check(g.get_strand_count() == 60, path + " has 60 strands")
			check(g.get_point_count() == 480, path + " has 480 points")
			check(g.get_strand_point_count(0) == 8, path + " strands have 8 points")
			var err := max_error(g, stem)
			check(err < 0.0001, "%s matches what Blender computes (largest difference %f)" % [path, err])
			# A width of 0.02 for the plain groom; the parent of the other one scales everything by 1.5.
			var want_width := 0.02 if stem == "hair" else 0.03
			check(near(g.get_average_width(), want_width, 0.0005), "%s width %f is %f" % [path, g.get_average_width(), want_width])
			check(g.get_aabb().size.length() > 0.2, path + " has bounds")
	# The two formats agree with each other point by point.
	var a := HairGroom.load_from_file("res://data/hair_xform.usda")
	var b := HairGroom.load_from_file("res://data/hair_xform.abc")
	var worst := 0.0
	for i in a.points.size():
		worst = maxf(worst, a.points[i].distance_to(b.points[i]))
	check(worst < 0.0001, "USD and Alembic give the same strands (largest difference %f)" % worst)

func test_options() -> void:
	var plain := HairGroom.load_from_file("res://data/hair.usda")
	var scaled := HairGroom.load_from_file("res://data/hair.usda", {"scale": 2.0})
	check(plain.points[5].distance_to(scaled.points[5] * 0.5) < 0.0001, "scale option scales the points")
	check(near(scaled.get_average_width(), 0.04, 0.0005), "scale option scales the widths")
	# The file says z up; telling it y up leaves the points as they are (x, y, z), which is not the same as the converted ones.
	var forced_y := HairGroom.load_from_file("res://data/hair.usda", {"up_axis": "y"})
	var p := plain.points[3]
	check(forced_y.points[3].distance_to(Vector3(p.x, -p.z, p.y)) < 0.0001, "up_axis y leaves the file's axes alone")
	var forced_z := HairGroom.load_from_file("res://data/hair.abc", {"up_axis": HairGroom.UP_AXIS_Z})
	var q := HairGroom.load_from_file("res://data/hair.abc").points[3]
	check(forced_z.points[3].distance_to(Vector3(q.x, q.z, -q.y)) < 0.0001, "up_axis z converts an Alembic file")
	var exts := HairGroom.get_supported_extensions()
	check("abc" in exts and "usda" in exts, "supported extensions")

func test_hand_written_usd() -> void:
	# A file written by hand: centimeters, y up, a translate/rotate/scale chain, time samples, per-curve widths, and prims that must
	# not count (inactive, class, a mesh, a curve with one point).
	var text := '''#usda 1.0
(
    defaultPrim = "Root"
    metersPerUnit = 0.01
    upAxis = "Y"
)

def Xform "Root"
{
    double3 xformOp:translate = (100, 0, 0)
    float3 xformOp:rotateXYZ = (0, 90, 0)
    double3 xformOp:scale = (2, 2, 2)
    uniform token[] xformOpOrder = ["xformOp:translate", "xformOp:rotateXYZ", "xformOp:scale"]

    def BasisCurves "Strands"
    {
        int[] curveVertexCounts = [3, 1, 2]
        point3f[] points.timeSamples = {
            0: [(0, 0, 0), (0, 10, 0), (0, 20, 0), (5, 5, 5), (1, 1, 1), (1, 2, 3)],
            24: [(9, 9, 9), (9, 9, 9), (9, 9, 9), (9, 9, 9), (9, 9, 9), (9, 9, 9)],
        }
        float[] widths = [0.5, 1.0, 2.0] (
            interpolation = "uniform"
        )
    }

    def BasisCurves "Hidden" (
        active = false
    )
    {
        int[] curveVertexCounts = [2]
        point3f[] points = [(0, 0, 0), (0, 100, 0)]
    }

    def Mesh "NotHair"
    {
        point3f[] points = [(0, 0, 0), (1, 0, 0), (0, 1, 0)]
    }
}

class "Template"
{
    def BasisCurves "InClass"
    {
        int[] curveVertexCounts = [2]
        point3f[] points = [(0, 0, 0), (0, 100, 0)]
    }
}
'''
	write_text("user://hand.usda", text)
	var g := HairGroom.load_from_file("user://hand.usda")
	check(g != null, "hand written USD loads")
	if g == null:
		return
	check(g.get_strand_count() == 2, "inactive, class, mesh and one-point curves are left out (%d strands)" % g.get_strand_count())
	# World = translate * rotateY(90 degrees) * scale(2), and 0.01 m per unit. The y axis stays up, the x axis turns to -z.
	var t := Transform3D(Basis(Vector3.UP, deg_to_rad(90.0)) * Basis.from_scale(Vector3(2, 2, 2)), Vector3(100, 0, 0))
	var first := g.get_strand_points(0)
	check(first.size() == 3, "first strand has 3 points")
	var want := (t * Vector3(0, 20, 0)) * 0.01
	check(first[2].distance_to(want) < 0.0001, "transform chain and units: %s want %s" % [first[2], want])
	var second := g.get_strand_points(1)
	check(second[1].distance_to((t * Vector3(1, 2, 3)) * 0.01) < 0.0001, "second strand uses the first time sample")
	# Widths: one per curve, 0.5 and 2.0 for the two curves that stayed; scaled by 2 (scale) and 0.01 (units).
	var w := g.widths
	check(w.size() == 5, "widths are expanded to one per point")
	check(near(w[0], 0.5 * 2 * 0.01, 0.00001) and near(w[4], 2.0 * 2 * 0.01, 0.00001), "widths follow the transform and the units")
	var no_units := HairGroom.load_from_file("user://hand.usda", {"apply_units": false})
	check(no_units.get_strand_points(0)[2].distance_to(t * Vector3(0, 20, 0)) < 0.001, "apply_units false keeps the file's units")

	# A matrix, written the way USD writes it (for row vectors: the translation is in the last row).
	write_text("user://matrix.usda", '''#usda 1.0
def Xform "A"
{
    matrix4d xformOp:transform = ( (0, 1, 0, 0), (-1, 0, 0, 0), (0, 0, 1, 0), (3, 4, 5, 1) )
    uniform token[] xformOpOrder = ["xformOp:transform"]
    def BasisCurves "C"
    {
        int[] curveVertexCounts = [2]
        point3f[] points = [(1, 0, 0), (2, 0, 0)]
    }
}
''')
	var m := HairGroom.load_from_file("user://matrix.usda")
	check(m != null and m.points[0].distance_to(Vector3(3, 5, 5)) < 0.0001, "matrix op: row vector (1,0,0) goes to (3,5,5), got %s" % m.points[0])
	# The inverse of an operation is applied when the order says so.
	write_text("user://invert.usda", '''#usda 1.0
def Xform "A"
{
    double3 xformOp:translate = (1, 2, 3)
    uniform token[] xformOpOrder = ["!invert!xformOp:translate"]
    def BasisCurves "C"
    {
        int[] curveVertexCounts = [2]
        point3f[] points = [(0, 0, 0), (1, 0, 0)]
    }
}
''')
	var inv := HairGroom.load_from_file("user://invert.usda")
	check(inv != null and inv.points[0].distance_to(Vector3(-1, -2, -3)) < 0.0001, "!invert! operations")

func test_bad_files() -> void:
	write_text("user://binary.usd", "PXR-USDC\u0001\u0002 not text")
	check(HairGroom.load_from_file("user://binary.usd") == null, "a binary USD file is refused")
	write_text("user://garbage.abc", "this is not an alembic file at all, not even close")
	check(HairGroom.load_from_file("user://garbage.abc") == null, "garbage as .abc is refused")
	write_text("user://nohair.usda", "#usda 1.0\ndef Xform \"A\"\n{\n}\n")
	check(HairGroom.load_from_file("user://nohair.usda") == null, "a file without curves is refused")
	write_text("user://broken.usda", "#usda 1.0\ndef Xform \"A\" {\n  def BasisCurves \"B\" { int[] curveVertexCounts = [2, 2")
	check(HairGroom.load_from_file("user://broken.usda") == null, "a cut-off file does not crash")
	check(HairGroom.load_from_file("res://data/missing.abc") == null, "a missing file is refused")
	check(HairGroom.load_from_file("res://main.gd") == null, "an unknown extension is refused")
	# A truncated Alembic file must not crash the reader.
	var bytes := FileAccess.get_file_as_bytes("res://data/hair.abc")
	for cut in [20, 100, 2000, bytes.size() - 50]:
		var f := FileAccess.open("user://cut.abc", FileAccess.WRITE)
		f.store_buffer(bytes.slice(0, cut))
		f.close()
		HairGroom.load_from_file("user://cut.abc")
	check(true, "truncated Alembic files do not crash")

func test_editing() -> void:
	var g := HairGroom.load_from_file("res://data/hair.abc")
	var r := g.get_resampled(16)
	check(r.get_strand_count() == 60 and r.get_point_count() == 960, "resampled to 16 points per strand")
	check(r.is_valid() and r.widths.size() == 960, "resampled groom is valid and keeps widths")
	var worst_end := 0.0
	var worst_len := 0.0
	for s in 60:
		worst_end = maxf(worst_end, r.get_strand_points(s)[0].distance_to(g.get_strand_points(s)[0]))
		worst_end = maxf(worst_end, r.get_strand_points(s)[15].distance_to(g.get_strand_points(s)[7]))
		worst_len = maxf(worst_len, absf(r.get_strand_length(s) / g.get_strand_length(s) - 1.0))
	check(worst_end < 0.0001, "resampling keeps root and tip (%f)" % worst_end)
	check(worst_len < 0.02, "resampling keeps the length within 2%% (%f)" % worst_len)
	check(g.get_resampled(2).get_point_count() == 120, "resampled to two points")
	check(g.get_resampled(1) == null, "fewer than two points is refused")

	var t := g.get_thinned(10)
	check(t.get_strand_count() == 10 and t.get_point_count() == 80, "thinned to 10 strands")
	check(t.get_thinned(10).points == t.points, "thinning is repeatable")
	var full_box := AABB(g.get_strand_points(0)[0], Vector3.ZERO)
	var thin_box := AABB(t.get_strand_points(0)[0], Vector3.ZERO)
	for s in 60:
		full_box = full_box.expand(g.get_strand_points(s)[0])
	for s in 10:
		thin_box = thin_box.expand(t.get_strand_points(s)[0])
	check(thin_box.size.x > 0.7 * full_box.size.x and thin_box.size.z > 0.7 * full_box.size.z, "thinned strands are spread over the whole groom (roots cover %s of %s)" % [thin_box.size, full_box.size])
	var selection := g.get_strand_selection(10)
	check(selection.size() == 10 and selection == g.get_strand_selection(10), "strand selection is repeatable")
	var seen := {}
	for i in selection:
		seen[i] = true
	check(seen.size() == 10 and selection.size() == seen.size(), "strand selection has no duplicates")
	check(g.get_strand_selection(1000).size() == 60, "selection of more than there is returns all")
	check(g.get_thinned(1000).get_strand_count() == 60, "thinning to more than there is keeps all")

	var moved := g.get_transformed(Transform3D(Basis.from_scale(Vector3(2, 2, 2)), Vector3(1, 0, 0)))
	check(moved.points[7].distance_to(g.points[7] * 2.0 + Vector3(1, 0, 0)) < 0.0001, "transformed moves the points")
	check(near(moved.get_average_width(), g.get_average_width() * 2.0, 0.0001), "transformed scales the widths")

	var bad := HairGroom.new()
	bad.points = PackedVector3Array([Vector3.ZERO, Vector3.ONE])
	bad.strand_offsets = PackedInt32Array([0, 5])
	check(not bad.is_valid(), "offsets past the points are not valid")
	check(bad.build_ribbon_mesh() == null, "a groom that is not valid makes no mesh")

func test_ribbon_mesh() -> void:
	var g := HairGroom.load_from_file("res://data/hair.abc")
	var mesh := g.build_ribbon_mesh()
	check(mesh != null and mesh.get_surface_count() == 1, "a mesh with one surface")
	var arrays := mesh.surface_get_arrays(0)
	var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var normals: PackedVector3Array = arrays[Mesh.ARRAY_NORMAL]
	var tangents: PackedFloat32Array = arrays[Mesh.ARRAY_TANGENT]
	var colors: PackedColorArray = arrays[Mesh.ARRAY_COLOR]
	var uv: PackedVector2Array = arrays[Mesh.ARRAY_TEX_UV]
	var uv2: PackedVector2Array = arrays[Mesh.ARRAY_TEX_UV2]
	var indices: PackedInt32Array = arrays[Mesh.ARRAY_INDEX]
	check(verts.size() == 960, "two vertices per point (%d)" % verts.size())
	check(indices.size() == 60 * 7 * 6, "two triangles per segment (%d)" % indices.size())

	var strand_x_constant := true
	var sides_ok := true
	var ortho_ok := true
	var unit_ok := true
	var side_ok := true
	var width_ok := true
	var v_ok := true
	for s in 60:
		var base := s * 16
		for k in 8:
			var l := base + 2 * k
			var r := l + 1
			var t := Vector3(tangents[l * 4], tangents[l * 4 + 1], tangents[l * 4 + 2])
			if not near(t.length(), 1.0, 0.001):
				unit_ok = false
			if absf(t.dot(normals[l])) > 0.001:
				ortho_ok = false
			if uv2[l].x != 1.0 or uv2[r].x != -1.0:
				sides_ok = false
			# UV2.x = +1 is on the side in the direction of cross(tangent, normal).
			if (verts[l] - verts[r]).dot(t.cross(normals[l])) <= 0.0:
				side_ok = false
			if not near(verts[l].distance_to(verts[r]), 0.02, 0.0002):
				width_ok = false
			if uv[l].x != uv[base].x:
				strand_x_constant = false
		if not (uv[base].y == 0.0 and near(uv[base + 14].y, 1.0, 0.0001)):
			v_ok = false
	check(strand_x_constant, "UV.x is the same all along a strand")
	check(sides_ok, "UV2.x is +1 and -1 on the two sides")
	check(side_ok, "UV2.x +1 lies in the direction of cross(tangent, normal)")
	check(unit_ok, "tangents are unit vectors")
	check(ortho_ok, "normals are square to the strands")
	check(v_ok, "V runs from 0 at the root to 1 at the tip")
	check(width_ok, "the ribbon is as wide as the file says (0.02)")
	var xs := {}
	for s in 60:
		xs[snappedf(uv[s * 16].x, 0.000001)] = true
	check(xs.size() > 55, "strands get their own random numbers (%d different)" % xs.size())
	# The ribbon faces away from the head and turns smoothly. These strands lie on the surface of a sphere, so away from the head is
	# the direction from the center all along. (The strands of the Blender file run straight away from the center, where that says nothing.)
	var lying := HairGroom.new()
	var lying_offsets := PackedInt32Array([0])
	var lying_points := PackedVector3Array()
	for s in 12:
		var around := TAU * s / 12.0
		for k in 10:
			var polar := deg_to_rad(10.0 + 8.0 * k)
			lying_points.append(0.102 * Vector3(sin(polar) * cos(around), cos(polar), sin(polar) * sin(around)))
		lying_offsets.append(lying_points.size())
	lying.strand_offsets = lying_offsets
	lying.points = lying_points
	var lying_arrays := lying.build_ribbon_mesh({"center": Vector3.ZERO, "occlusion": false}).surface_get_arrays(0)
	var ln: PackedVector3Array = lying_arrays[Mesh.ARRAY_NORMAL]
	var lv: PackedVector3Array = lying_arrays[Mesh.ARRAY_VERTEX]
	var facing := true
	var smooth := true
	for s in 12:
		for k in 10:
			var i := (s * 10 + k) * 2
			if ln[i].dot(lying_points[s * 10 + k].normalized()) < 0.95:
				facing = false
			if k > 0 and ln[i].dot(ln[i - 2]) < 0.95:
				smooth = false
	check(facing, "ribbons face away from the center on a head")
	check(smooth, "the ribbon normal turns smoothly along a strand")
	# And with no center given it is the mean of the roots, which here is the origin too.
	var guess: PackedVector3Array = lying.build_ribbon_mesh({"occlusion": false}).surface_get_arrays(0)[Mesh.ARRAY_NORMAL]
	check(guess[0].dot(lying_points[0].normalized()) > 0.9, "the center is guessed from the roots")
	# The strands of the Blender file run straight away from the center: normals still turn smoothly.
	var straight_smooth := true
	for s in 60:
		for k in range(1, 8):
			if normals[s * 16 + 2 * k].dot(normals[s * 16 + 2 * k - 2]) < 0.0:
				straight_smooth = false
	check(straight_smooth, "normals do not flip for strands that run straight away from the center and bend sharply")

	# Occlusion in COLOR.a: 1 is open, smaller is buried. The roots lie under all the hair of the strand.
	var root_alpha := 0.0
	var tip_alpha := 0.0
	var in_range := true
	for s in 60:
		root_alpha += colors[s * 16].a
		tip_alpha += colors[s * 16 + 14].a
	for c in colors:
		if c.a <= 0.0 or c.a > 1.0 or c.r != 1.0:
			in_range = false
	root_alpha /= 60.0
	tip_alpha /= 60.0
	check(in_range, "colors are white with an occlusion in (0, 1]")
	check(tip_alpha > root_alpha + 0.05, "tips are more open than roots (%f against %f)" % [tip_alpha, root_alpha])
	var flat: PackedColorArray = g.build_ribbon_mesh({"occlusion": false}).surface_get_arrays(0)[Mesh.ARRAY_COLOR]
	check(flat[0].a == 1.0 and flat[100].a == 1.0, "occlusion can be turned off")

	# Width options: a fixed width with the tip taper, and a width scale.
	var thin := g.build_ribbon_mesh({"width": 0.001, "tip_width_scale": 0.1, "occlusion": false}).surface_get_arrays(0)
	var tv: PackedVector3Array = thin[Mesh.ARRAY_VERTEX]
	check(near(tv[0].distance_to(tv[1]), 0.001, 0.00002), "fixed width at the root (%f)" % tv[0].distance_to(tv[1]))
	check(near(tv[14].distance_to(tv[15]), 0.0001, 0.00002), "tip taper (%f)" % tv[14].distance_to(tv[15]))
	var wide: PackedVector3Array = g.build_ribbon_mesh({"width_scale": 2.0, "occlusion": false}).surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
	check(near(wide[0].distance_to(wide[1]), 0.04, 0.0004), "width scale")

	# Everything must be in the mesh's bounds, and the mesh must work with the strand material.
	var bounds := mesh.get_aabb()
	var inside := true
	for p in verts:
		if not bounds.grow(0.001).has_point(p):
			inside = false
	check(inside, "all vertices are inside the bounds")
	if ClassDB.class_exists("StrandHairMaterial"):
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.material_override = ClassDB.instantiate("StrandHairMaterial")
		check(mi.get_aabb().size.length() > 0.2, "a MeshInstance3D takes mesh and strand material")
		mi.free()

	# A bigger groom keeps up: 20000 strands of 20 points.
	var big := HairGroom.new()
	var offsets := PackedInt32Array([0])
	var pts := PackedVector3Array()
	var rng := RandomNumberGenerator.new()
	rng.seed = 1
	for s in 20000:
		var d := Vector3(rng.randf_range(-1, 1), rng.randf_range(0.0, 1), rng.randf_range(-1, 1)).normalized()
		for k in 20:
			pts.append(d * (0.1 + 0.01 * k) + Vector3(0, -0.0005 * k * k, 0))
		offsets.append(pts.size())
	big.strand_offsets = offsets
	big.points = pts
	var started := Time.get_ticks_msec()
	var big_mesh := big.build_ribbon_mesh()
	var ms := Time.get_ticks_msec() - started
	check(big_mesh != null and big_mesh.surface_get_array_len(0) == 20000 * 40, "20000 strands make a mesh")
	print("info: 20000 strands x 20 points -> ribbon mesh with occlusion in %d ms" % ms)

func test_lod_node() -> void:
	var g := HairGroom.load_from_file("res://data/hair.abc")
	# Occlusion computed once and handed to a mesh of selected strands: the same values as in the full mesh.
	var occ := g.compute_occlusion(0.003)
	check(occ.size() == g.get_point_count(), "one occlusion value per point")
	var chosen := g.get_strand_selection(12)
	var part := g.build_ribbon_mesh({"strands": chosen, "occlusion_values": occ}).surface_get_arrays(0)
	check(part[Mesh.ARRAY_VERTEX].size() == 12 * 16, "a mesh of 12 chosen strands")
	var same := true
	for k in 12:
		for p in 8:
			if absf(part[Mesh.ARRAY_COLOR][k * 16 + 2 * p].a - occ[chosen[k] * 8 + p]) > 0.01:
				same = false
	check(same, "chosen strands keep the occlusion of the full groom")
	check(g.build_ribbon_mesh({"strands": PackedInt32Array([999])}) == null, "a strand index out of range is refused")
	check(g.build_ribbon_mesh({"occlusion_values": PackedFloat32Array([1.0])}) == null, "wrong number of occlusion values is refused")
	# Strand numbers (UV.x) are those of the groom, so a level keeps the look of its strands.
	var full := g.build_ribbon_mesh().surface_get_arrays(0)
	check(part[Mesh.ARRAY_TEX_UV][0].x == full[Mesh.ARRAY_TEX_UV][chosen[0] * 16].x, "strand numbers survive the selection")

	var node := HairGroom3D.new()
	node.groom = g
	node.lod_levels = 3
	node.lod_distance = 2.0
	node.lod_strand_ratio = 0.5
	root.add_child(node)
	check(node.get_built_level_count() == 3, "three levels built (%d)" % node.get_built_level_count())
	check(node.get_level_strand_counts() == PackedInt32Array([60, 30, 15]), "strand counts of the levels %s" % node.get_level_strand_counts())
	var l0 := node.get_level_instance(0)
	var l1 := node.get_level_instance(1)
	var l2 := node.get_level_instance(2)
	check(l0.visibility_range_begin == 0.0 and l0.visibility_range_end == 2.0, "level 0 range")
	check(l1.visibility_range_begin == 2.0 and l1.visibility_range_end == 4.0, "level 1 range")
	check(l2.visibility_range_begin == 4.0 and l2.visibility_range_end == 0.0, "last level goes on to infinity")
	check(l1.mesh.surface_get_array_len(0) == 30 * 16, "level 1 mesh has 30 strands")
	# Levels with fewer strands are wider, so the coverage stays.
	var v0: PackedVector3Array = l0.mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
	var v1: PackedVector3Array = l1.mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
	check(near(v1[0].distance_to(v1[1]) / v0[0].distance_to(v0[1]), 2.0, 0.01), "level 1 is twice as wide")
	check(l0.material_override != null or not ClassDB.class_exists("StrandHairMaterial"), "a strand material is used by default")
	check(l0.cast_shadow == GeometryInstance3D.SHADOW_CASTING_SETTING_OFF, "hair casts no shadows by default")
	node.lod_levels = 1
	await_rebuild(node)
	check(node.get_built_level_count() == 1 and node.get_level_strand_counts() == PackedInt32Array([60]), "one level: all strands, no range")
	check(node.get_level_instance(0).visibility_range_end == 0.0, "a single level is always visible")
	node.free()
	var empty := HairGroom3D.new()
	root.add_child(empty)
	check(empty.get_built_level_count() == 0, "no groom, no meshes")
	empty.free()

func test_cards() -> void:
	var g := HairGroom.load_from_file("res://data/hair.abc")
	var strands := g.get_strand_count()
	# Strands that leave a cell in different directions get cards of their own, so the sample groom (strands in all directions) has
	# several cards in one huge cell, but strands that fan out only a little share one.
	var fan := HairGroom.new()
	var fan_offsets := PackedInt32Array()
	var fan_points := PackedVector3Array()
	for i in 20:
		fan_offsets.append(i * 8)
		for k in 8:
			fan_points.append(Vector3(i * 0.0005 + (i - 10) * 0.0006 * k, 0.02 * k, 0.0))
	fan_offsets.append(160)
	fan.strand_offsets = fan_offsets
	fan.points = fan_points
	check(fan.get_card_count(100.0, 1) == 1, "one huge cell, strands in one direction: one card")
	check(fan.get_card_count(100.0, 3) == 3, "the same in 3 layers: 3 cards")
	check(g.get_card_count(100.0, 1) > 1, "strands in all directions need several cards even in a huge cell (%d)" % g.get_card_count(100.0, 1))
	check(g.get_card_count(0.0001, 1) == strands, "tiny cells: a card for every strand (%d)" % g.get_card_count(0.0001, 1))
	check(g.get_card_count(0.05, 0) == 0 and g.get_card_count(0.05, 5) == 0, "0 or 5 layers are refused")
	check(g.get_card_count(0.05, 3) > g.get_card_count(0.05, 1), "more layers, more cards")
	var width := g.get_aabb().size.length() / 6.0
	var cards := g.get_card_count(width)
	var one_layer_cards := g.get_card_count(width, 1)
	check(one_layer_cards > 1 and one_layer_cards < strands, "a middle cell size groups the strands (%d cards in 1 layer)" % one_layer_cards)
	var mesh := g.build_card_mesh({"card_width": width, "points_per_card": 6})
	var one_layer := g.build_card_mesh({"card_width": width, "points_per_card": 6, "layers": 1})
	check(one_layer.surface_get_array_len(0) == g.get_card_count(width, 1) * 12, "one layer: cards of layer 0 only")
	check(g.build_card_mesh({"layers": 0}) == null and g.build_card_mesh({"layers": 5}) == null, "0 or 5 layers are refused (mesh)")
	check(mesh != null and mesh.surface_get_array_len(0) == cards * 12, "card mesh has 2 x 6 vertices per card")
	var arrays := mesh.surface_get_arrays(0)
	check(arrays[Mesh.ARRAY_INDEX].size() == cards * 5 * 6, "5 quads per card")
	var box := g.get_aabb().grow(width * 2.0)
	var inside := true
	for v: Vector3 in arrays[Mesh.ARRAY_VERTEX]:
		if not box.has_point(v):
			inside = false
	check(inside, "cards stay where the strands are")
	var colors: PackedColorArray = arrays[Mesh.ARRAY_COLOR]
	var dark := 1.0
	var opaque := true
	for c in colors:
		dark = minf(dark, c.r)
		opaque = opaque and c.a == 1.0
	check(opaque and dark > 0.05 and dark < 1.0, "COLOR holds the occlusion as gray (darkest %f)" % dark)
	var uv: PackedVector2Array = arrays[Mesh.ARRAY_TEX_UV]
	check(near(uv[0].y, 0.0) and near(uv[uv.size() - 1].y, 1.0) and near(uv[0].x + uv[1].x, 1.0), "UV: across 0..1, along root to tip")
	var side := true
	var n: PackedVector3Array = arrays[Mesh.ARRAY_NORMAL]
	var v2: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var center := g.get_root_center()
	for k in range(0, v2.size(), 12):
		side = side and n[k].dot(v2[k] - center) > -0.001
	check(side, "cards face away from the head at their roots")
	# A card of a single strand is as long as the strand (the mean of many strands would be shorter, and is stretched to the mean length).
	var single: PackedVector3Array = g.build_card_mesh({"card_width": 0.0001, "layers": 1, "points_per_card": 8}).surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
	var card_length := 0.0
	for k in 7:
		card_length += ((single[2 * k + 2] + single[2 * k + 3]) * 0.5).distance_to((single[2 * k] + single[2 * k + 1]) * 0.5)
	check(near(card_length, g.get_strand_length(0), g.get_strand_length(0) * 0.03), "a one-strand card is as long as its strand (%f of %f)" % [card_length, g.get_strand_length(0)])
	# Cards of strands that spread out are not shorter than the strands.
	var wide: PackedVector3Array = fan.build_card_mesh({"card_width": 100.0, "layers": 1, "points_per_card": 8}).surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
	var wide_length := 0.0
	for k in 7:
		wide_length += ((wide[2 * k + 2] + wide[2 * k + 3]) * 0.5).distance_to((wide[2 * k] + wide[2 * k + 1]) * 0.5)
	check(wide_length >= fan.get_average_strand_length() * 0.99, "a card of strands that fan out is as long as the average strand (%f of %f)" % [wide_length, fan.get_average_strand_length()])
	# Shading normals are bent around the head: not all the same on one card.
	var round_normals: PackedVector3Array = arrays[Mesh.ARRAY_NORMAL]
	check(round_normals[0].distance_to(round_normals[1]) > 0.001, "the two sides of a card have different normals")
	check(g.build_card_mesh({"card_width": 0.0}) == null, "a card width of 0 is refused")
	check(g.build_card_mesh({"points_per_card": 1}) == null, "one point per card is refused")
	var again := g.build_card_mesh({"card_width": width, "points_per_card": 6}).surface_get_arrays(0)
	check(again[Mesh.ARRAY_VERTEX] == arrays[Mesh.ARRAY_VERTEX], "the same groom gives the same cards")

	var image := HairGroom.make_card_image(64, 128, 12)
	check(image.get_width() == 64 and image.get_height() == 128 and image.get_format() == Image.FORMAT_RGBA8, "card texture size and format")
	var covered := 0
	for y in 128:
		for x in 64:
			if image.get_pixel(x, y).a > 0.5:
				covered += 1
	var share := covered / (64.0 * 128.0)
	check(share > 0.4 and share < 0.9, "card texture is partly covered (%f)" % share)
	check(image.has_mipmaps(), "card texture has mipmaps")
	var last := image.get_mipmap_count()
	var data := image.get_data()
	var alpha_first := 0.0
	for i in range(3, 64 * 128 * 4, 4):
		alpha_first += data[i]
	alpha_first /= 64.0 * 128.0
	var alpha_last := data[image.get_mipmap_offset(last) + 3]
	check(absf(alpha_last - alpha_first) <= alpha_first * 0.03 + 1.0, "the smallest mip keeps the mean alpha (%f of %f)" % [alpha_last, alpha_first])
	check(image.get_pixel(0, 64).a < 0.05 and image.get_pixel(32, 127).a < 0.05, "card texture is clear at the side edge and the tip")
	check(HairGroom.make_card_image(2, 2) == null, "a tiny card texture is refused")

	var node := HairGroom3D.new()
	node.groom = g
	node.lod_levels = 3
	node.lod_distance = 2.0
	node.lod_strand_ratio = 0.5
	node.card_enabled = true
	node.card_width = width
	root.add_child(node)
	check(node.get_built_level_count() == 4, "three strand levels and a card level (%d)" % node.get_built_level_count())
	check(node.get_card_count() == cards, "the node reports its cards")
	check(node.get_level_strand_counts() == PackedInt32Array([60, 30, 15]), "strand counts do not include the cards")
	check(node.get_level_instance(2).visibility_range_end == 8.0, "the last strand level ends where the cards begin")
	var card_level := node.get_level_instance(3)
	check(card_level.visibility_range_begin == 8.0 and card_level.visibility_range_end == 0.0, "cards go on to infinity")
	check(card_level.material_override is ShaderMaterial, "cards have their own material")
	check(card_level.mesh.surface_get_array_len(0) == cards * 16, "card level mesh (8 points per card)")
	node.card_enabled = false
	node.rebuild()
	check(node.get_built_level_count() == 3 and node.get_card_count() == 0, "cards off: only strand levels")
	check(node.get_level_instance(2).visibility_range_end == 0.0, "cards off: the last level goes on to infinity")
	node.free()

func await_rebuild(node: HairGroom3D) -> void:
	node.rebuild()

func test_resource_and_importer() -> void:
	var g := HairGroom.load_from_file("res://data/hair.usda")
	var err := ResourceSaver.save(g, "user://groom.res")
	check(err == OK, "the groom saves")
	var back := load("user://groom.res") as HairGroom
	check(back != null and back.points == g.points and back.strand_offsets == g.strand_offsets and back.widths == g.widths, "the groom loads back unchanged")
	if ResourceLoader.exists("res://data/hair.abc") and ResourceLoader.exists("res://data/hair_xform.usda"):
		for path in ["res://data/hair.abc", "res://data/hair_xform.usda"]:
			var imported := load(path) as HairGroom
			check(imported != null and imported.get_strand_count() == 60, "the importer made a HairGroom of " + path)
	else:
		print("info: project not imported, importer checks skipped (godot --headless --import --path tests/hair_groom)")
