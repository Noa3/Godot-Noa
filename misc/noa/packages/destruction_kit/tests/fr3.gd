extends SceneTree

func open_edges(mesh: ArrayMesh) -> float:
	# A closed surface has no net vector area: the sum of the triangle normals times their areas is zero.
	var net := Vector3.ZERO
	var total := 0.0
	for s in mesh.get_surface_count():
		var v: PackedVector3Array = mesh.surface_get_arrays(s)[Mesh.ARRAY_VERTEX]
		for c in range(0, v.size(), 3):
			var n := (v[c + 2] - v[c]).cross(v[c + 1] - v[c]) * 0.5
			net += n
			total += n.length()
	return net.length() / maxf(total, 1e-9)

func _initialize():
	var box := BoxMesh.new()
	box.size = Vector3(4, 3, 0.3)
	for entry in [["box wall", box], ["sphere", SphereMesh.new()], ["cylinder", CylinderMesh.new()]]:
		var d := FractureTool.fracture(entry[1], 24, 1)
		var bad := 0
		var worst := 0.0
		for m in d.piece_meshes:
			var o := open_edges(m)
			if o > 1e-4:
				bad += 1
				worst = maxf(worst, o)
		print(entry[0], ": ", bad, " of ", d.get_piece_count(), " pieces not closed, worst relative net area ", worst, "; warnings ", FractureTool.last_warnings.size())
	quit()
