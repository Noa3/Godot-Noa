extends SceneTree
## Picture of SplinePath3D: three roads with the same points in the tangent modes Smooth, Linear and Mirrored, the first
## also with widths per point. godot --path . -s tests/shot_path.gd -- --out=path.png

func _initialize() -> void:
	await process_frame
	var out := "path.png"
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
	var root := Node3D.new()
	get_root().add_child(root)
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_COLOR
	env.environment.background_color = Color(0.35, 0.5, 0.3)
	root.add_child(env)
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 62.0
	root.add_child(cam)
	cam.position = Vector3(0, 40, 0)
	cam.look_at(Vector3.ZERO, Vector3(0, 0, -1))
	var modes := [SplinePath3D.TangentMode.SMOOTH, SplinePath3D.TangentMode.LINEAR, SplinePath3D.TangentMode.MIRRORED]
	var shades := [Color(0.3, 0.32, 0.38), Color(0.4, 0.34, 0.3), Color(0.3, 0.38, 0.32)]
	var pts := [Vector3(-26, 0, 0), Vector3(-14, 0, -7), Vector3(-2, 0, 6), Vector3(10, 0, -5), Vector3(24, 0, 2)]
	for m in 3:
		var sp := SplinePath3D.new()
		sp.curve = Curve3D.new()
		sp.position = Vector3(0, 0, -20 + 20.0 * m)
		root.add_child(sp)
		for p in pts:
			sp.curve.add_point(p)
		sp.set_all_modes(modes[m])
		if m == 2:
			# Mirrored handles: pull the middle handle out by hand like in the editor.
			sp.curve.set_point_out(2, Vector3(9, 0, 6))
		if m == 0:
			sp.point_widths = PackedFloat32Array([0.6, 1.0, 1.6, 1.0, 0.6])
		var mesh := SplineMesh3D.new()
		mesh.profile = SplineProfile.flat(4.0)
		var material := StandardMaterial3D.new()
		material.albedo_color = shades[m]
		material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		mesh.materials = [material]
		mesh.segment_length = 0.5
		sp.add_child(mesh)
		for i in pts.size():
			var dot := MeshInstance3D.new()
			var sphere := SphereMesh.new()
			sphere.radius = 0.5
			sphere.height = 1.0
			dot.mesh = sphere
			var dm := StandardMaterial3D.new()
			dm.albedo_color = Color(1, 0.8, 0.2)
			dm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
			dot.material_override = dm
			dot.position = sp.curve.get_point_position(i) + Vector3(0, 1, 0)
			sp.add_child(dot)
	for i in 4:
		await process_frame
	get_root().get_texture().get_image().save_png(out)
	print("saved ", out)
	quit()
