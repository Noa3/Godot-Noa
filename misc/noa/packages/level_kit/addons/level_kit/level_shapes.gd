@tool
class_name LevelShapes
extends RefCounted
## Starting shapes for blocking out levels. Every shape is a closed LevelMesh with its pivot in the
## middle of the floor (x and z centred, y = 0 is the underside), faces pointing outwards.

const KINDS := ["box", "plane", "ramp", "stairs", "arch", "doorway", "cylinder", "prism"]


## Creates a shape by name. params may hold "size" (Vector3, overall width, height and depth) and
## "steps" / "segments" / "sides" where the shape has them; missing values get a sensible default.
static func create(kind: String, params := {}) -> LevelMesh:
	match kind:
		"box":
			return box(params.get("size", Vector3(2, 2, 2)))
		"plane":
			var size: Vector3 = params.get("size", Vector3(4, 0, 4))
			return plane(Vector2(size.x, size.z))
		"ramp":
			return ramp(params.get("size", Vector3(2, 1, 4)))
		"stairs":
			return stairs(params.get("size", Vector3(2, 2, 4)), params.get("steps", 8))
		"arch":
			return arch(params.get("size", Vector3(4, 4, 0.5)), params.get("segments", 12), true)
		"doorway":
			return arch(params.get("size", Vector3(3, 3, 0.4)), 0, false)
		"cylinder":
			return prism_round(params.get("size", Vector3(2, 2, 2)), params.get("sides", 16))
		"prism":
			return prism_round(params.get("size", Vector3(2, 2, 2)), params.get("sides", 6))
	push_warning("LevelShapes: unknown shape '%s'" % kind)
	return box(Vector3(2, 2, 2))


static func box(size: Vector3) -> LevelMesh:
	var outline := PackedVector2Array([
		Vector2(-size.x * 0.5, 0), Vector2(size.x * 0.5, 0),
		Vector2(size.x * 0.5, size.y), Vector2(-size.x * 0.5, size.y)])
	return extrude_outline(outline, size.z)


## A single flat face on the floor, facing up.
static func plane(size: Vector2) -> LevelMesh:
	var m := LevelMesh.new()
	var x := size.x * 0.5
	var z := size.y * 0.5
	var a := m.add_vertex(Vector3(-x, 0, z))
	var b := m.add_vertex(Vector3(x, 0, z))
	var c := m.add_vertex(Vector3(x, 0, -z))
	var d := m.add_vertex(Vector3(-x, 0, -z))
	m.add_face(PackedInt32Array([a, b, c, d]))
	return m


## A wedge that rises towards -Z.
static func ramp(size: Vector3) -> LevelMesh:
	var outline := PackedVector2Array([Vector2(0, 0), Vector2(size.z, 0), Vector2(size.z, size.y)])
	var m := extrude_outline(outline, size.x)
	_rise_towards_minus_z(m, size.z)
	return m


## Steps that rise towards -Z. size is the overall width, height and depth.
static func stairs(size: Vector3, steps: int) -> LevelMesh:
	steps = maxi(1, steps)
	var outline := PackedVector2Array()
	# Down at the front, then the treads going up and back.
	outline.append(Vector2(0, 0))
	outline.append(Vector2(size.z, 0))
	outline.append(Vector2(size.z, size.y))
	for i in range(steps - 1, 0, -1):
		var x := size.z * float(i) / steps
		outline.append(Vector2(x, size.y * float(i + 1) / steps))
		outline.append(Vector2(x, size.y * float(i) / steps))
	outline.append(Vector2(0, size.y / steps))
	var m := extrude_outline(outline, size.x)
	_rise_towards_minus_z(m, size.z)
	return m


## A wall slab with an opening that reaches the floor. With segments above 0 the opening ends in a
## round arch (the arch fills the whole width of the opening), otherwise it is a plain doorway. size is
## the slab's width, height and thickness; the opening is half the width and four fifths of the height.
static func arch(size: Vector3, segments: int, round_top: bool) -> LevelMesh:
	var half := size.x * 0.5
	var open_half := size.x * 0.25
	var open_height := size.y * 0.8
	var outline := PackedVector2Array()
	outline.append(Vector2(-half, 0))
	outline.append(Vector2(-open_half, 0))
	var round_arch := round_top and segments > 0
	if round_arch:
		var spring := maxf(0.0, open_height - open_half)
		outline.append(Vector2(-open_half, spring))
		for i in range(1, segments):
			var angle := PI * float(i) / segments
			outline.append(Vector2(-open_half * cos(angle), spring + open_half * sin(angle)))
		outline.append(Vector2(open_half, spring))
	else:
		outline.append(Vector2(-open_half, open_height))
		outline.append(Vector2(open_half, open_height))
	outline.append(Vector2(open_half, 0))
	outline.append(Vector2(half, 0))
	outline.append(Vector2(half, size.y))
	outline.append(Vector2(-half, size.y))
	var m := extrude_outline(outline, size.z)
	if round_arch:
		# the walls along the round part (outline edges 2 to segments + 1) share one smoothing group
		for i in range(2, segments + 2):
			m.face_smooth[2 + i] = 1
	return m


## A prism with the given number of sides standing on the floor (a cylinder when the sides are many).
## size.x and size.z are the diameters, size.y the height. The walls are smooth shaded.
static func prism_round(size: Vector3, sides: int) -> LevelMesh:
	sides = maxi(3, sides)
	var outline := PackedVector2Array()
	for i in sides:
		var angle := TAU * float(i) / sides
		outline.append(Vector2(cos(angle) * size.x * 0.5, sin(angle) * size.z * 0.5))
	var m := extrude_outline(outline, size.y)
	# the outline lies in the XY plane and is extruded along Z: stand it up so Z becomes the height
	var stand := Transform3D(Basis(Vector3.RIGHT, -PI * 0.5), Vector3.ZERO)
	m.transform_vertices(stand)
	m.transform_vertices(Transform3D(Basis.IDENTITY, Vector3(0, size.y * 0.5, 0)))
	if sides >= 9:
		for f in range(2, m.faces.size()):
			m.face_smooth[f] = 1
	return m


## Turns a flat outline (points in the XY plane, any winding, no crossing) into a closed solid that
## reaches depth/2 to both sides along Z. Faces 0 and 1 are the front (+Z) and back (-Z) caps, face
## 2 + i is the wall that stands on outline edge i.
static func extrude_outline(outline: PackedVector2Array, depth: float) -> LevelMesh:
	var points := outline
	if _area(points) < 0.0:
		var flipped := PackedVector2Array()
		for i in range(points.size() - 1, -1, -1):
			flipped.append(points[i])
		points = flipped
	var m := LevelMesh.new()
	var count := points.size()
	var front := PackedInt32Array()
	var back := PackedInt32Array()
	for p in points:
		front.append(m.add_vertex(Vector3(p.x, p.y, depth * 0.5)))
	for p in points:
		back.append(m.add_vertex(Vector3(p.x, p.y, -depth * 0.5)))
	m.add_face(front)
	var back_loop := PackedInt32Array()
	for i in range(count - 1, -1, -1):
		back_loop.append(back[i])
	m.add_face(back_loop)
	for i in count:
		var j := (i + 1) % count
		m.add_face(PackedInt32Array([front[i], back[i], back[j], front[j]]))
	# the walls above were written for a counter-clockwise outline: front -> back along edge i
	# gives the outward normal when the outline runs counter-clockwise seen from +Z
	return m


static func _area(points: PackedVector2Array) -> float:
	var sum := 0.0
	for i in points.size():
		var a := points[i]
		var b := points[(i + 1) % points.size()]
		sum += a.x * b.y - b.x * a.y
	return sum * 0.5


## Shapes are modelled rising towards +X; this turns them so they rise towards -Z and centres the
## depth on the origin.
static func _rise_towards_minus_z(m: LevelMesh, depth: float) -> void:
	m.transform_vertices(Transform3D(Basis(Vector3.UP, PI * 0.5), Vector3.ZERO))
	m.transform_vertices(Transform3D(Basis.IDENTITY, Vector3(0, 0, depth * 0.5)))
