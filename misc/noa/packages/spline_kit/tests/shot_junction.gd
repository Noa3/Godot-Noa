extends SceneTree
## Picture of a junction: godot --path . -s tests/shot_junction.gd -- --out=junction.png [--roads=3|4|2]

func _initialize() -> void:
	await process_frame
	var out := "junction.png"
	var count := 3
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--roads="):
			count = int(a.substr(8))
	var root := Node3D.new()
	get_root().add_child(root)
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_COLOR
	env.environment.background_color = Color(0.35, 0.5, 0.3)
	env.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.environment.ambient_light_color = Color(1, 1, 1)
	root.add_child(env)
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 50.0
	root.add_child(cam)
	cam.position = Vector3(0, 40, 0)
	cam.look_at(Vector3.ZERO, Vector3(0, 0, -1))
	var asphalt := StandardMaterial3D.new()
	asphalt.albedo_color = Color(0.3, 0.3, 0.33)
	asphalt.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	var dirs: Array[Vector3] = [Vector3(-1, 0, 0), Vector3(1, 0, 0.15), Vector3(0.1, 0, 1), Vector3(0, 0, -1)]
	var junction := SplineJunction3D.new()
	junction.width = 6.0
	junction.material = asphalt
	junction.corner_segments = 10
	root.add_child(junction)
	var paths: Array[NodePath] = []
	for i in count:
		var sp := SplinePath3D.new()
		sp.curve = Curve3D.new()
		root.add_child(sp)
		sp.curve.add_point(dirs[i].normalized() * 60.0 + Vector3(0, 0, 0))
		sp.curve.add_point(dirs[i].normalized() * 5.0)
		sp.set_all_modes(SplinePath3D.TangentMode.LINEAR)
		var mesh := SplineMesh3D.new()
		mesh.profile = SplineProfile.flat(6.0)
		mesh.materials = [asphalt]
		mesh.segment_length = 1.0
		sp.add_child(mesh)
		paths.append(junction.get_path_to(sp))
	junction.connections = paths
	junction.rebuild()
	for i in 4:
		await process_frame
	get_root().get_texture().get_image().save_png(out)
	print("saved ", out)
	quit()
