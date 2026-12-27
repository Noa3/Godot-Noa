extends SceneTree

# Writes the test scenes: s.tscn has an L-shaped mesh saved in the scene (GI mode Dynamic), g.tscn a second L from the imported l.obj
# and a box (a box needs no field). Run once, the results are in the repository:
#   godot --headless --path tests/bblight_export --script make_scenes.gd
#   godot --headless --path tests/bblight_export --import
#   godot --headless --path tests/bblight_export --script make_scenes.gd -- --second

func _l_mesh(p_thick: float) -> ArrayMesh:
	var outline := PackedVector2Array([Vector2(0, 0), Vector2(1.6, 0), Vector2(1.6, 0.5), Vector2(0.5, 0.5), Vector2(0.5, 2.2), Vector2(0, 2.2)])
	var tri := Geometry2D.triangulate_polygon(outline)
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for i in range(0, tri.size(), 3):
		for k in [0, 1, 2]:
			var p := outline[tri[i + k]]
			st.add_vertex(Vector3(p.x, p.y, p_thick))
		for k in [0, 2, 1]:
			var p := outline[tri[i + k]]
			st.add_vertex(Vector3(p.x, p.y, -p_thick))
	for i in outline.size():
		var a := outline[i]
		var b := outline[(i + 1) % outline.size()]
		for v in [Vector3(a.x, a.y, p_thick), Vector3(b.x, b.y, p_thick), Vector3(b.x, b.y, -p_thick), Vector3(a.x, a.y, p_thick), Vector3(b.x, b.y, -p_thick), Vector3(a.x, a.y, -p_thick)]:
			st.add_vertex(v)
	st.generate_normals()
	return st.commit()

func _save_scene(p_root: Node, p_path: String) -> void:
	var ps := PackedScene.new()
	ps.pack(p_root)
	print("SAVE ", p_path, " ", ResourceSaver.save(ps, p_path))

func _write_obj(p_mesh: ArrayMesh, p_path: String) -> void:
	var arrays := p_mesh.surface_get_arrays(0)
	var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var text := "o L2\n"
	for v in verts:
		text += "v %f %f %f\n" % [v.x, v.y, v.z]
	for i in range(0, verts.size(), 3):
		text += "f %d %d %d\n" % [i + 1, i + 2, i + 3]
	var f := FileAccess.open(p_path, FileAccess.WRITE)
	f.store_string(text)
	f.close()

func _init() -> void:
	if "--second" in OS.get_cmdline_user_args():
		# After the import: the scene with the imported l.obj (another L) and a box.
		var scene_root := Node3D.new()
		scene_root.name = "G"
		var imported := MeshInstance3D.new()
		imported.name = "L2"
		imported.mesh = load("res://l.obj")
		imported.gi_mode = GeometryInstance3D.GI_MODE_DYNAMIC
		scene_root.add_child(imported)
		imported.owner = scene_root
		var box := MeshInstance3D.new()
		box.name = "Box"
		var bm := BoxMesh.new()
		bm.size = Vector3(1, 1, 1)
		box.mesh = bm
		box.gi_mode = GeometryInstance3D.GI_MODE_DYNAMIC
		scene_root.add_child(box)
		box.owner = scene_root
		_save_scene(scene_root, "res://g.tscn")
		quit()
		return

	var root := Node3D.new()
	root.name = "R"
	var mi := MeshInstance3D.new()
	mi.name = "L"
	mi.mesh = _l_mesh(0.25)
	mi.gi_mode = GeometryInstance3D.GI_MODE_DYNAMIC
	root.add_child(mi)
	mi.owner = root
	_save_scene(root, "res://s.tscn")
	_write_obj(_l_mesh(0.2), "res://l.obj")
	quit()
