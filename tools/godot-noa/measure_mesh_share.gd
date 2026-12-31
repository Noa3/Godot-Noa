extends SceneTree

# Measures how many bytes of a project are mesh data (vertex, attribute, skin, index, LOD and blend shape arrays) and
# how large the files are that contain them. Prints numbers only, no file names.
#
#   <godot editor> --headless --path <project> --script tools/godot-noa/measure_mesh_share.gd
#
# Run it after the project was imported once. Scenes and meshes are looked at as the export would see them: the imported
# results in res://.godot/imported plus the .res / .tres / .mesh / .scn / .tscn files of the project.

var _seen := {}
var _totals := {"vertex": 0, "attribute": 0, "skin": 0, "index": 0, "lod": 0, "blend": 0, "surfaces": 0, "meshes": 0}
var _file_bytes := 0
var _files_with_mesh := 0
var _all_bytes := 0


func _init() -> void:
	var files: Array[String] = []
	_walk("res://", files)
	_walk("res://.godot/imported", files)
	for path in files:
		_all_bytes += FileAccess.get_file_as_bytes(path).size()
		var res := ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE)
		if res == null:
			continue
		var before: int = _totals["meshes"]
		if res is PackedScene:
			var root: Node = (res as PackedScene).instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
			if root:
				_scan_node(root)
				root.free()
		elif res is Mesh:
			_scan_mesh(res)
		if _totals["meshes"] > before:
			_files_with_mesh += 1
			_file_bytes += FileAccess.get_file_as_bytes(path).size()
	var mesh_bytes: int = _totals["vertex"] + _totals["attribute"] + _totals["skin"] + _totals["index"] + _totals["lod"] + _totals["blend"]
	print("MESH_SHARE: meshes=%d surfaces=%d" % [_totals["meshes"], _totals["surfaces"]])
	print("MESH_SHARE: vertex=%d attribute=%d skin=%d index=%d lod=%d blend=%d total=%d" % [
		_totals["vertex"], _totals["attribute"], _totals["skin"], _totals["index"], _totals["lod"], _totals["blend"], mesh_bytes])
	print("MESH_SHARE: files_with_meshes=%d bytes_in_them=%d bytes_all_scanned=%d" % [_files_with_mesh, _file_bytes, _all_bytes])
	quit()


func _walk(dir: String, out: Array[String]) -> void:
	var d := DirAccess.open(dir)
	if d == null:
		return
	d.list_dir_begin()
	var name := d.get_next()
	while name != "":
		var full := dir.path_join(name)
		if d.current_is_dir():
			if not name.begins_with(".") and dir != "res://.godot/imported":
				_walk(full, out)
		elif name.get_extension() in ["scn", "tscn", "res", "tres", "mesh"]:
			# Inside .godot/imported only the scene and mesh results, nothing else.
			out.append(full)
		name = d.get_next()
	d.list_dir_end()


func _scan_node(n: Node) -> void:
	if n is MeshInstance3D and n.mesh:
		_scan_mesh(n.mesh)
	elif n is MultiMeshInstance3D and n.multimesh and n.multimesh.mesh:
		_scan_mesh(n.multimesh.mesh)
	for c in n.get_children():
		_scan_node(c)


func _scan_mesh(m: Mesh) -> void:
	var id := m.get_instance_id()
	if _seen.has(id) or not (m is ArrayMesh):
		return
	_seen[id] = true
	_totals["meshes"] += 1
	var rid := m.get_rid()
	for s in m.get_surface_count():
		var d: Dictionary = RenderingServer.mesh_get_surface(rid, s)
		_totals["surfaces"] += 1
		_totals["vertex"] += (d.get("vertex_data", PackedByteArray()) as PackedByteArray).size()
		_totals["attribute"] += (d.get("attribute_data", PackedByteArray()) as PackedByteArray).size()
		_totals["skin"] += (d.get("skin_data", PackedByteArray()) as PackedByteArray).size()
		_totals["index"] += (d.get("index_data", PackedByteArray()) as PackedByteArray).size()
		var lods: Array = d.get("lods", [])
		for l in lods:
			_totals["lod"] += _bytes_in(l)
		_totals["blend"] += _bytes_in(d.get("blend_shapes", []))


# Total size of the byte arrays inside a value (a byte array, an array or a dictionary of them).
func _bytes_in(v: Variant) -> int:
	if v is PackedByteArray:
		return v.size()
	var n := 0
	if v is Array:
		for x in v:
			n += _bytes_in(x)
	elif v is Dictionary:
		for k in v:
			n += _bytes_in(v[k])
	return n
