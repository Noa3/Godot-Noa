extends SceneTree

# Library level checks of the mesh codec (run by test_mesh_codec.py inside the test project):
#  * every surface of every imported mesh and of a generated high resolution sphere round-trips bit-identical,
#  * damaged surfaces (random byte changes, cut off arrays, wrong sizes) are refused or give some surface, never a crash.
# Prints CODEC: lines.

const FUZZ_RUNS := 3000

var _checked := 0
var _packed := 0
var _bad := 0
var _in_bytes := 0
var _out_bytes := 0
var _kinds := {}


func _init() -> void:
	var meshes: Array[ArrayMesh] = []
	_collect_imported(meshes)
	var sphere := SphereMesh.new()
	sphere.radial_segments = 256
	sphere.rings = 128
	var am := ArrayMesh.new()
	am.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, sphere.get_mesh_arrays())
	meshes.append(am)
	print("CODEC: meshes=", meshes.size())

	var packed_surfaces: Array[Dictionary] = []
	for m in meshes:
		var surfaces: Array = m.get("_surfaces")
		for d: Dictionary in surfaces:
			_checked += 1
			var e: Dictionary = GodotNoaMeshCodec.encode_surface(d)
			if not e.has("noa_codec"):
				continue
			_packed += 1
			_in_bytes += _bytes_in(d)
			_out_bytes += _bytes_in(e)
			var r: Dictionary = GodotNoaMeshCodec.decode_surface(e)
			if not _same(d, r):
				_bad += 1
				print("CODEC: MISMATCH in surface ", _checked)
			packed_surfaces.append(e)
	print("CODEC: surfaces=", _checked, " packed=", _packed, " mismatches=", _bad, " bytes ", _in_bytes, " -> ", _out_bytes)

	var rng := RandomNumberGenerator.new()
	rng.seed = 12345
	var accepted := 0
	var refused := 0
	for i in FUZZ_RUNS:
		var e: Dictionary = packed_surfaces[rng.randi() % packed_surfaces.size()].duplicate(false)
		var keys: Array = []
		for k in e:
			if str(k).ends_with("_enc"):
				keys.append(k)
		if keys.is_empty():
			continue
		var key = keys[rng.randi() % keys.size()]
		var v: Variant = e[key]
		var mode := rng.randi() % 4
		var arrays: Array = []
		if v is PackedByteArray:
			arrays = [v]
		elif v is Array:
			arrays = (v as Array).duplicate()
		if arrays.is_empty():
			continue
		var which := rng.randi() % arrays.size()
		var item: Variant = arrays[which]
		if item is Array:  # LODs: [edge_length, bytes, ...]
			var lod_array: Array = (item as Array).duplicate()
			var idx: int = (rng.randi() % (lod_array.size() / 2)) * 2 + 1
			var inner: PackedByteArray = lod_array[idx]
			lod_array[idx] = _damage(inner, mode, rng)
			item = lod_array
		elif item is PackedByteArray:
			item = _damage(item, mode, rng)
		arrays[which] = item
		e[key] = arrays[0] if v is PackedByteArray else arrays
		if mode == 3 and rng.randi() % 3 == 0:
			e["vertex_count"] = int(e["vertex_count"]) + (rng.randi() % 5) - 2  # lies about the counts
		var r: Dictionary = GodotNoaMeshCodec.decode_surface(e, true)
		if r.is_empty():
			refused += 1
		else:
			accepted += 1
	print("CODEC: fuzz runs=", FUZZ_RUNS, " refused=", refused, " accepted=", accepted)
	print("CODEC: done")
	quit()


func _damage(b: PackedByteArray, mode: int, rng: RandomNumberGenerator) -> PackedByteArray:
	var c := b.duplicate()
	if c.size() == 0:
		return c
	match mode:
		0:  # a few bytes changed
			for j in 1 + rng.randi() % 3:
				c[rng.randi() % c.size()] = rng.randi() % 256
		1:  # cut off
			c = c.slice(0, rng.randi() % c.size())
		2:  # header bytes changed
			for j in 1 + rng.randi() % 2:
				c[rng.randi() % mini(c.size(), 17)] = rng.randi() % 256
		3:  # garbage added at the end
			c.append_array(PackedByteArray([rng.randi() % 256, 1, 2, 3]))
	return c


func _collect_imported(out: Array[ArrayMesh]) -> void:
	var d := DirAccess.open("res://.godot/imported")
	if d == null:
		return
	for f in d.get_files():
		if f.ends_with(".scn") or f.ends_with(".mesh"):
			var res := ResourceLoader.load("res://.godot/imported/" + f, "", ResourceLoader.CACHE_MODE_IGNORE)
			if res is ArrayMesh:
				out.append(res)
			elif res is PackedScene:
				_nodes((res as PackedScene).instantiate(), out)


func _nodes(n: Node, out: Array[ArrayMesh]) -> void:
	if n is MeshInstance3D and n.mesh is ArrayMesh and not out.has(n.mesh):
		out.append(n.mesh)
	for c in n.get_children():
		_nodes(c, out)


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


func _same(a: Dictionary, b: Dictionary) -> bool:
	if a.size() != b.size():
		return false
	for k in a:
		if not b.has(k) or typeof(a[k]) != typeof(b[k]):
			return false
		if a[k] is Array:
			if a[k].size() != b[k].size():
				return false
			for i in a[k].size():
				if a[k][i] != b[k][i]:
					return false
		elif a[k] != b[k]:
			return false
	return true
