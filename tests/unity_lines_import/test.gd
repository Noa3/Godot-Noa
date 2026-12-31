# Imports Assets/Lines.unity (a SplineContainer with two splines, a Line Renderer and a Trail Renderer), checks the result
# and takes a picture. Run it in an editor build (the importer is editor only):
#   python3 make_sample.py
#   godot --headless --import --path tests/unity_lines_import
#   godot --path tests/unity_lines_import res://test.tscn -- --out=/tmp/lines.png [--kit=/path/to/spline_kit/addons]
# With --kit the Spline Kit package is copied into the project first (run --import again afterwards), so that the
# import uses SplinePath3D and RibbonLine3D instead of Path3D and a plain mesh.
extends Node3D

var t := 0.0
var out := "/tmp/lines.png"
var comet: Node3D
var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.07, 0.08, 0.11)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var scene: PackedScene = load("res://Assets/Lines.unity")
	if scene == null:
		print("LOAD FAILED")
		get_tree().quit(1)
		return
	var root := scene.instantiate()
	add_child(root)
	_dump(root, 0)
	var spline := root.get_node("Spline")
	var paths: Array = []
	if spline is Path3D:
		paths.append(spline)
	else:
		for c in spline.get_children():
			if c is Path3D:
				paths.append(c)
	var kit: bool = not paths.is_empty() and paths[0].get_script() != null
	check(paths.size() == 2, "two splines became two Path3D nodes, got %d" % paths.size())
	if paths.size() == 2:
		var road: Curve3D = paths[0].curve
		var ring: Curve3D = paths[1].curve
		check(road.point_count == 5 and ring.point_count == 4, "knot counts %d/%d" % [road.point_count, ring.point_count])
		check(ring.closed and not road.closed, "closed flag")
		# Unity z is mirrored.
		check(road.get_point_position(1).is_equal_approx(Vector3(-3, 0, -3)), "z flipped, got %s" % str(road.get_point_position(1)))
		if not kit:
			check(road.get_point_out(0).is_equal_approx(Vector3(0, 0, -1.5)), "tangent out flipped, got %s" % str(road.get_point_out(0)))
		if kit:
			var modes: Array = paths[0].point_modes
			check(modes == [3, 3, 2, 0, 4], "tangent modes %s" % str(modes))
			_draw_curve(paths[0].curve, Color(1, 0.8, 0.2))
			_draw_curve(paths[1].curve, Color(0.3, 0.9, 0.6))
		else:
			_draw_curve(road, Color(1, 0.8, 0.2))
			_draw_curve(ring, Color(0.3, 0.9, 0.6))
	var cable := root.get_node("Cable")
	print("cable class ", cable.get_class(), " script ", cable.get_script())
	check(cable is MeshInstance3D or cable.get_script() != null, "line became a mesh or a RibbonLine3D")
	comet = root.get_node("Comet")
	check(comet is Trail3D, "trail renderer became Trail3D")
	if comet is Trail3D:
		check(is_equal_approx(comet.lifetime, 1.6) and is_equal_approx(comet.min_section_length, 0.05), "trail lifetime and min vertex distance")
		check(is_equal_approx(comet.width, 0.5) and comet.width_curve != null and comet.color_gradient != null, "trail width, curve and gradient")
	var cam := Camera3D.new()
	cam.position = Vector3(0, 6.5, 9.5)
	add_child(cam)
	cam.look_at(Vector3(0, 1.2, 0))
	cam.fov = 55


func _draw_curve(curve: Curve3D, color: Color) -> void:
	var mesh := ImmediateMesh.new()
	mesh.surface_begin(Mesh.PRIMITIVE_LINE_STRIP)
	for p in curve.tessellate(6, 0.05):
		mesh.surface_add_vertex(p + Vector3(0, 0.02, 0))
	mesh.surface_end()
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color = color
	var mi := MeshInstance3D.new()
	mi.mesh = mesh
	mi.material_override = mat
	add_child(mi)
	# Knots as small spheres.
	for i in curve.point_count:
		var s := MeshInstance3D.new()
		var sm := SphereMesh.new()
		sm.radius = 0.09
		sm.height = 0.18
		s.mesh = sm
		s.material_override = mat
		s.position = curve.get_point_position(i)
		add_child(s)


func _dump(n: Node, d: int) -> void:
	print("  ".repeat(d) + n.name + " [" + n.get_class() + "]")
	for c in n.get_children():
		_dump(c, d + 1)


func _process(dt: float) -> void:
	t += dt
	if comet:
		var a := t * 2.2
		comet.position = Vector3(cos(a) * 4.0, 0.5 + sin(a * 1.5) * 0.6, sin(a) * 2.2 - 0.5)
	if t > 3.2:
		get_viewport().get_texture().get_image().save_png(out)
		print("saved ", out)
		print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
		get_tree().quit(0 if failures == 0 else 1)
