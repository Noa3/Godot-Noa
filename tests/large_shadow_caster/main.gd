extends Node3D
# A huge roof must shade the ground below it in every cascade of the sun.
#
# Run with a real renderer (not --headless):
#   godot --path tests/large_shadow_caster -- --size=200
#   godot --path tests/large_shadow_caster --rendering-method mobile -- --size=400
#
# Arguments:
#   --size=<m>      edge length of the roof (default 200)
#   --subdiv=<n>    subdivide the roof mesh (a workaround that always worked)
#   --count=<1..4>  number of shadow cascades (default 4)
#   --max=<m>       shadow max distance (default 100)
#   --pancake=<m>   directional shadow pancake size (default 20, 0 = off)
#   --extras        also add thin and tall casters (for comparing pictures)
#   --shot=<file>   save the picture, to compare two builds
# Prints "LARGE_CASTER ... PASS" when the ground in the first cascade is in shadow.

func _ready() -> void:
	var size := 200.0
	var subdiv := 0
	var count := 4
	var max_distance := 100.0
	var pancake := 20.0
	var extras := false
	var shot := ""
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--size="):
			size = float(a.substr(7))
		elif a.begins_with("--subdiv="):
			subdiv = int(a.substr(9))
		elif a.begins_with("--count="):
			count = int(a.substr(8))
		elif a.begins_with("--max="):
			max_distance = float(a.substr(6))
		elif a.begins_with("--pancake="):
			pancake = float(a.substr(10))
		elif a == "--extras":
			extras = true
		elif a.begins_with("--shot="):
			shot = a.substr(7)

	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = max_distance
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_ORTHOGONAL if count == 1 else DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	if count == 2:
		sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
	sun.directional_shadow_pancake_size = pancake
	sun.rotation_degrees = Vector3(-35, -90, 0)
	add_child(sun)

	var floor_mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(400, 400)
	floor_mesh.mesh = plane
	add_child(floor_mesh)

	var roof := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = Vector3(size, 0.2, size)
	box.subdivide_width = subdiv
	box.subdivide_depth = subdiv
	roof.mesh = box
	roof.position = Vector3(-size * 0.3, 6.0, -size * 0.3)
	add_child(roof)

	if extras:
		# A tall tower, a thin wall and a thin plate, as casters that reach far toward the sun.
		var tower := MeshInstance3D.new()
		var tower_mesh := BoxMesh.new()
		tower_mesh.size = Vector3(2, 120, 2)
		tower.mesh = tower_mesh
		tower.position = Vector3(20, 60, -30)
		add_child(tower)
		var wall := MeshInstance3D.new()
		var wall_mesh := BoxMesh.new()
		wall_mesh.size = Vector3(0.05, 6, 12)
		wall.mesh = wall_mesh
		wall.position = Vector3(8, 3, -14)
		add_child(wall)
		var plate := MeshInstance3D.new()
		var plate_mesh := QuadMesh.new()
		plate_mesh.size = Vector2(6, 6)
		plate.mesh = plate_mesh
		plate.position = Vector3(5, 20, -22)
		plate.rotation_degrees = Vector3(-90, 0, 0)
		add_child(plate)

	var cam := Camera3D.new()
	cam.position = Vector3(0, 1.7, 0)
	cam.rotation_degrees = Vector3(-10, 0, 0)
	add_child(cam)

	for i in 15:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw

	var img := get_viewport().get_texture().get_image()
	if shot != "":
		img.save_png(shot)
	# A floor point 4 m ahead, well inside the first cascade and below the roof.
	var p := cam.unproject_position(Vector3(-3, 0, -4))
	var c := img.get_pixel(int(p.x), int(p.y))
	var lum := (c.r + c.g + c.b) / 3.0
	# Shaded floor is about 0.2, lit floor about 0.65.
	var ok := lum < 0.4
	print("LARGE_CASTER renderer=", RenderingServer.get_current_rendering_method(), " size=", size, " subdiv=", subdiv, " count=", count, " pancake=", pancake, " floor_lum=", snapped(lum, 0.01), " ", "PASS" if ok else "FAIL")
	get_tree().quit(0 if ok else 1)
