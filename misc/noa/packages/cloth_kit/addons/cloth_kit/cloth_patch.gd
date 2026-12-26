@tool
class_name ClothPatch3D
extends SoftBody3D
## A piece of cloth: a flag, a cape, a curtain or a cloth that falls onto a table.
##
## It is a SoftBody3D that builds its own mesh, pins one edge (to a pole, a bone or the node it hangs
## from), feels the wind, collides with the simple shapes of [ClothColliders3D] and the world, and
## looks after its own cost: the mesh gets finer or coarser with the quality level, and the
## [ClothManager] lets cloth that is far away, out of view or over the budget sleep.
##
## The physics is Jolt's (Project Settings > Physics > 3D > Physics Engine). Godot Physics has a
## much weaker soft body.

## Emitted after the mesh and the pins were rebuilt (the cloth starts again from its rest shape).
signal rebuilt

enum Shape { FLAG, CAPE, CURTAIN, SHEET }
enum Edge { TOP, LEFT, RIGHT, BOTTOM, TOP_CORNERS, NONE }
## How the cloth feels. Each one sets stiffness, damping, drag and weight per square metre.
enum Fabric { SILK, COTTON, CANVAS, LEATHER, CUSTOM }
enum QualityChoice { INHERIT, LOW, MEDIUM, HIGH, ULTRA }

## Weight in kilograms per square metre, stiffness, damping and drag for each [enum Fabric].
const FABRICS := [
	{"mass": 0.12, "stiffness": 0.85, "damping": 0.08, "drag": 0.10},
	{"mass": 0.35, "stiffness": 0.90, "damping": 0.12, "drag": 0.15},
	{"mass": 0.60, "stiffness": 0.95, "damping": 0.18, "drag": 0.20},
	{"mass": 1.20, "stiffness": 0.98, "damping": 0.25, "drag": 0.25},
]

## Wind pressure (physics units) per squared metre per second of wind speed.
const WIND_RESPONSE := 0.03
## Acceleration of the streaming pull in metres per second squared per squared metre per second of wind.
const STREAM_RESPONSE := 0.5
## The collision layer of [ClothColliders3D] (layer 20).
const CHARACTER_LAYER := 1 << 19

@export_group("Shape")
@export var shape := Shape.CURTAIN:
	set(value):
		shape = value
		_request_rebuild()
## Width and height in metres.
@export var size := Vector2(1.0, 1.5):
	set(value):
		size = value.max(Vector2(0.05, 0.05))
		_request_rebuild()
## Bends a cape round the wearer's shoulders. 0 = flat.
@export_range(0.0, 200.0, 1.0, "degrees") var curve_degrees := 0.0:
	set(value):
		curve_degrees = value
		_request_rebuild()
## Width of the bottom edge relative to the top edge. Below 1 the cloth narrows (a cape).
@export_range(0.2, 2.0, 0.05) var bottom_width := 1.0:
	set(value):
		bottom_width = value
		_request_rebuild()

@export_group("Pins")
## The edge that is held. The others hang free. NONE lets the cloth fall (a tablecloth).
@export var pin_edge := Edge.TOP:
	set(value):
		pin_edge = value
		_request_rebuild()
## The node that the pinned edge follows: a pole, a BoneAttachment3D on a shoulder, a door. Empty =
## the parent node. (A SoftBody3D does not move with its parent by itself; this follows it.)
@export var pin_target: NodePath:
	set(value):
		pin_target = value
		_request_rebuild()

@export_group("Material")
@export var fabric := Fabric.COTTON:
	set(value):
		fabric = value
		_request_rebuild()
## Multiplies the weight of the fabric. Heavier cloth hangs straighter and moves less in the wind.
@export_range(0.1, 10.0, 0.05, "or_greater") var weight_scale := 1.0:
	set(value):
		weight_scale = value
		_request_rebuild()
@export var color := Color(0.75, 0.15, 0.12):
	set(value):
		color = value
		_update_material()
## Replaces the plain coloured material. The mesh has UV coordinates from 0 to 1 over the whole cloth.
@export var material: Material:
	set(value):
		material = value
		_update_material()

@export_group("Wind")
@export var use_wind := true
## How strongly the wind pushes this cloth (a flag: 1, a heavy curtain behind a window: 0.2).
@export_range(0.0, 10.0, 0.05, "or_greater") var wind_scale := 1.0
## How much the wind direction and strength waver. The physics wind only pushes on the face of the
## cloth, so a flag that lies along the wind would never lift without it.
@export_range(0.0, 1.0, 0.05) var turbulence := 0.5
## How strongly the wind drags the cloth along. The physics wind only pushes on the face of the cloth;
## this adds the pull along the wind that makes a flag stream out. 0 = only the push.
@export_range(0.0, 2.0, 0.05) var streaming := 0.6

@export_group("Level of detail")
## Quality of this cloth. Inherit takes the quality of the project, which the player can change.
@export var quality := QualityChoice.INHERIT:
	set(value):
		quality = value
		_request_rebuild()
## Factor on the distance in the project settings after which the cloth sleeps.
@export_range(0.1, 10.0, 0.1, "or_greater") var sleep_distance_scale := 1.0
## Cloth with a higher priority keeps simulating when there is a budget shortage. The main
## character's cape: 10.
@export var priority := 0
## Never sleeps because of distance or view (still counts for the budget).
@export var always_active := false
## Seconds a cloth keeps simulating after it left the view. 0 = sleeps at once.
@export_range(0.0, 30.0, 0.5, "suffix:s") var offscreen_grace := 2.0

## Points of the mesh in the two directions.
var columns := 0
var rows := 0

var _awake := true
var _stream_force := Vector3.ZERO
var _phase := randf() * TAU
var _held_asleep := false
var _snapshot := PackedVector3Array()
var _restore_pending := false
var _mode_before_sleep := Node.PROCESS_MODE_INHERIT
var _rebuild_queued := false
var _pinned: PackedInt32Array = PackedInt32Array()
var _pin_offsets := PackedVector3Array()
var _pin_offsets_pending := false
var _follow: Node3D
var _placement := Transform3D.IDENTITY
var _frames_alive := 0
var _center := Vector3.ZERO
var _wind_area: Area3D
var _wind_box: BoxShape3D
var _wind_tick := 0
var _default_material: StandardMaterial3D
var _offscreen_time := 0.0


func _init() -> void:
	# Layer 1 for the world, layer 20 for the character shapes of ClothColliders3D.
	collision_mask = 1 | CHARACTER_LAYER
	# Physics cloth is not picked by the mouse; it only costs.
	ray_pickable = false


func _notification(what: int) -> void:
	# The physics server only learns about the mesh when the node enters the world, so the mesh
	# must exist before that.
	if what == NOTIFICATION_PARENTED and mesh == null:
		_rebuild()


func _enter_tree() -> void:
	_follow = _resolve_follow()
	_placement = global_transform if _follow == null else _follow.global_transform.affine_inverse() * global_transform
	_center = global_position


func _ready() -> void:
	add_to_group(&"noa_cloth")
	if mesh == null:
		_rebuild()
	if Engine.is_editor_hint():
		return
	set_physics_process(true)
	_create_wind_area()
	ClothManager.ensure(get_tree()).register(self)


func _exit_tree() -> void:
	if Engine.is_editor_hint():
		return
	var manager := ClothManager.instance
	if manager != null:
		manager.unregister(self)


func _get_configuration_warnings() -> PackedStringArray:
	var warnings := PackedStringArray()
	var engine := str(ProjectSettings.get_setting("physics/3d/physics_engine", "DEFAULT"))
	if engine == "GodotPhysics3D":
		warnings.append(tr("Cloth needs the Jolt physics engine. Godot Physics has a much weaker soft body."))
	if pin_edge != Edge.NONE and pin_target.is_empty() and not (get_parent() is Node3D):
		warnings.append(tr("The pinned edge stays where it is. Put the cloth under a Node3D or set Pin Target so that it follows a pole or a bone."))
	return warnings


func _physics_process(_delta: float) -> void:
	if Engine.is_editor_hint():
		return
	_frames_alive += 1
	if _restore_pending and _frames_alive >= 1:
		_restore_points()
	if _frames_alive < 3:
		return
	if _pin_offsets_pending:
		_record_pin_offsets()
	if not _awake:
		return
	_center = PhysicsServer3D.soft_body_get_bounds(get_physics_rid()).get_center()
	_follow_target()
	if use_wind and _wind_area != null:
		_update_wind()
		if _stream_force != Vector3.ZERO:
			PhysicsServer3D.soft_body_apply_central_force(get_physics_rid(), _stream_force)


func _update_wind() -> void:
	_wind_tick += 1
	if _wind_tick % 2 != 0:
		return
	_wind_area.global_position = _center
	var wind := ClothSettings.wind_at(_center) * wind_scale * ClothSettings.get_wind_scale()
	if turbulence > 0.0:
		var t := float(Time.get_ticks_msec()) * 0.001 + _phase
		var yaw := sin(t * 1.7) * 0.5 + sin(t * 3.1 + 1.3) * 0.5
		var pitch := sin(t * 2.3 + 0.7)
		wind = wind.rotated(Vector3.UP, yaw * 0.6 * turbulence).rotated(wind.cross(Vector3.UP).normalized() if wind.length() > 0.001 else Vector3.RIGHT, pitch * 0.3 * turbulence)
		wind *= 1.0 + 0.3 * turbulence * sin(t * 4.1 + 2.0)
	var speed := wind.length()
	var area := _wind_area.get_rid()
	PhysicsServer3D.area_set_param(area, PhysicsServer3D.AREA_PARAM_WIND_FORCE_MAGNITUDE, speed * speed * WIND_RESPONSE)
	PhysicsServer3D.area_set_param(area, PhysicsServer3D.AREA_PARAM_WIND_DIRECTION, wind / speed if speed > 0.0001 else Vector3.FORWARD)
	PhysicsServer3D.area_set_param(area, PhysicsServer3D.AREA_PARAM_WIND_SOURCE, Vector3.ZERO)
	PhysicsServer3D.area_set_param(area, PhysicsServer3D.AREA_PARAM_WIND_ATTENUATION_FACTOR, 0.0)
	# The pull along the wind, as a force on the whole cloth (the engine divides by the mass).
	var lightness := clampf(0.35 / maxf(total_mass / (size.x * size.y), 0.01), 0.2, 3.0)
	_stream_force = wind / speed * (speed * speed * STREAM_RESPONSE * streaming * lightness * total_mass) if speed > 0.0001 else Vector3.ZERO


## The pinned points stay where the follow node puts them: a moving pole, a bone, the parent.
func _follow_target() -> void:
	if _follow == null or _pinned.is_empty() or _pin_offsets.size() != _pinned.size():
		return
	var rid := get_physics_rid()
	var xf := _follow.global_transform
	for i in _pinned.size():
		PhysicsServer3D.soft_body_move_point(rid, _pinned[i], xf * _pin_offsets[i])


func _record_pin_offsets() -> void:
	_pin_offsets_pending = false
	_follow = _resolve_follow()
	if _follow == null:
		return
	var rid := get_physics_rid()
	var inverse := _follow.global_transform.affine_inverse()
	_pin_offsets.resize(_pinned.size())
	for i in _pinned.size():
		_pin_offsets[i] = inverse * PhysicsServer3D.soft_body_get_point_global_position(rid, _pinned[i])


func _resolve_follow() -> Node3D:
	if pin_edge == Edge.NONE:
		return null
	if not pin_target.is_empty():
		return get_node_or_null(pin_target) as Node3D
	return get_parent() as Node3D


## The quality level that this cloth is built with now.
func get_effective_quality() -> ClothSettings.Quality:
	if quality == QualityChoice.INHERIT:
		return ClothSettings.get_quality()
	return (quality - 1) as ClothSettings.Quality


## Builds the mesh and the pins again; the cloth starts from its rest shape. Called by the
## properties, and by the project quality when the player changes it.
func rebuild() -> void:
	_rebuild_queued = false
	_rebuild()


## Lets the cloth simulate again after [method sleep]. Cloth that is far away or out of view is
## put to sleep and woken by the [ClothManager]; call these yourself only for special cases.
func wake() -> void:
	_held_asleep = false
	_set_awake(true)


## Stops the simulation and keeps the last pose on screen. A sleeping cloth costs nothing. The cloth
## stays asleep until [method wake], whatever the [ClothManager] wants.
func sleep() -> void:
	_held_asleep = true
	_set_awake(false)


## What the [ClothManager] asks for: wake up or fall asleep, unless [method sleep] holds the cloth.
func set_wanted_awake(wanted: bool) -> void:
	_set_awake(wanted and not _held_asleep)


func is_awake() -> bool:
	return _awake


## Radius of a sphere round [method get_world_center] that holds all of the cloth.
func get_bounding_radius() -> float:
	return size.length()


## The middle of the cloth in the world. (The node itself sits at the world origin while it runs.)
func get_world_center() -> Vector3:
	return _center


## Where point [param index] of the cloth is in the world now (the last pose while it sleeps).
func get_point_position(index: int) -> Vector3:
	if _awake and _frames_alive >= 1:
		return PhysicsServer3D.soft_body_get_point_global_position(get_physics_rid(), index)
	if index >= 0 and index < _snapshot.size():
		return _snapshot[index]
	return Vector3.ZERO


## The point indices that are pinned.
func get_pinned_indices() -> PackedInt32Array:
	return _pinned


func _on_quality_changed() -> void:
	if quality == QualityChoice.INHERIT:
		_request_rebuild()


func _request_rebuild() -> void:
	if not is_inside_tree() or _rebuild_queued:
		return
	_rebuild_queued = true
	_rebuild_deferred.call_deferred()


func _rebuild_deferred() -> void:
	if _rebuild_queued:
		_rebuild_queued = false
		_rebuild()


func _rebuild() -> void:
	if not _awake and is_inside_tree() and not Engine.is_editor_hint():
		process_mode = _mode_before_sleep
	var level := get_effective_quality()
	var built := ClothMesh.build(shape as ClothMesh.Shape, size, ClothSettings.spacing_for(level), ClothSettings.max_points_for(level), curve_degrees, bottom_width)
	columns = built.columns
	rows = built.rows
	_unpin_all()
	if is_inside_tree() and not Engine.is_editor_hint() and _frames_alive > 0:
		# The node is at the world origin while it runs; put the new cloth where the old one was.
		_follow = _resolve_follow()
		global_transform = _placement if _follow == null else _follow.global_transform * _placement
	mesh = built.mesh
	simulation_precision = ClothSettings.precision_for(level)
	_apply_fabric()
	_update_material()
	_apply_pins()
	_update_wind_area()
	_awake = true
	_snapshot = PackedVector3Array()
	_restore_pending = false
	_mode_before_sleep = Node.PROCESS_MODE_INHERIT
	_frames_alive = 0
	_pin_offsets_pending = true
	_refresh_physics()
	update_configuration_warnings()
	rebuilt.emit()


## SoftBody3D hands a new mesh to the physics server only when the node enters the world or is
## switched on again. Switching it off and on does that.
func _refresh_physics() -> void:
	if not is_inside_tree() or Engine.is_editor_hint():
		return
	var mode := process_mode
	process_mode = Node.PROCESS_MODE_DISABLED
	process_mode = mode


func _apply_fabric() -> void:
	if fabric == Fabric.CUSTOM:
		return
	var f: Dictionary = FABRICS[fabric]
	total_mass = maxf(0.01, size.x * size.y * float(f["mass"]) * weight_scale)
	linear_stiffness = f["stiffness"]
	damping_coefficient = f["damping"]
	drag_coefficient = f["drag"]


func _apply_pins() -> void:
	var indices := PackedInt32Array()
	match pin_edge:
		Edge.TOP:
			indices = ClothMesh.edge_indices(columns, rows, "top")
		Edge.LEFT:
			indices = ClothMesh.edge_indices(columns, rows, "left")
		Edge.RIGHT:
			indices = ClothMesh.edge_indices(columns, rows, "right")
		Edge.BOTTOM:
			indices = ClothMesh.edge_indices(columns, rows, "bottom")
		Edge.TOP_CORNERS:
			indices = ClothMesh.edge_indices(columns, rows, "top_corners")
	if shape == Shape.FLAG and pin_edge == Edge.TOP:
		# The flag's pole is its left edge (the mesh starts at the pole).
		indices = ClothMesh.edge_indices(columns, rows, "left")
	for index in indices:
		set_point_pinned(index, true)
	_pinned = indices


func _unpin_all() -> void:
	for index in _pinned:
		set_point_pinned(index, false)
	_pinned = PackedInt32Array()


func _update_material() -> void:
	if material != null:
		material_override = material
		return
	if _default_material == null:
		_default_material = StandardMaterial3D.new()
		_default_material.cull_mode = BaseMaterial3D.CULL_DISABLED
		_default_material.roughness = 0.9
	_default_material.albedo_color = color
	material_override = _default_material


func _create_wind_area() -> void:
	if _wind_area != null or not use_wind:
		return
	_wind_area = Area3D.new()
	_wind_area.name = "ClothWind"
	_wind_area.top_level = true
	_wind_area.collision_layer = 0
	_wind_area.collision_mask = collision_layer
	_wind_area.monitoring = true
	_wind_area.monitorable = true
	var collision := CollisionShape3D.new()
	_wind_box = BoxShape3D.new()
	collision.shape = _wind_box
	_wind_area.add_child(collision)
	add_child(_wind_area, false, Node.INTERNAL_MODE_BACK)
	_update_wind_area()


func _update_wind_area() -> void:
	if _wind_box == null:
		return
	var extent := get_bounding_radius() * 2.2
	_wind_box.size = Vector3(extent, extent, extent)


func _set_awake(awake: bool) -> void:
	if _awake == awake:
		return
	if Engine.is_editor_hint():
		_awake = awake
		return
	# A soft body that is switched off leaves the physics space and keeps its last pose on screen.
	# The points are remembered here and put back when it is switched on again.
	if awake:
		_awake = true
		_frames_alive = 0
		_restore_pending = _snapshot.size() == columns * rows
		process_mode = _mode_before_sleep
	else:
		_snapshot = _read_points()
		_awake = false
		_mode_before_sleep = process_mode
		process_mode = Node.PROCESS_MODE_DISABLED


func _read_points() -> PackedVector3Array:
	var points := PackedVector3Array()
	if _frames_alive < 1:
		return points
	var rid := get_physics_rid()
	points.resize(columns * rows)
	for i in points.size():
		points[i] = PhysicsServer3D.soft_body_get_point_global_position(rid, i)
	return points


func _restore_points() -> void:
	_restore_pending = false
	var rid := get_physics_rid()
	for i in _snapshot.size():
		PhysicsServer3D.soft_body_move_point(rid, i, _snapshot[i])
