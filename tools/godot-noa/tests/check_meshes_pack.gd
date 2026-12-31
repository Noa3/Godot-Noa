extends SceneTree

# Loads every imported scene and mesh from the pack given after "--" and prints what the game gets:
#   MESH:<file>:<surfaces>:<md5 over all surface arrays and node names>   and   LOAD: total milliseconds of 5 loads.

func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.is_empty() or not ProjectSettings.load_resource_pack(args[0]):
		print("MESH:ERROR:no pack")
		quit(1)
		return
	var files: Array[String] = []
	var d := DirAccess.open("res://.godot/imported")
	if d == null:
		print("MESH:ERROR:no imported folder")
		quit(1)
		return
	for f in d.get_files():
		if f.ends_with(".scn") or f.ends_with(".mesh"):
			files.append(f)
	files.sort()
	var started := Time.get_ticks_usec()
	for rep in 5:
		for f in files:
			ResourceLoader.load("res://.godot/imported/" + f, "", ResourceLoader.CACHE_MODE_IGNORE)
	print("LOAD: ", (Time.get_ticks_usec() - started) / 1000, " ms for ", files.size(), " files x 5")
	for f in files:
		var res := ResourceLoader.load("res://.godot/imported/" + f, "", ResourceLoader.CACHE_MODE_IGNORE)
		var meshes: Array[ArrayMesh] = []
		var names := ""
		if res is ArrayMesh:
			meshes.append(res)
		elif res is PackedScene:
			var root: Node = (res as PackedScene).instantiate()
			_walk(root, meshes)
			names = _names(root)
			root.free()
		var ctx := HashingContext.new()
		ctx.start(HashingContext.HASH_MD5)
		ctx.update(names.to_utf8_buffer())
		var surfaces := 0
		for m in meshes:
			for s in m.get_surface_count():
				surfaces += 1
				var sd: Dictionary = RenderingServer.mesh_get_surface(m.get_rid(), s)
				for k in sd.keys():
					var v: Variant = sd[k]
					ctx.update(str(k).to_utf8_buffer())
					_hash(ctx, v)
		print("MESH:", f.get_slice("-", 0), ":", surfaces, ":", ctx.finish().hex_encode())
	quit()


func _hash(ctx: HashingContext, v: Variant) -> void:
	if v is PackedByteArray:
		ctx.update(v)
	elif v is Array:
		for x in v:
			_hash(ctx, x)
	elif v is Dictionary:
		for k in v:
			ctx.update(str(k).to_utf8_buffer())
			_hash(ctx, v[k])
	elif v is Object:
		pass
	else:
		ctx.update(var_to_bytes(v))


func _walk(n: Node, out: Array[ArrayMesh]) -> void:
	if n is MeshInstance3D and n.mesh is ArrayMesh:
		out.append(n.mesh)
	for c in n.get_children():
		_walk(c, out)


func _names(n: Node) -> String:
	var s := n.name + ":" + n.get_class()
	for c in n.get_children():
		s += "(" + _names(c) + ")"
	return s
