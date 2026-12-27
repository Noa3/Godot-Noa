extends Node3D

# Test that drops cross the seams between islands of the UV2 layout. A vertical wall (40 x 80 mm) is built twice: once with a
# continuous UV2 and once cut in the middle into two islands (top and bottom, far apart in UV, duplicated vertices on the cut).
# Drops must run over the cut: SEAM lines print the number of seam crossings and the wet texels in the lower half of the map
# for both walls; the cut wall must show crossings > 0 and a similar amount of wetness below the cut.
# User arguments (after "--"): --size=1024 --amount=0.8 --seconds=8

const W := 40.0
const H := 80.0
const NX := 20
const NY := 40

func _wall(cut: bool) -> ArrayMesh:
	var verts := PackedVector3Array()
	var uvs := PackedVector2Array()
	var nors := PackedVector3Array()
	var idx := PackedInt32Array()
	var mid := NY / 2
	# rows 0..mid belong to the top island, rows mid..NY to the bottom one; with a cut, row mid exists twice
	var row_vertex := {}
	for j in NY + 1:
		for island in (2 if (cut and j == mid) else 1):
			for i in NX + 1:
				var fx := float(i) / NX
				var y := (1.0 - float(j) / NY * 2.0) * H * 0.5
				var x := (fx * 2.0 - 1.0) * W * 0.5
				verts.append(Vector3(x, y, 0.0) * 0.001)
				nors.append(Vector3(0, 0, 1))
				var u := 0.1 + fx * 0.4
				var v := float(j) / NY * 0.8 + 0.1
				if cut:
					var bottom := (j > mid) or (j == mid and island == 1)
					v = (0.55 + float(j - mid) / (NY - mid) * 0.4) if bottom else (0.05 + float(j) / mid * 0.4)
				uvs.append(Vector2(u, v))
				row_vertex[Vector3i(i, j, island)] = verts.size() - 1
	for j in NY:
		for i in NX:
			var j0 := j
			var j1 := j + 1
			var is0 := 0
			var is1 := 0
			if cut and j0 == mid:
				is0 = 1 # the row j == mid exists twice: copy 0 closes the top island, copy 1 opens the bottom one
			var a: int = row_vertex[Vector3i(i, j0, is0)]
			var b: int = row_vertex[Vector3i(i + 1, j0, is0)]
			var c: int = row_vertex[Vector3i(i, j1, is1)]
			var d: int = row_vertex[Vector3i(i + 1, j1, is1)]
			idx.append_array([a, c, b, b, c, d])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_NORMAL] = nors
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_TEX_UV2] = uvs
	arrays[Mesh.ARRAY_INDEX] = idx
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return m

func _args() -> Dictionary:
	var d := {}
	for a in OS.get_cmdline_user_args():
		var kv := a.trim_prefix("--").split("=")
		d[kv[0]] = kv[1] if kv.size() > 1 else "1"
	return d

func _run(cut: bool, a: Dictionary) -> Dictionary:
	var mi := MeshInstance3D.new()
	mi.mesh = _wall(cut)
	var mat := SkinMaterial.new()
	mi.set_surface_override_material(0, mat)
	add_child(mi)
	var sw := SkinSweat.new()
	sw.map_size = SkinSweat.MAP_SIZE_1024 if int(a.get("size", "1024")) == 1024 else SkinSweat.MAP_SIZE_2048
	sw.amount = float(a.get("amount", "0.8"))
	sw.density = 2.0
	sw.random_seed = 5
	sw.running = false
	add_child(sw)
	sw.target = sw.get_path_to(mi)
	sw.simulate(float(a.get("seconds", "8")))
	var st := sw.get_statistics()
	var img := sw.get_sweat_texture().get_image()
	var lower := 0
	var upper := 0
	var h := img.get_height()
	for y in range(0, h, 2):
		for x in range(0, img.get_width(), 2):
			if img.get_pixel(x, y).a > 0.05:
				# cut wall: top island v 0.05..0.45, bottom island v 0.55..0.95; continuous wall: v 0.1..0.9, middle at 0.5
				if float(y) / h > 0.5:
					lower += 1
				else:
					upper += 1
	var out := {"stats": st, "lower": lower, "upper": upper}
	mi.queue_free()
	sw.queue_free()
	return out

func _ready() -> void:
	var a := _args()
	var whole := _run(false, a)
	var cut := _run(true, a)
	print("SEAM continuous crossings=%d drops=%d wet_upper=%d wet_lower=%d" % [whole.stats.seam_crossings, whole.stats.drops, whole.upper, whole.lower])
	print("SEAM cut        crossings=%d drops=%d wet_upper=%d wet_lower=%d" % [cut.stats.seam_crossings, cut.stats.drops, cut.upper, cut.lower])
	var ok: bool = cut.stats.seam_crossings > 0 and cut.lower > 0.4 * whole.lower
	print("SEAM result ok=%s" % str(ok))
	get_tree().quit()
