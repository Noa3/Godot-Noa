@tool
class_name LevelCheck
extends RefCounted
## Checks a LevelMesh for the mistakes that make a model unusable and reports them as numbers, so a script (or an
## agent that cannot look at the viewport) can tell "closed, outward facing, no junk" from "has holes".
##
## check(mesh) returns a Dictionary, also valid as JSON (see to_json):
##   ok                  true when `issues` is empty
##   vertices, faces, triangles, edges, shells (separate pieces)
##   watertight          every edge is used by exactly two faces, once in each direction
##   open_edges          edges with one face (holes), non_manifold_edges: more than two faces,
##   inconsistent_edges  two faces run the edge in the same direction (one of them is flipped)
##   volume, area        enclosed volume (negative when the faces point inwards) and surface area
##   aabb                {position: [x, y, z], size: [x, y, z]}
##   degenerate_faces, non_planar_faces   face numbers
##   duplicate_vertices, unused_vertices  counts
##   materials           {slot: number of faces}
##   issues              short sentences, empty when everything is fine

const PLANAR_TOLERANCE := 0.01 ## largest distance of a corner from the plane of its face, in meters
const DEGENERATE_AREA := 1e-8
const DUPLICATE_DISTANCE := 1e-5


## expect_closed: false for a deliberately open mesh such as a plane, then holes are not reported.
static func check(m: LevelMesh, expect_closed := true) -> Dictionary:
	var out := {}
	var issues: Array[String] = []
	out["vertices"] = m.positions.size()
	out["faces"] = m.faces.size()
	var triangles := 0
	for loop: PackedInt32Array in m.faces:
		triangles += maxi(loop.size() - 2, 0)
	out["triangles"] = triangles

	var directed := {} # directed edge -> number of faces
	var faces_of := {} # undirected edge -> number of faces
	var used := {}
	for loop: PackedInt32Array in m.faces:
		var count := loop.size()
		for i in count:
			var a := loop[i]
			var b := loop[(i + 1) % count]
			used[a] = true
			var dk := LevelMesh.dkey(a, b)
			directed[dk] = int(directed.get(dk, 0)) + 1
			var ek := LevelMesh.edge_key(a, b)
			faces_of[ek] = int(faces_of.get(ek, 0)) + 1
	var open_edges := 0
	var non_manifold := 0
	var inconsistent := 0
	for ek: int in faces_of:
		var n: int = faces_of[ek]
		if n == 1:
			open_edges += 1
		elif n > 2:
			non_manifold += 1
	for dk: int in directed:
		if int(directed[dk]) > 1:
			inconsistent += 1
	out["edges"] = faces_of.size()
	out["open_edges"] = open_edges
	out["non_manifold_edges"] = non_manifold
	out["inconsistent_edges"] = inconsistent
	var watertight := m.is_watertight()
	out["watertight"] = watertight
	out["shells"] = _shells(m)

	var volume := m.signed_volume()
	var area := 0.0
	var degenerate: Array = []
	var non_planar: Array = []
	for f in m.faces.size():
		var a := m.face_area(f)
		area += a
		if a < DEGENERATE_AREA:
			degenerate.append(f)
			continue
		var loop: PackedInt32Array = m.faces[f]
		if loop.size() > 3:
			var n := m.face_normal(f)
			var origin := m.positions[loop[0]]
			var worst := 0.0
			for v in loop:
				worst = maxf(worst, absf(n.dot(m.positions[v] - origin)))
			if worst > PLANAR_TOLERANCE:
				non_planar.append(f)
	out["volume"] = volume
	out["area"] = area
	out["degenerate_faces"] = degenerate
	out["non_planar_faces"] = non_planar
	var box := m.get_aabb()
	out["aabb"] = {"position": _v(box.position), "size": _v(box.size)}

	var duplicates := _duplicate_vertices(m)
	out["duplicate_vertices"] = duplicates
	out["unused_vertices"] = m.positions.size() - used.size()
	var materials := {}
	for f in m.faces.size():
		var slot := str(m.face_material[f]) if f < m.face_material.size() else "0"
		materials[slot] = int(materials.get(slot, 0)) + 1
	out["materials"] = materials

	if m.faces.is_empty():
		issues.append("the mesh has no faces")
	if non_manifold > 0:
		issues.append("%d edges are shared by more than two faces" % non_manifold)
	if inconsistent > 0:
		issues.append("%d edges are run in the same direction by two faces (a face is flipped; try flip on one of them)" % inconsistent)
	if expect_closed and open_edges > 0:
		issues.append("%d open edges: the mesh has holes (a face was deleted, or two shells touch without being welded)" % open_edges)
	if expect_closed and watertight and volume < 0.0:
		issues.append("the faces point inwards (volume %.3f): flip all faces" % volume)
	if not degenerate.is_empty():
		issues.append("%d faces have no area" % degenerate.size())
	if not non_planar.is_empty():
		issues.append("%d faces are not flat (more than %.0f mm off the plane)" % [non_planar.size(), PLANAR_TOLERANCE * 1000.0])
	if duplicates > 0:
		issues.append("%d vertices sit on top of another vertex (weld them)" % duplicates)
	if used.size() < m.positions.size():
		issues.append("%d vertices belong to no face" % (m.positions.size() - used.size()))
	out["issues"] = issues
	out["ok"] = issues.is_empty()
	return out


static func to_json(report: Dictionary) -> String:
	return JSON.stringify(report, "", true)


## A few lines for people: what the mesh is and what is wrong with it.
static func to_text(report: Dictionary) -> String:
	var aabb: Dictionary = report["aabb"]
	var size: Array = aabb["size"]
	var t := "%s: %d vertices, %d faces, %d shell(s), %.2f x %.2f x %.2f m, volume %.3f, area %.3f" % [
		"OK" if report["ok"] else "PROBLEMS", report["vertices"], report["faces"], report["shells"],
		size[0], size[1], size[2], report["volume"], report["area"]]
	t += ", watertight" if report["watertight"] else ", not watertight"
	for issue: String in report["issues"]:
		t += "\n  - " + issue
	return t


static func _v(v: Vector3) -> Array:
	return [snappedf(v.x, 1e-6), snappedf(v.y, 1e-6), snappedf(v.z, 1e-6)]


## Pieces that are not connected by a shared vertex.
static func _shells(m: LevelMesh) -> int:
	var parent := {}
	for loop: PackedInt32Array in m.faces:
		for v in loop:
			if not parent.has(v):
				parent[v] = v
	for loop: PackedInt32Array in m.faces:
		var root := _find(parent, loop[0])
		for v in loop:
			var r := _find(parent, v)
			if r != root:
				parent[r] = root
	var roots := {}
	for v: int in parent:
		roots[_find(parent, v)] = true
	return roots.size()


static func _find(parent: Dictionary, v: int) -> int:
	while int(parent[v]) != v:
		parent[v] = parent[int(parent[v])]
		v = int(parent[v])
	return v


static func _duplicate_vertices(m: LevelMesh) -> int:
	var cell := DUPLICATE_DISTANCE * 4.0
	var seen := {}
	var count := 0
	for p in m.positions:
		var key := Vector3i((p / cell).round())
		if seen.has(key):
			count += 1
		else:
			seen[key] = true
	return count
