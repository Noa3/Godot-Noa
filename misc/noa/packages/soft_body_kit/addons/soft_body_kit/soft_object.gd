@tool
class_name SoftObject3D
extends SoftBody3D
## A free soft object: jelly, a cushion, a tyre, a rubber ball. It is a SoftBody3D of the Jolt
## physics engine with a closed mesh that the node builds itself, and with settings (pressure, stiffness,
## damping) that are chosen by what the object is made of. It falls, rolls, is squeezed by other bodies,
## and springs back; the inside pressure keeps its volume.
##
## Needs the Jolt physics engine (Project Settings > Physics > 3D > Physics Engine).
##
## The node is a physics body: it moves itself. A SoftBody3D sets itself to the world's origin when
## it starts, so use [method get_world_center] for where the object is.

signal rebuilt

enum Shape { SPHERE, BOX, TORUS }
## What the object is made of. Each sets pressure, stiffness and damping (CUSTOM leaves them alone).
enum Substance { JELLY, CUSHION, TYRE, BALL, CUSTOM }
enum QualityChoice { INHERIT, LOW, MEDIUM, HIGH, ULTRA }

## Mass in kilograms per cubic metre of the object's shape and the Jolt settings for each [enum Substance]:
## linear_stiffness, pressure (per cubic metre of the shape: the object swells until the skin holds it,
## so size is the shape without air), damping, drag.
const MATERIALS := [
	{"density": 120.0, "stiffness": 0.35, "pressure": 800.0, "damping": 0.15, "drag": 0.02},
	{"density": 40.0, "stiffness": 0.70, "pressure": 500.0, "damping": 0.20, "drag": 0.05},
	{"density": 120.0, "stiffness": 0.95, "pressure": 500.0, "damping": 0.10, "drag": 0.01},
	{"density": 150.0, "stiffness": 0.90, "pressure": 3000.0, "damping": 0.06, "drag": 0.01},
]
## Number of segments of the mesh in each direction per quality level.
const DETAIL := [8, 12, 16, 24]

@export var shape := Shape.SPHERE:
	set(value):
		shape = value
		_request_rebuild()
## Size in metres: sphere (radius = x/2, the others ignored), box (width, height, depth), torus (outer
## diameter x, tube diameter y).
@export var size := Vector3(0.5, 0.5, 0.5):
	set(value):
		size = value.max(Vector3(0.02, 0.02, 0.02))
		_request_rebuild()
@export var substance := Substance.JELLY:
	set(value):
		substance = value
		_request_rebuild()
## Pressure relative to the material's own (a cushion with more air: 2).
@export_range(0.0, 10.0, 0.05, "or_greater") var pressure_scale := 1.0:
	set(value):
		pressure_scale = value
		_apply_material()
@export var color := Color(0.35, 0.8, 0.4, 1.0):
	set(value):
		color = value
		_update_material()
@export var surface_material: Material:
	set(value):
		surface_material = value
		_update_material()
@export var quality := QualityChoice.INHERIT:
	set(value):
		quality = value
		_request_rebuild()

var _rebuild_queued := false
var _default_material: StandardMaterial3D
var _frames_alive := 0
var _center := Vector3.ZERO


func _init() -> void:
	ray_pickable = false


func _notification(what: int) -> void:
	# The physics server learns about the mesh when the node enters the world, so it must exist before.
	if what == NOTIFICATION_PARENTED and mesh == null:
		_rebuild()


func _ready() -> void:
	add_to_group(&"noa_soft_rigs")
	if mesh == null:
		_rebuild()
	_center = global_position


func _physics_process(_delta: float) -> void:
	if Engine.is_editor_hint():
		return
	_frames_alive += 1
	if _frames_alive > 2:
		_center = PhysicsServer3D.soft_body_get_bounds(get_physics_rid()).get_center()


func _get_configuration_warnings() -> PackedStringArray:
	var warnings := PackedStringArray()
	if str(ProjectSettings.get_setting("physics/3d/physics_engine", "DEFAULT")) == "GodotPhysics3D":
		warnings.append(tr("Soft objects need the Jolt physics engine. Godot Physics has a much weaker soft body."))
	return warnings


## The middle of the object in the world.
func get_world_center() -> Vector3:
	return _center


func get_effective_quality() -> SoftSettings.Quality:
	if quality == QualityChoice.INHERIT:
		return SoftSettings.get_quality()
	return (quality - 1) as SoftSettings.Quality


## Builds the mesh and applies the material again; the object starts from its rest shape.
func rebuild() -> void:
	_rebuild_queued = false
	_rebuild()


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
	var level := get_effective_quality()
	var detail: int = DETAIL[level]
	mesh = _make_mesh(detail)
	simulation_precision = [4, 6, 8, 12][level]
	_apply_material()
	_update_material()
	_frames_alive = 0
	if is_inside_tree() and not Engine.is_editor_hint():
		# Switching the node off and on hands the new mesh to the physics server.
		var mode := process_mode
		process_mode = Node.PROCESS_MODE_DISABLED
		process_mode = mode
	update_configuration_warnings()
	rebuilt.emit()


func _make_mesh(detail: int) -> ArrayMesh:
	match shape:
		Shape.SPHERE:
			return SoftShapes.sphere(size.x * 0.5, detail, detail * 2)
		Shape.BOX:
			return SoftShapes.box(size, detail)
		_:
			var tube := size.y * 0.5
			return SoftShapes.torus(maxf(size.x * 0.5 - tube, tube * 0.5), tube, detail * 2, maxi(detail / 2, 6))


## Volume of the object's shape in cubic metres (a good estimate; used for mass and pressure).
func get_shape_volume() -> float:
	match shape:
		Shape.SPHERE:
			return 4.0 / 3.0 * PI * pow(size.x * 0.5, 3.0)
		Shape.BOX:
			return size.x * size.y * size.z
		_:
			var tube := size.y * 0.5
			return 2.0 * PI * PI * (size.x * 0.5 - tube) * tube * tube


func _apply_material() -> void:
	if substance == Substance.CUSTOM:
		return
	var m: Dictionary = MATERIALS[substance]
	var volume := get_shape_volume()
	total_mass = maxf(0.01, volume * float(m["density"]))
	linear_stiffness = float(m["stiffness"])
	damping_coefficient = float(m["damping"])
	drag_coefficient = float(m["drag"])
	pressure_coefficient = float(m["pressure"]) * volume * pressure_scale


func _update_material() -> void:
	if surface_material != null:
		material_override = surface_material
		return
	if _default_material == null:
		_default_material = StandardMaterial3D.new()
		_default_material.roughness = 0.35
	_default_material.albedo_color = color
	material_override = _default_material
