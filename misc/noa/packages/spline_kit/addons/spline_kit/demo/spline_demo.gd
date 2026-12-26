extends Node3D
## Demo of the Spline Kit: a banked road with curbs and skid marks, fences, a cable, a river bed with water and a wall.
## Everything is built here in code, from the kit's own classes. Run it with F5, or take a picture:
##   godot --path . -- --shot=out.png --view=overview|road|cable

var _shot := ""
var _view := "overview"


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--shot="):
			_shot = a.substr(7)
		elif a.begins_with("--view="):
			_view = a.substr(7)
	_build_world()
	_build_road()
	_build_fences()
	_build_cable()
	_build_river()
	_build_wall()
	_place_camera()
	if _shot != "":
		for i in 6:
			await get_tree().process_frame
		get_viewport().get_texture().get_image().save_png(_shot)
		print("saved ", _shot)
		get_tree().quit()


func _build_world() -> void:
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_COLOR
	env.environment.background_color = Color(0.62, 0.74, 0.86)
	env.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.environment.ambient_light_color = Color(0.75, 0.78, 0.85)
	env.environment.ambient_light_energy = 0.7
	add_child(env)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-48, -35, 0)
	sun.shadow_enabled = true
	add_child(sun)
	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(160, 160)
	ground.mesh = plane
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.36, 0.5, 0.27)
	ground.material_override = material
	ground.position.y = -1.0
	add_child(ground)


func _path(points: Array, closed := false, tilts := {}) -> Path3D:
	var path := Path3D.new()
	path.curve = Curve3D.new()
	var count := points.size()
	for i in count:
		var p: Vector3 = points[i]
		var prev: Vector3 = points[(i - 1 + count) % count] if (closed or i > 0) else p
		var next: Vector3 = points[(i + 1) % count] if (closed or i < count - 1) else p
		var tangent := (next - prev) * 0.25
		path.curve.add_point(p, -tangent, tangent)
		if tilts.has(i):
			path.curve.set_point_tilt(i, tilts[i])
	path.curve.closed = closed
	add_child(path)
	return path


func _asphalt() -> StandardMaterial3D:
	var img := Image.create(256, 256, false, Image.FORMAT_RGB8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for y in 256:
		for x in 256:
			var g := 0.2 + rng.randf() * 0.06
			var c := Color(g, g, g * 1.02)
			var v := float(y) / 256.0
			# dashed center line (v = 0.5), solid edge lines
			if absf(v - 0.5) < 0.012 and float(x) / 256.0 < 0.4:
				c = Color(0.92, 0.9, 0.75)
			if v < 0.035 or v > 0.965:
				c = Color(0.9, 0.9, 0.9)
			img.set_pixel(x, y, c)
	img.generate_mipmaps()
	var material := StandardMaterial3D.new()
	material.albedo_texture = ImageTexture.create_from_image(img)
	material.roughness = 0.9
	return material


func _plain(color: Color, roughness := 0.8) -> StandardMaterial3D:
	var material := StandardMaterial3D.new()
	material.albedo_color = color
	material.roughness = roughness
	return material


func _build_road() -> void:
	var road_path := _path([Vector3(-30, 0, 18), Vector3(-12, 0, 8), Vector3(0, 0, -2), Vector3(14, 0, -6), Vector3(30, 0, 4), Vector3(34, 0, 20)], false, {2: 0.0, 3: -0.1, 4: -0.1})
	road_path.name = "Road"
	var road := SplineMesh3D.new()
	road.profile = SplineProfile.road(6.0, 0.14, 0.35)
	road.materials = [_asphalt(), _plain(Color(0.62, 0.6, 0.56))]
	road.uv_length = 8.0
	road.segment_length = 0.6
	road.section_length = 24.0
	road.lod_distance = 60.0
	road.generate_collision = true
	road_path.add_child(road)
	# Skid marks: a ribbon lying on the road next to the center line, built from the same curve.
	var skid := RibbonLine3D.new()
	skid.alignment = RibbonLine3D.Alignment.LOCAL_Y
	skid.use_world_space = false
	skid.width_multiplier = 0.28
	skid.corner_vertices = 2
	skid.end_cap_vertices = 4
	skid.color = Color(0.03, 0.03, 0.03, 0.8)
	var fade := Gradient.new()
	fade.set_color(0, Color(1, 1, 1, 0.0))
	fade.add_point(0.25, Color(1, 1, 1, 1))
	fade.set_color(1, Color(1, 1, 1, 0.9))
	skid.color_gradient = fade
	road_path.add_child(skid)
	var points := PackedVector3Array()
	var curve := road_path.curve
	var length := curve.get_baked_length()
	var o := length * 0.5
	while o < length * 0.8:
		var frame := curve.sample_baked_with_rotation(o, true, true)
		points.push_back(frame.origin + frame.basis.x * 0.9 + frame.basis.y * 0.02)
		o += 0.4
	skid.positions = points
	var skid2 := skid.duplicate() as RibbonLine3D
	road_path.add_child(skid2)
	var offset_points := PackedVector3Array()
	o = length * 0.5
	while o < length * 0.8:
		var frame2 := curve.sample_baked_with_rotation(o, true, true)
		offset_points.push_back(frame2.origin + frame2.basis.x * 1.9 + frame2.basis.y * 0.02)
		o += 0.4
	skid2.positions = offset_points


func _build_fences() -> void:
	var fence_path := _path([Vector3(-26, 0, 26), Vector3(-6, 0, 18), Vector3(10, 0, 10), Vector3(28, 0, 14), Vector3(40, 0, 24)])
	fence_path.name = "Fence"
	for height in [0.5, 1.0]:
		var rail := SplineMesh3D.new()
		rail.profile = SplineProfile.box(0.12, 0.1, false)
		rail.offset = Vector2(0, height)
		rail.materials = [_plain(Color(0.55, 0.38, 0.2))]
		rail.segment_length = 0.5
		fence_path.add_child(rail)


func _build_cable() -> void:
	# A cable that sags between two poles: the curve's handles hang down.
	var path := Path3D.new()
	path.curve = Curve3D.new()
	path.curve.add_point(Vector3(-6, 6, -22), Vector3.ZERO, Vector3(4, -4.5, 0))
	path.curve.add_point(Vector3(6, 6, -22), Vector3(-4, -4.5, 0), Vector3.ZERO)
	path.name = "Cable"
	add_child(path)
	var cable := SplineMesh3D.new()
	cable.profile = SplineProfile.pipe(0.08, 10)
	cable.materials = [_plain(Color(0.08, 0.08, 0.08), 0.5)]
	cable.segment_length = 0.3
	path.add_child(cable)
	for x in [-6.0, 6.0]:
		var pole := MeshInstance3D.new()
		var mesh := CylinderMesh.new()
		mesh.top_radius = 0.18
		mesh.bottom_radius = 0.22
		mesh.height = 6.4
		pole.mesh = mesh
		pole.position = Vector3(x, 3.1, -22)
		pole.material_override = _plain(Color(0.5, 0.38, 0.26))
		add_child(pole)


func _build_river() -> void:
	var path := _path([Vector3(-40, 0, -14), Vector3(-24, 0, -22), Vector3(-10, 0, -16), Vector3(6, 0, -26), Vector3(24, 0, -20), Vector3(42, 0, -30)])
	path.name = "River"
	var bed := SplineMesh3D.new()
	bed.profile = SplineProfile.trench(7.0, 0.9)
	bed.materials = [_plain(Color(0.42, 0.34, 0.22), 1.0)]
	bed.segment_length = 0.8
	path.add_child(bed)
	var water := SplineMesh3D.new()
	water.profile = SplineProfile.flat(6.3)
	water.offset = Vector2(0, -0.4)
	var wm := _plain(Color(0.18, 0.42, 0.6, 0.78), 0.1)
	wm.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	water.materials = [wm]
	water.segment_length = 0.8
	var width := Curve.new()
	width.add_point(Vector2(0, 0.7))
	width.add_point(Vector2(0.5, 1.0))
	width.add_point(Vector2(1, 0.85))
	water.width_curve = width
	path.add_child(water)


func _build_wall() -> void:
	var path := _path([Vector3(18, 0, 30), Vector3(30, 0, 30), Vector3(30, 0, 38), Vector3(18, 0, 38)], true)
	path.name = "Wall"
	var wall := SplineMesh3D.new()
	wall.profile = SplineProfile.wall(0.5, 2.2)
	wall.materials = [_plain(Color(0.72, 0.68, 0.6))]
	wall.segment_length = 0.5
	path.add_child(wall)


func _place_camera() -> void:
	var cam := Camera3D.new()
	add_child(cam)
	match _view:
		"road":
			cam.position = Vector3(-4, 3.2, 12)
			cam.look_at(Vector3(6, 0.3, -3))
		"top":
			cam.position = Vector3(0, 90, 0.1)
			cam.look_at(Vector3(4, 0, 0))
		"cable":
			cam.position = Vector3(2, 3, -12)
			cam.look_at(Vector3(0, 4, -22))
		_:
			cam.position = Vector3(-20, 26, 46)
			cam.look_at(Vector3(4, 0, 0))
	cam.fov = 60
	cam.current = true
