class_name SoftMeshData
extends RefCounted
## The vertex data of a mesh that a [SoftBodyRig3D] needs, read once from the mesh's surfaces.

## Vertex count of every surface.
var counts := PackedInt32Array()
## Positions per surface (mesh space) and all of them in one array.
var surface_positions: Array[PackedVector3Array] = []
var all_positions := PackedVector3Array()
## Skin: bones and weights per vertex (bones_per_vertex entries each, 0 = unskinned).
var bones_per_vertex := 0
var all_bones := PackedInt32Array()
var all_bone_weights := PackedFloat32Array()
## Surface arrays as returned by [method Mesh.surface_get_arrays] (kept for rebuilding the mesh).
var surface_arrays: Array = []


static func from_mesh(mesh: Mesh) -> SoftMeshData:
	var data := SoftMeshData.new()
	for s in mesh.get_surface_count():
		var arrays := mesh.surface_get_arrays(s)
		data.surface_arrays.append(arrays)
		var positions: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		data.counts.append(positions.size())
		data.surface_positions.append(positions)
		data.all_positions.append_array(positions)
		var bones: PackedInt32Array = arrays[Mesh.ARRAY_BONES] if arrays[Mesh.ARRAY_BONES] != null else PackedInt32Array()
		var weights: PackedFloat32Array = arrays[Mesh.ARRAY_WEIGHTS] if arrays[Mesh.ARRAY_WEIGHTS] != null else PackedFloat32Array()
		if bones.size() > 0 and positions.size() > 0:
			var per_vertex := bones.size() / positions.size()
			if data.bones_per_vertex == 0:
				data.bones_per_vertex = per_vertex
			if per_vertex == data.bones_per_vertex:
				data.all_bones.append_array(bones)
				data.all_bone_weights.append_array(weights)
				continue
		# An unskinned surface in a skinned mesh: weight 0 everywhere.
		if data.bones_per_vertex > 0:
			var pad := PackedInt32Array()
			pad.resize(positions.size() * data.bones_per_vertex)
			var pad_w := PackedFloat32Array()
			pad_w.resize(positions.size() * data.bones_per_vertex)
			data.all_bones.append_array(pad)
			data.all_bone_weights.append_array(pad_w)
	if data.all_bones.size() != data.all_positions.size() * data.bones_per_vertex:
		# Mixed or missing skin data: treat the mesh as unskinned.
		data.bones_per_vertex = 0
		data.all_bones = PackedInt32Array()
		data.all_bone_weights = PackedFloat32Array()
	return data


func is_skinned() -> bool:
	return bones_per_vertex > 0
