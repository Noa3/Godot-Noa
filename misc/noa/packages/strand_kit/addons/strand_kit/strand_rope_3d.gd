@tool
class_name StrandRope3D
extends Node3D
## A rope, cable or chain made of one strand of the StrandSolver.
##
## The start follows [member start_node] (or this node), the end follows [member end_node] or hangs free, optionally
## with a weight. The rope is drawn as a tube. Stretch and bending of the whole rope are solved at once per substep, so
## a heavy end does not stretch it. Needs the strand_solver module.
##
## Limits: one-way coupling (the ends follow their nodes; the rope does not pull on a RigidBody3D), no twist, no
## rope-against-rope contact, collision with spheres and capsules of the group [member collider_group] and a ground plane.
## For fast swings of a heavy end use at least 4 substeps (8 for very long ropes).

## Rest length in metres. 0 = the distance between both ends times 1 + [member slack] (needs an end node).
@export var length := 3.0:
	set(value):
		length = value
		_rebuild_later()
## Extra length when [member length] is 0, as a fraction of the distance.
@export_range(0.0, 2.0, 0.01) var slack := 0.1
## Number of segments. More segments bend more smoothly and cost linearly more.
@export_range(2, 128) var segments := 24:
	set(value):
		segments = value
		_rebuild_later()
## Tube radius in metres. Also the distance to colliders and the ground.
@export var radius := 0.02:
	set(value):
		radius = value
		if _solver != null:
			_solver.thickness = radius
## Node the start follows. Empty = this node's own position.
@export var start_node: NodePath
## Node the end follows. Empty = the end hangs free.
@export var end_node: NodePath
@export var start_offset := Vector3.ZERO
@export var end_offset := Vector3.ZERO
## Weight of a free end, in multiples of one rope segment. 1 = no extra weight. A heavy end is what the solver is good at.
@export_range(1.0, 10000.0, 0.1, "exp") var end_weight := 1.0:
	set(value):
		end_weight = value
		_apply_end_weight()
## Resist bending. 0 = a soft rope, higher = a stiffer cable. Internally the bending compliance.
@export_range(0.0, 1.0, 0.001) var stiffness := 0.0
@export_range(1, 16) var substeps := 4:
	set(value):
		substeps = value
		if _solver != null:
			_solver.substeps = value
## Air damping in 1/s.
@export var damping := 0.1
@export var wind := Vector3.ZERO
## How strongly the wind drags the rope, in 1/s.
@export var wind_drag := 0.5
@export var friction := 0.5
@export var use_ground := false
@export var ground_height := 0.0
## Nodes in this group (CollisionShape3D, or a node with CollisionShape3D children) are collision spheres and capsules.
@export var collider_group: StringName = StrandColliders.DEFAULT_GROUP
@export var simulate := true
@export var render := true
@export var material: Material
@export_range(3, 16) var radial_sides := 6:
	set(value):
		radial_sides = value
		_index_dirty = true

var _solver: StrandSolver
var _mesh_instance: MeshInstance3D
var _mesh := ArrayMesh.new()
var _built := false
var _rebuild_pending := false
var _index_dirty := true
var _indices := PackedInt32Array()
var _count := 0


func _ready() -> void:
	if not ClassDB.class_exists("StrandSolver"):
		push_warning("StrandRope3D needs the strand_solver module, which this build does not contain.")
		set_physics_process(false)
		return
	_mesh_instance = MeshInstance3D.new()
	_mesh_instance.top_level = true
	_mesh_instance.mesh = _mesh
	_mesh_instance.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON
	add_child(_mesh_instance, false, Node.INTERNAL_MODE_FRONT)
	_rebuild()


func _physics_process(delta: float) -> void:
	if not simulate or _solver == null or Engine.is_editor_hint():
		return
	if _rebuild_pending:
		_rebuild()
	_solver.damping = damping
	_solver.bending = stiffness > 0.0
	_solver.bend_compliance = (1.0 - stiffness) * 0.01 + 0.0001 if stiffness > 0.0 else 0.0001
	_solver.friction = friction
	_solver.set_wind(wind, wind_drag)
	_solver.gravity = Vector3(0, -float(ProjectSettings.get_setting("physics/3d/default_gravity", 9.8)), 0)
	var colliders := StrandColliders.collect(get_tree(), collider_group)
	StrandColliders.apply(_solver, colliders, use_ground, ground_height)
	var particles := PackedInt32Array([0])
	var positions := PackedVector3Array([_start_point()])
	if _has_end():
		particles.append(_count - 1)
		positions.append(_end_point())
	_solver.set_positions_at(particles, positions)
	_solver.step(delta)
	if render:
		_update_mesh()


## The positions of all particles in global space, for custom drawing.
func get_points() -> PackedVector3Array:
	return _solver.get_positions() if _solver != null else PackedVector3Array()


## Largest relative stretch of any segment (0 = none). Useful to see how taut the rope is.
func get_max_strain() -> float:
	return float(_solver.get_strain()["max"]) if _solver != null else 0.0


## Starts the rope again from its rest shape (after teleporting the ends, for example). A rope with a free end starts
## straight along [param direction] (default down); give a sideways direction to release it from a horizontal pose.
func reset(direction: Vector3 = Vector3.DOWN) -> void:
	_rebuild(direction)


func _has_end() -> bool:
	return not end_node.is_empty() and get_node_or_null(end_node) is Node3D


func _anchor(path: NodePath, offset: Vector3) -> Vector3:
	var node := get_node_or_null(path) as Node3D if not path.is_empty() else null
	if node != null and node.is_inside_tree():
		return node.global_transform * offset
	return global_transform * offset


func _start_point() -> Vector3:
	return _anchor(start_node, start_offset)


func _end_point() -> Vector3:
	return _anchor(end_node, end_offset)


func _rebuild_later() -> void:
	_rebuild_pending = true


func _apply_end_weight() -> void:
	if _solver != null and _count > 1 and not _has_end():
		_solver.set_inverse_mass(_count - 1, 1.0 / end_weight)


func _rebuild(direction: Vector3 = Vector3.DOWN) -> void:
	_rebuild_pending = false
	if not ClassDB.class_exists("StrandSolver") or not is_inside_tree():
		return
	_solver = StrandSolver.new()
	_solver.thickness = radius
	_solver.substeps = substeps
	_count = segments + 1
	var a := _start_point()
	var has_end := _has_end()
	var rest := length
	var b := a + direction.normalized() * rest
	if has_end:
		b = _end_point()
		if rest <= 0.0:
			rest = a.distance_to(b) * (1.0 + slack)
	if rest <= 0.0:
		rest = 1.0
	var chord := a.distance_to(b)
	var sag := 0.0
	if has_end and rest > chord:
		sag = sqrt(3.0 * chord * (rest - chord) / 8.0) # Parabola with the given arc length.
	var positions := PackedVector3Array()
	var inverse := PackedFloat32Array()
	for i in _count:
		var t := float(i) / float(_count - 1)
		var p := a.lerp(b, t) + Vector3.DOWN * (sag * 4.0 * t * (1.0 - t))
		if not has_end:
			# Hanging free: straight along the start direction.
			p = a + direction.normalized() * (rest * t)
		positions.append(p)
		inverse.append(1.0)
	inverse[0] = 0.0
	if has_end:
		inverse[_count - 1] = 0.0
	else:
		inverse[_count - 1] = 1.0 / end_weight
	_solver.add_strand(positions, inverse)
	_built = true
	_index_dirty = true
	if render:
		_update_mesh()


func _update_mesh() -> void:
	var pts := _solver.get_positions()
	var n := pts.size()
	if n < 2:
		return
	var sides := radial_sides
	var verts := PackedVector3Array()
	var normals := PackedVector3Array()
	var uvs := PackedVector2Array()
	verts.resize(n * sides)
	normals.resize(n * sides)
	uvs.resize(n * sides)
	var normal := Vector3.ZERO
	var along := 0.0
	for i in n:
		var tangent: Vector3
		if i == 0:
			tangent = pts[1] - pts[0]
		elif i == n - 1:
			tangent = pts[n - 1] - pts[n - 2]
		else:
			tangent = pts[i + 1] - pts[i - 1]
		tangent = tangent.normalized() if tangent.length_squared() > 1e-12 else Vector3.DOWN
		if i == 0 or normal == Vector3.ZERO:
			normal = tangent.cross(Vector3.RIGHT)
			if normal.length_squared() < 1e-4:
				normal = tangent.cross(Vector3.FORWARD)
		normal = normal - tangent * normal.dot(tangent)
		normal = normal.normalized() if normal.length_squared() > 1e-12 else tangent.cross(Vector3.RIGHT).normalized()
		var binormal := tangent.cross(normal)
		if i > 0:
			along += pts[i].distance_to(pts[i - 1])
		for s in sides:
			var angle := TAU * float(s) / float(sides)
			var dir := normal * cos(angle) + binormal * sin(angle)
			verts[i * sides + s] = pts[i] + dir * radius
			normals[i * sides + s] = dir
			uvs[i * sides + s] = Vector2(float(s) / float(sides), along)
	if _index_dirty or _indices.size() != (n - 1) * sides * 6:
		_indices.resize((n - 1) * sides * 6)
		var k := 0
		for i in n - 1:
			for s in sides:
				var s2 := (s + 1) % sides
				var a0 := i * sides + s
				var a1 := i * sides + s2
				var b0 := (i + 1) * sides + s
				var b1 := (i + 1) * sides + s2
				_indices[k] = a0
				_indices[k + 1] = b0
				_indices[k + 2] = a1
				_indices[k + 3] = a1
				_indices[k + 4] = b0
				_indices[k + 5] = b1
				k += 6
		_index_dirty = false
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_INDEX] = _indices
	_mesh.clear_surfaces()
	_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	if material != null:
		_mesh.surface_set_material(0, material)
	_mesh_instance.global_transform = Transform3D.IDENTITY
