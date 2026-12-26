@tool
class_name LevelBuild
extends RefCounted
## Turns a LevelMesh into things the engine draws and collides with.

enum Collision { NONE, TRIMESH, CONVEX }


## The corner indices (into the face's own loop) of the triangles that fill face f.
static func triangulate_face(m: LevelMesh, f: int) -> PackedInt32Array:
	var loop: PackedInt32Array = m.faces[f]
	var count := loop.size()
	if count < 3:
		return PackedInt32Array()
	if count == 3:
		return PackedInt32Array([0, 1, 2])
	var n := m.face_normal(f)
	var u := n.cross(Vector3.UP if absf(n.y) < 0.9 else Vector3.RIGHT).normalized()
	var w := n.cross(u)
	var flat := PackedVector2Array()
	for v in loop:
		var p := m.positions[v]
		flat.append(Vector2(p.dot(u), p.dot(w)))
	var tris := Geometry2D.triangulate_polygon(flat)
	var out := PackedInt32Array()
	if tris.size() >= 3:
		for t in range(0, tris.size(), 3):
			var a := tris[t]
			var b := tris[t + 1]
			var c := tris[t + 2]
			var cross := (m.positions[loop[b]] - m.positions[loop[a]]).cross(m.positions[loop[c]] - m.positions[loop[a]])
			if cross.dot(n) >= 0.0:
				out.append_array([a, b, c])
			else:
				out.append_array([a, c, b])
	else:
		for i in range(1, count - 1):
			out.append_array([0, i, i + 1])
	return out


## All triangles of the mesh as a flat list of points (three per triangle), for collision.
static func triangle_points(m: LevelMesh) -> PackedVector3Array:
	var out := PackedVector3Array()
	for f in m.faces.size():
		var loop: PackedInt32Array = m.faces[f]
		var tris := triangulate_face(m, f)
		for corner in tris:
			out.append(m.positions[loop[corner]])
	return out


## Builds the drawable mesh: one surface per material slot in use (surface order follows the slot number).
## materials[i] is the material of slot i; slots beyond the array get no material.
## With uv2 the mesh also gets lightmap coordinates (needs the editor, ArrayMesh.lightmap_unwrap).
static func to_array_mesh(m: LevelMesh, materials: Array = [], uv2 := false, uv2_texel := 0.2) -> ArrayMesh:
	var mesh := ArrayMesh.new()
	if m == null or m.faces.is_empty():
		return mesh
	# smooth normals: area-weighted sum per (vertex, smoothing group)
	var sums := {}
	for f in m.faces.size():
		var group := m.face_smooth[f]
		if group == 0:
			continue
		var weighted := m.face_normal_vector(f)
		for v in m.faces[f]:
			var key: int = (v << 24) | group
			sums[key] = sums.get(key, Vector3.ZERO) + weighted
	var slots := {}
	for f in m.faces.size():
		slots[m.face_material[f]] = true
	var slot_ids: Array = slots.keys()
	slot_ids.sort()
	var slot_materials: Array = []
	for slot: int in slot_ids:
		var st := SurfaceTool.new()
		st.begin(Mesh.PRIMITIVE_TRIANGLES)
		for f in m.faces.size():
			if m.face_material[f] != slot:
				continue
			var loop: PackedInt32Array = m.faces[f]
			var flat_normal := m.face_normal(f)
			var axes_of_face := LevelUV.axes(m, f)
			var group := m.face_smooth[f]
			var corner_normal := PackedVector3Array()
			var corner_uv := PackedVector2Array()
			for v in loop:
				var normal := flat_normal
				if group != 0:
					var sum: Vector3 = sums[(v << 24) | group]
					if sum.length_squared() > 1e-12:
						normal = sum.normalized()
				corner_normal.append(normal)
				corner_uv.append(LevelUV.uv_at(m, f, m.positions[v], axes_of_face))
			for corner in triangulate_face(m, f):
				st.set_normal(corner_normal[corner])
				st.set_uv(corner_uv[corner])
				st.add_vertex(m.positions[loop[corner]])
		st.generate_tangents()
		st.commit(mesh)
		slot_materials.append(materials[slot] if slot < materials.size() else null)
	for i in slot_materials.size():
		mesh.surface_set_material(i, slot_materials[i])
	if uv2 and mesh.get_surface_count() > 0:
		var err := mesh.lightmap_unwrap(Transform3D.IDENTITY, uv2_texel)
		if err != OK:
			push_warning("Level Kit: lightmap UVs could not be made (error %d)" % err)
		else:
			# lightmap_unwrap keeps the surfaces in order but not always their materials
			for i in slot_materials.size():
				mesh.surface_set_material(i, slot_materials[i])
	return mesh


static func collision_shape(m: LevelMesh, mode: int) -> Shape3D:
	if m == null or m.faces.is_empty():
		return null
	match mode:
		Collision.TRIMESH:
			var shape := ConcavePolygonShape3D.new()
			shape.data = triangle_points(m)
			return shape
		Collision.CONVEX:
			var shape := ConvexPolygonShape3D.new()
			var used := m.vertices_of_faces(range(m.faces.size()))
			var points := PackedVector3Array()
			for v in used:
				points.append(m.positions[v])
			shape.points = points
			return shape
	return null
