@tool
class_name StrandCloth3D
extends Node3D
## A piece of cloth (flag, curtain, banner) made of two families of yarns of the StrandSolver.
##
## The cloth hangs in the local XY plane of this node, width along +X, height along -Y, so it falls straight down when
## pinned at the top. Every row and every column is a yarn whose stretch is solved at once; the two families alternate.
## Needs the strand_solver module.
##
## Limits: collision with spheres, capsules and a ground plane only, no cloth-against-cloth contact, no tearing. The
## mesh is rebuilt every physics tick in GDScript, so keep it to a few thousand points.

enum Pin { NONE, TOP_EDGE, TOP_CORNERS, LEFT_EDGE }

@export var size := Vector2(2.0, 1.5):
	set(value):
		size = value
		_rebuild_pending = true
## Points along the width and the height.
@export var resolution := Vector2i(24, 18):
	set(value):
		resolution = value.clamp(Vector2i(2, 2), Vector2i(128, 128))
		_rebuild_pending = true
@export var pin := Pin.TOP_EDGE:
	set(value):
		pin = value
		_rebuild_pending = true
## Pinned points follow this node's transform (move the node to carry the cloth) or, if set, this node.
@export var attach_node: NodePath
@export var thickness := 0.01
@export_range(1, 16) var substeps := 4
@export var damping := 0.2
@export var wind := Vector3.ZERO
@export var wind_drag := 0.8
@export var friction := 0.4
@export var use_ground := false
@export var ground_height := 0.0
@export var collider_group: StringName = StrandColliders.DEFAULT_GROUP
@export var simulate := true
@export var render := true
@export var material: Material

var _solver: StrandSolver
var _mesh_instance: MeshInstance3D
var _mesh := ArrayMesh.new()
var _rebuild_pending := false
var _pinned := PackedInt32Array()
var _pinned_local := PackedVector3Array()
var _indices := PackedInt32Array()
var _uvs := PackedVector2Array()


func _ready() -> void:
	if not ClassDB.class_exists("StrandSolver"):
		push_warning("StrandCloth3D needs the strand_solver module, which this build does not contain.")
		set_physics_process(false)
		return
	_mesh_instance = MeshInstance3D.new()
	_mesh_instance.top_level = true
	_mesh_instance.mesh = _mesh
	add_child(_mesh_instance, false, Node.INTERNAL_MODE_FRONT)
	_rebuild()


func _physics_process(delta: float) -> void:
	if not simulate or _solver == null or Engine.is_editor_hint():
		return
	if _rebuild_pending:
		_rebuild()
	_solver.substeps = substeps
	_solver.damping = damping
	_solver.friction = friction
	_solver.thickness = thickness
	_solver.set_wind(wind, wind_drag)
	_solver.gravity = Vector3(0, -float(ProjectSettings.get_setting("physics/3d/default_gravity", 9.8)), 0)
	StrandColliders.apply(_solver, StrandColliders.collect(get_tree(), collider_group), use_ground, ground_height)
	if _pinned.size() > 0:
		var xf := _anchor_transform()
		var positions := PackedVector3Array()
		positions.resize(_pinned.size())
		for i in _pinned.size():
			positions[i] = xf * _pinned_local[i]
		_solver.set_positions_at(_pinned, positions)
	_solver.step(delta)
	if render:
		_update_mesh()


## The positions of all particles in global space, row by row (resolution.x per row).
func get_points() -> PackedVector3Array:
	return _solver.get_positions() if _solver != null else PackedVector3Array()


func get_max_strain() -> float:
	return float(_solver.get_strain()["max"]) if _solver != null else 0.0


func reset() -> void:
	_rebuild()


func _anchor_transform() -> Transform3D:
	var node := get_node_or_null(attach_node) as Node3D if not attach_node.is_empty() else null
	return node.global_transform if node != null else global_transform


func _is_pinned(x: int, y: int) -> bool:
	match pin:
		Pin.TOP_EDGE:
			return y == 0
		Pin.TOP_CORNERS:
			return y == 0 and (x == 0 or x == resolution.x - 1)
		Pin.LEFT_EDGE:
			return x == 0
	return false


func _rebuild() -> void:
	_rebuild_pending = false
	if not ClassDB.class_exists("StrandSolver") or not is_inside_tree():
		return
	var w := resolution.x
	var h := resolution.y
	var local := PackedVector3Array()
	var inverse := PackedFloat32Array()
	_pinned = PackedInt32Array()
	_pinned_local = PackedVector3Array()
	_uvs.resize(w * h)
	for y in h:
		for x in w:
			var p := Vector3(size.x * float(x) / float(w - 1), -size.y * float(y) / float(h - 1), 0.0)
			local.append(p)
			var pinned := _is_pinned(x, y)
			inverse.append(0.0 if pinned else 1.0)
			if pinned:
				_pinned.append(y * w + x)
				_pinned_local.append(p)
			_uvs[y * w + x] = Vector2(float(x) / float(w - 1), float(y) / float(h - 1))
	var xf := _anchor_transform()
	var positions := PackedVector3Array()
	for p in local:
		positions.append(xf * p)
	_solver = StrandSolver.new()
	_solver.add_grid(positions, inverse, w, h)
	_indices.resize((w - 1) * (h - 1) * 6)
	var k := 0
	for y in h - 1:
		for x in w - 1:
			var i0 := y * w + x
			var i1 := i0 + 1
			var i2 := i0 + w
			var i3 := i2 + 1
			for tri in [[i0, i2, i1], [i1, i2, i3]]:
				_indices[k] = tri[0]
				_indices[k + 1] = tri[1]
				_indices[k + 2] = tri[2]
				k += 3
	if render:
		_update_mesh()


func _update_mesh() -> void:
	var pts := _solver.get_positions()
	var w := resolution.x
	var h := resolution.y
	var normals := PackedVector3Array()
	normals.resize(pts.size())
	for y in h:
		for x in w:
			var i := y * w + x
			var dx := pts[i + 1 if x < w - 1 else i] - pts[i - 1 if x > 0 else i]
			var dy := pts[i + w if y < h - 1 else i] - pts[i - w if y > 0 else i]
			var n := dx.cross(dy)
			normals[i] = n.normalized() if n.length_squared() > 1e-12 else Vector3.BACK
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = pts
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TEX_UV] = _uvs
	arrays[Mesh.ARRAY_INDEX] = _indices
	_mesh.clear_surfaces()
	_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	if material != null:
		_mesh.surface_set_material(0, material)
	else:
		var m := StandardMaterial3D.new()
		m.cull_mode = BaseMaterial3D.CULL_DISABLED
		m.albedo_color = Color(0.75, 0.2, 0.2)
		_mesh.surface_set_material(0, m)
	_mesh_instance.global_transform = Transform3D.IDENTITY
