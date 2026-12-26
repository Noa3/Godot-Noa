@tool
class_name LevelMesh
extends Resource
## An editable polygon mesh for blocking out levels.
##
## Positions are in the local space of the node that shows the mesh. A face is a loop of vertex indices,
## counter-clockwise seen from outside, and may have any number of corners (concave outlines are fine,
## the face has to be flat). Faces share vertices; edges are not stored but found from the loops.
## Every face has a material slot, a smoothing group (0 = flat) and its own texture placement.
##
## All editing is done by LevelOps; LevelBuild turns a LevelMesh into an ArrayMesh and collision shapes.

const UV_WORLD := 0 ## texture follows the world axes (walls stay upright, floors run along X and Z)
const UV_FACE := 1 ## texture follows the longest edge of the face

@export var positions := PackedVector3Array()
## One PackedInt32Array of vertex indices per face.
@export var faces: Array = []
@export var face_material := PackedInt32Array()
## 0 = flat shading, faces with the same number above 0 that share a vertex are shaded smooth.
@export var face_smooth := PackedInt32Array()
@export var face_uv_mode := PackedInt32Array()
## Texture offset per face, in texture repeats.
@export var face_uv_offset := PackedVector2Array()
## Texture repeats per meter, (1, 1) means one repeat per meter. Negative values mirror.
@export var face_uv_scale := PackedVector2Array()
## Texture rotation per face in degrees.
@export var face_uv_rotation := PackedFloat32Array()


func face_count() -> int:
	return faces.size()


func add_vertex(p: Vector3) -> int:
	positions.append(p)
	return positions.size() - 1


## Adds a face. When source is a face index its material, smoothing and texture placement are copied.
func add_face(loop: PackedInt32Array, material := 0, source := -1) -> int:
	faces.append(loop)
	if source >= 0:
		face_material.append(face_material[source])
		face_smooth.append(face_smooth[source])
		face_uv_mode.append(face_uv_mode[source])
		face_uv_offset.append(face_uv_offset[source])
		face_uv_scale.append(face_uv_scale[source])
		face_uv_rotation.append(face_uv_rotation[source])
	else:
		face_material.append(material)
		face_smooth.append(0)
		face_uv_mode.append(UV_WORLD)
		face_uv_offset.append(Vector2.ZERO)
		face_uv_scale.append(Vector2.ONE)
		face_uv_rotation.append(0.0)
	return faces.size() - 1


func copy_face_params(dst: int, src: int) -> void:
	face_material[dst] = face_material[src]
	face_smooth[dst] = face_smooth[src]
	face_uv_mode[dst] = face_uv_mode[src]
	face_uv_offset[dst] = face_uv_offset[src]
	face_uv_scale[dst] = face_uv_scale[src]
	face_uv_rotation[dst] = face_uv_rotation[src]


## Removes faces by index. Vertices stay until compact() is called.
func remove_faces(ids: Array) -> void:
	var sorted := ids.duplicate()
	sorted.sort()
	var last := -1
	for i in range(sorted.size() - 1, -1, -1):
		var f: int = sorted[i]
		if f == last or f < 0 or f >= faces.size():
			continue
		last = f
		faces.remove_at(f)
		face_material.remove_at(f)
		face_smooth.remove_at(f)
		face_uv_mode.remove_at(f)
		face_uv_offset.remove_at(f)
		face_uv_scale.remove_at(f)
		face_uv_rotation.remove_at(f)


## Drops vertices no face uses and renumbers the rest. Returns the number of vertices removed.
func compact() -> int:
	var remap := PackedInt32Array()
	remap.resize(positions.size())
	remap.fill(-1)
	for loop: PackedInt32Array in faces:
		for v in loop:
			remap[v] = 0
	var kept := PackedVector3Array()
	for i in positions.size():
		if remap[i] == 0:
			remap[i] = kept.size()
			kept.append(positions[i])
	var removed := positions.size() - kept.size()
	if removed == 0:
		return 0
	for f in faces.size():
		var loop: PackedInt32Array = faces[f]
		var out := PackedInt32Array()
		for v in loop:
			out.append(remap[v])
		faces[f] = out
	positions = kept
	return removed


# ---- geometry of faces ----

## Newell's vector: the face normal scaled by twice the face area.
func face_normal_vector(f: int) -> Vector3:
	var loop: PackedInt32Array = faces[f]
	var n := Vector3.ZERO
	var count := loop.size()
	for i in count:
		var a := positions[loop[i]]
		var b := positions[loop[(i + 1) % count]]
		n.x += (a.y - b.y) * (a.z + b.z)
		n.y += (a.z - b.z) * (a.x + b.x)
		n.z += (a.x - b.x) * (a.y + b.y)
	return n


func face_normal(f: int) -> Vector3:
	var n := face_normal_vector(f)
	return n.normalized() if n.length_squared() > 1e-20 else Vector3.UP


func face_area(f: int) -> float:
	return face_normal_vector(f).length() * 0.5


func face_center(f: int) -> Vector3:
	var loop: PackedInt32Array = faces[f]
	var sum := Vector3.ZERO
	for v in loop:
		sum += positions[v]
	return sum / maxf(1.0, loop.size())


## The vertices of the given faces, each once.
func vertices_of_faces(ids: Array) -> PackedInt32Array:
	var seen := {}
	var out := PackedInt32Array()
	for f: int in ids:
		for v in faces[f]:
			if not seen.has(v):
				seen[v] = true
				out.append(v)
	return out


## Every edge once, as Vector2i(smaller index, larger index).
func unique_edges() -> Array:
	var seen := {}
	var out: Array = []
	for loop: PackedInt32Array in faces:
		var count := loop.size()
		for i in count:
			var a := loop[i]
			var b := loop[(i + 1) % count]
			var key := edge_key(a, b)
			if not seen.has(key):
				seen[key] = true
				out.append(Vector2i(mini(a, b), maxi(a, b)))
	return out


## Key of a directed edge a -> b.
static func dkey(a: int, b: int) -> int:
	return (a << 32) | b


## Key of the edge between a and b regardless of direction.
static func edge_key(a: int, b: int) -> int:
	return (mini(a, b) << 32) | maxi(a, b)


## Directed edge -> face that has the edge in its loop (the last one if an edge is used twice).
func directed_edge_map() -> Dictionary:
	var map := {}
	for f in faces.size():
		var loop: PackedInt32Array = faces[f]
		var count := loop.size()
		for i in count:
			map[dkey(loop[i], loop[(i + 1) % count])] = f
	return map


## Undirected edge -> Array of the faces that use it.
func edge_face_map() -> Dictionary:
	var map := {}
	for f in faces.size():
		var loop: PackedInt32Array = faces[f]
		var count := loop.size()
		for i in count:
			var key := edge_key(loop[i], loop[(i + 1) % count])
			if map.has(key):
				map[key].append(f)
			else:
				map[key] = [f]
	return map


## True when every edge is used by exactly two faces, once in each direction (a closed solid).
func is_watertight() -> bool:
	if faces.is_empty():
		return false
	var seen := {}
	for loop: PackedInt32Array in faces:
		var count := loop.size()
		for i in count:
			var key := dkey(loop[i], loop[(i + 1) % count])
			if seen.has(key):
				return false
			seen[key] = true
	for key: int in seen:
		if not seen.has(dkey(key & 0xFFFFFFFF, key >> 32)):
			return false
	return true


## The enclosed volume (positive when the faces point outwards).
func signed_volume() -> float:
	var volume := 0.0
	for loop: PackedInt32Array in faces:
		var p0 := positions[loop[0]]
		for i in range(1, loop.size() - 1):
			volume += p0.dot(positions[loop[i]].cross(positions[loop[i + 1]]))
	return volume / 6.0


func get_aabb() -> AABB:
	if positions.is_empty():
		return AABB()
	var box := AABB(positions[0], Vector3.ZERO)
	for p in positions:
		box = box.expand(p)
	return box


func transform_vertices(t: Transform3D) -> void:
	for i in positions.size():
		positions[i] = t * positions[i]


# ---- undo ----

func snapshot() -> Dictionary:
	var loops: Array = []
	for loop: PackedInt32Array in faces:
		loops.append(loop.duplicate())
	return {
		"positions": positions.duplicate(),
		"faces": loops,
		"face_material": face_material.duplicate(),
		"face_smooth": face_smooth.duplicate(),
		"face_uv_mode": face_uv_mode.duplicate(),
		"face_uv_offset": face_uv_offset.duplicate(),
		"face_uv_scale": face_uv_scale.duplicate(),
		"face_uv_rotation": face_uv_rotation.duplicate(),
	}


func restore(snap: Dictionary) -> void:
	positions = snap["positions"].duplicate()
	var loops: Array = []
	for loop: PackedInt32Array in snap["faces"]:
		loops.append(loop.duplicate())
	faces = loops
	face_material = snap["face_material"].duplicate()
	face_smooth = snap["face_smooth"].duplicate()
	face_uv_mode = snap["face_uv_mode"].duplicate()
	face_uv_offset = snap["face_uv_offset"].duplicate()
	face_uv_scale = snap["face_uv_scale"].duplicate()
	face_uv_rotation = snap["face_uv_rotation"].duplicate()
	emit_changed()


func clone() -> LevelMesh:
	var copy := LevelMesh.new()
	copy.restore(snapshot())
	return copy
