@tool
class_name LevelModel
extends RefCounted
## Builds a Level Kit mesh from a script, one call after the other. It adds no second way to model: every call goes
## to LevelShapes, LevelOps and LevelUV, and the result is the same LevelMesh the editor panel edits. What it adds is
## what a script needs and the viewport gives a person for free: ways to pick faces and edges by what they are
## ("the top", "everything that faces +Z", "the sharp edges"), and a check (LevelCheck) that says whether the result
## is a clean closed solid.
##
##   var wall := LevelModel.box(Vector3(6, 3, 0.4))
##   wall.niche(0.5, 0.2, wall.front())    # a recess in the front
##   var tower := LevelModel.prism(Vector3(2, 6, 2), 8).move(Vector3(4, 0, 0))
##   var level := wall.append(tower)
##   print(level.report())                 # OK: 22 vertices, ... or the list of problems
##   var block := level.to_block()         # a LevelBlock3D to add to the scene
##
## Selections are plain arrays of face numbers (use faces_text() to see them). The faces of an operation are its last
## argument and optional: left out, it works on `last_faces`, the faces the previous call made (the moved faces of an
## extrude, the inner faces of an inset). So "inset the top, then push the inner part up" is a chain:
##   m.inset(0.3, m.top()).extrude_out(0.5)
## Every method that changes the model returns the model itself.

var mesh: LevelMesh
## The faces made by the last extrude, inset, subdivide or niche (the moved or inner faces).
var last_faces: Array = []


func _init(from: LevelMesh = null) -> void:
	mesh = from if from != null else LevelMesh.new()


# ---- starting shapes (the same as LevelShapes, pivot in the middle of the floor) ----

static func shape(kind: String, params := {}) -> LevelModel:
	return LevelModel.new(LevelShapes.create(kind, params))


static func box(size: Vector3) -> LevelModel:
	return LevelModel.new(LevelShapes.box(size))


static func plane(size: Vector2) -> LevelModel:
	return LevelModel.new(LevelShapes.plane(size))


## Rises towards -Z.
static func ramp(size: Vector3) -> LevelModel:
	return LevelModel.new(LevelShapes.ramp(size))


## Steps that rise towards -Z.
static func stairs(size: Vector3, steps := 8) -> LevelModel:
	return LevelModel.new(LevelShapes.stairs(size, steps))


## A wall slab with a round arched opening.
static func arch(size: Vector3, segments := 12) -> LevelModel:
	return LevelModel.new(LevelShapes.arch(size, segments, true))


## A wall slab with a square opening.
static func doorway(size: Vector3) -> LevelModel:
	return LevelModel.new(LevelShapes.arch(size, 0, false))


## size.x and size.z are the diameters, size.y the height.
static func cylinder(size: Vector3, sides := 16) -> LevelModel:
	return LevelModel.new(LevelShapes.prism_round(size, sides))


static func prism(size: Vector3, sides := 6) -> LevelModel:
	return LevelModel.new(LevelShapes.prism_round(size, sides))


## A flat outline in the XY plane (any winding, no crossing) pushed depth/2 to both sides along Z.
static func outline(points: PackedVector2Array, depth: float) -> LevelModel:
	return LevelModel.new(LevelShapes.extrude_outline(points, depth))


# ---- moving the whole model ----

func move(by: Vector3) -> LevelModel:
	mesh.transform_vertices(Transform3D(Basis(), by))
	return self


## Scales around the origin. A negative factor mirrors the model; the faces are turned back so they still point outwards.
func scale(by: Vector3) -> LevelModel:
	mesh.transform_vertices(Transform3D(Basis.from_scale(by), Vector3.ZERO))
	if by.x * by.y * by.z < 0.0:
		LevelOps.flip_faces(mesh, range(mesh.faces.size()))
	return self


## Turns around the Y axis (degrees), around the origin.
func rotate_y(degrees: float) -> LevelModel:
	mesh.transform_vertices(Transform3D(Basis(Vector3.UP, deg_to_rad(degrees)), Vector3.ZERO))
	return self


## Puts the model on the floor again (lowest point at y = 0) and, with centre, its middle over the origin.
func ground(centre := true) -> LevelModel:
	var box := mesh.get_aabb()
	var shift := Vector3(0.0, -box.position.y, 0.0)
	if centre:
		shift.x = -(box.position.x + box.size.x * 0.5)
		shift.z = -(box.position.z + box.size.z * 0.5)
	return move(shift)


# ---- picking faces and edges ----

func all_faces() -> Array:
	return range(mesh.faces.size())


## Faces whose normal points within the angle given by min_dot (1 = exactly) of dir.
func faces_facing(dir: Vector3, min_dot := 0.9) -> Array:
	var d := dir.normalized()
	var out: Array = []
	for f in mesh.faces.size():
		if mesh.face_normal(f).dot(d) >= min_dot:
			out.append(f)
	return out


func top() -> Array:
	return faces_facing(Vector3.UP)


func bottom() -> Array:
	return faces_facing(Vector3.DOWN)


## Faces that look towards +Z, -Z, +X and -X.
func front() -> Array:
	return faces_facing(Vector3.BACK)


func back() -> Array:
	return faces_facing(Vector3.FORWARD)


func right() -> Array:
	return faces_facing(Vector3.RIGHT)


func left() -> Array:
	return faces_facing(Vector3.LEFT)


## Faces whose middle is within eps of the height y.
func faces_at_height(y: float, eps := 0.01) -> Array:
	var out: Array = []
	for f in mesh.faces.size():
		if absf(mesh.face_center(f).y - y) <= eps:
			out.append(f)
	return out


## The face whose middle is closest to point.
func face_near(point: Vector3) -> int:
	var best := -1
	var best_d := INF
	for f in mesh.faces.size():
		var d := mesh.face_center(f).distance_squared_to(point)
		if d < best_d:
			best_d = d
			best = f
	return best


func largest_face() -> int:
	var best := -1
	var best_a := -1.0
	for f in mesh.faces.size():
		var a := mesh.face_area(f)
		if a > best_a:
			best_a = a
			best = f
	return best


## Edges (Vector2i of vertex numbers) between two faces whose normals differ by at least min_angle degrees.
func sharp_edges(min_angle := 30.0) -> Array:
	var limit := cos(deg_to_rad(min_angle))
	var out: Array = []
	var map := mesh.edge_face_map()
	for key: int in map:
		var fs: Array = map[key]
		if fs.size() == 2 and mesh.face_normal(fs[0]).dot(mesh.face_normal(fs[1])) <= limit:
			out.append(Vector2i(key >> 32, key & 0xFFFFFFFF))
	return out


## Edges that belong to one of the faces.
func edges_of(faces: Array) -> Array:
	var wanted := {}
	for f: int in faces:
		var loop: PackedInt32Array = mesh.faces[f]
		for i in loop.size():
			wanted[LevelMesh.edge_key(loop[i], loop[(i + 1) % loop.size()])] = true
	var out: Array = []
	for key: int in wanted:
		out.append(Vector2i(key >> 32, key & 0xFFFFFFFF))
	return out


# ---- editing (LevelOps) ----
# The faces are the LAST argument and optional: left out, the operation works on `last_faces`, the faces the
# previous call made. That is what makes chains work: m.inset(0.3, m.top()).extrude_out(0.5).

func _faces_or_last(faces: Array, what: String) -> Array:
	var use := faces if not faces.is_empty() else last_faces
	if use.is_empty():
		push_error("LevelModel.%s: no faces given and the previous call made none" % what)
	return use


## Pushes faces by offset (a vector) and closes the gap with side faces.
func extrude(offset: Vector3, faces: Array = []) -> LevelModel:
	var use := _faces_or_last(faces, "extrude")
	if not use.is_empty():
		last_faces = LevelOps.extrude(mesh, use, offset)
	return self


## Pushes faces out along their average normal by distance (negative pushes in).
func extrude_out(distance: float, faces: Array = []) -> LevelModel:
	var use := _faces_or_last(faces, "extrude_out")
	if use.is_empty():
		return self
	var n := Vector3.ZERO
	for f: int in use:
		n += mesh.face_normal_vector(f)
	return extrude(n.normalized() * distance, use)


## Shrinks faces towards their middle by amount (meters) and fills the ring. last_faces = the inner faces.
func inset(amount: float, faces: Array = []) -> LevelModel:
	var use := _faces_or_last(faces, "inset")
	if not use.is_empty():
		last_faces = LevelOps.inset(mesh, use, amount)
	return self


## A recess (negative depth: a bump): inset by border, then push the inner face in by depth.
func niche(border: float, depth: float, faces: Array = []) -> LevelModel:
	inset(border, faces)
	return extrude_out(-depth, last_faces)


## Splits each face into one quad per corner. last_faces = the new faces.
func subdivide(faces: Array = []) -> LevelModel:
	var use := _faces_or_last(faces, "subdivide")
	if not use.is_empty():
		last_faces = LevelOps.subdivide(mesh, use)
	return self


## Cuts a ring around a quad strip, starting at the edge, at the fraction t of it.
func loop_cut(edge: Vector2i, t := 0.5) -> LevelModel:
	LevelOps.loop_cut(mesh, edge.x, edge.y, t)
	return self


## Bevels the given edges (default: every sharp edge) with a strip of this width. The corners a bevel leaves behind
## are removed, so vertex numbers (and with them any edge you kept) are no longer valid afterwards; face numbers are.
func bevel(width: float, edges: Array = []) -> LevelModel:
	var list := edges if not edges.is_empty() else sharp_edges()
	last_faces = LevelOps.bevel_edges(mesh, list, width)
	mesh.compact()
	return self


func weld(distance := 1e-4) -> LevelModel:
	LevelOps.weld(mesh, distance)
	return self


## Removes vertices that no face uses (bevel and delete can leave some behind). Face numbers do not change.
func clean() -> LevelModel:
	mesh.compact()
	return self


func flip(faces: Array = []) -> LevelModel:
	var use := _faces_or_last(faces, "flip")
	if not use.is_empty():
		LevelOps.flip_faces(mesh, use)
	return self


## Deletes faces (the mesh is open afterwards unless you close it again; LevelCheck says so).
func delete(faces: Array = []) -> LevelModel:
	var use := _faces_or_last(faces, "delete")
	if not use.is_empty():
		LevelOps.delete_faces(mesh, use)
		last_faces = []
	return self


func translate_vertices(vertices: PackedInt32Array, delta: Vector3) -> LevelModel:
	LevelOps.translate_vertices(mesh, vertices, delta)
	return self


## Material slot of the faces (the block's `materials` array decides what slot 0, 1, ... look like).
func material(slot: int, faces: Array = []) -> LevelModel:
	for f: int in _faces_or_last(faces, "material"):
		mesh.face_material[f] = slot
	return self


## Smoothing group of the faces (0 = flat, the same number = one smooth surface).
func smooth(group := 1, faces: Array = []) -> LevelModel:
	for f: int in _faces_or_last(faces, "smooth"):
		mesh.face_smooth[f] = group
	return self


## Adds all faces of another model (moved by offset). The two stay separate pieces: nothing is cut or merged, so
## overlapping solids show through each other. Use weld afterwards when two pieces share corners.
func append(other: LevelModel, offset := Vector3.ZERO) -> LevelModel:
	var o := other.mesh
	var base := mesh.positions.size()
	for p in o.positions:
		mesh.add_vertex(p + offset)
	for f in o.faces.size():
		var loop := PackedInt32Array()
		for v: int in o.faces[f]:
			loop.append(v + base)
		var id := mesh.add_face(loop, o.face_material[f])
		mesh.face_smooth[id] = o.face_smooth[f]
		mesh.face_uv_mode[id] = o.face_uv_mode[f]
		mesh.face_uv_offset[id] = o.face_uv_offset[f]
		mesh.face_uv_scale[id] = o.face_uv_scale[f]
		mesh.face_uv_rotation[id] = o.face_uv_rotation[f]
	return self


func duplicate_model() -> LevelModel:
	return LevelModel.new(mesh.clone())


# ---- looking at the result ----

## The LevelCheck report (a Dictionary, JSON friendly). expect_closed false for a plane or another open mesh.
func check(expect_closed := true) -> Dictionary:
	return LevelCheck.check(mesh, expect_closed)


## One short text: what the model is and what is wrong with it.
func report(expect_closed := true) -> String:
	return LevelCheck.to_text(check(expect_closed))


## One line per face: number, material, normal, middle, area. This is how a script finds the face number it needs.
func faces_text() -> String:
	var lines := PackedStringArray()
	for f in mesh.faces.size():
		var n := mesh.face_normal(f)
		var c := mesh.face_center(f)
		lines.append("face %d  material %d  normal (%.2f, %.2f, %.2f)  middle (%.2f, %.2f, %.2f)  area %.3f" % [
			f, mesh.face_material[f], n.x, n.y, n.z, c.x, c.y, c.z, mesh.face_area(f)])
	return "\n".join(lines)


# ---- results ----

func to_array_mesh(materials: Array = [], uv2 := false) -> ArrayMesh:
	return LevelBuild.to_array_mesh(mesh, materials, uv2)


## A LevelBlock3D with this mesh, ready to add to a scene (editable in the editor).
func to_block(materials: Array[Material] = [], collision := LevelBuild.Collision.TRIMESH) -> LevelBlock3D:
	var block := LevelBlock3D.new()
	block.level_mesh = mesh
	block.materials = materials
	block.collision = collision
	return block


## Saves the LevelMesh as a resource (.tres or .res).
func save(path: String) -> Error:
	return ResourceSaver.save(mesh, path)
