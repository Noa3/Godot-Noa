class_name DecalTrail3D
extends Node3D
## Leaves decals behind whatever it is attached to: footprints of a character, tyre tracks of a car,
## a trail of blood from a wounded animal. Put it below the moving node (or move it yourself).
## Every [member spacing] meters it looks for the ground below and asks the [DecalManager] for a decal
## of the [member kind]. The manager chooses the style by the ground's surface and by the weather, so
## the same trail leaves dust prints on dry ground, dark glossy prints on wet ground and deep prints in snow
## when the library has styles for them.

enum Mode {
	## One decal per step, alternating left and right (footprints, hoof prints).
	STEPS,
	## Decals as long as the step, one behind the other, as wide as the style (tyre tracks, drag marks).
	STRIP,
}

@export var active := true
@export var kind: StringName = &"footprint"
## Use this style instead of the library's. Leave empty to use the library by kind and surface.
@export var style: DecalStyle
@export var mode := Mode.STEPS
## Meters between two decals (STEPS: distance of one step, STRIP: length of one piece).
@export_range(0.05, 20.0, 0.01, "or_greater", "suffix:m") var spacing := 0.7
## STEPS: distance of the left and right foot from the middle.
@export_range(0.0, 5.0, 0.01, "or_greater", "suffix:m") var side_offset := 0.12
## STEPS: turn the left and right footprint to mirror each other (the second style variant is for the left foot).
@export var alternate := true
## STRIP: gap between the left and right track, in meters. Two decals per piece (tyre tracks), 0 = one in the middle.
@export_range(0.0, 10.0, 0.01, "or_greater", "suffix:m") var track_width := 0.0
@export_range(0.1, 10.0, 0.01, "or_greater") var size_scale := 1.0
## Physics layers that count as ground.
@export_flags_3d_physics var ground_mask := 1
## The ray starts this high above the node and reaches this far below it.
@export_range(0.0, 20.0, 0.01, "suffix:m") var ray_up := 0.5
@export_range(0.0, 50.0, 0.01, "suffix:m") var ray_down := 1.5
## Slower than this (meters per second) leaves nothing, so a character that stands still stamps nothing.
@export_range(0.0, 20.0, 0.01, "suffix:m/s") var min_speed := 0.05
## Extra options for every spawn (tint, lifetime, priority ...), see [method DecalManager.spawn].
@export var spawn_options: Dictionary = {}

signal stamped(decal: Node3D)

var _last_position := Vector3.ZERO
var _has_last := false
var _carried := 0.0
var _side := 1.0
var _last_direction := Vector3.FORWARD
var _manager: DecalManager


func _ready() -> void:
	_manager = DecalManager.of(self)
	reset()


## Forget the way so far (after a teleport).
func reset() -> void:
	_has_last = false
	_carried = 0.0
	_last_position = global_position


func _physics_process(delta: float) -> void:
	if not active:
		_has_last = false
		return
	var position := global_position
	if not _has_last:
		_last_position = position
		_has_last = true
		return
	var moved := position - _last_position
	var flat := Vector3(moved.x, 0.0, moved.z)
	var distance := flat.length()
	if distance < 1e-5 or distance / maxf(delta, 1e-5) < min_speed:
		_last_position = position
		return
	var direction := flat / distance
	_last_direction = direction
	var remaining := distance
	var from := _last_position
	while _carried + remaining >= spacing:
		var step := spacing - _carried
		from += direction * step
		remaining -= step
		_carried = 0.0
		_place(from, direction)
	_carried += remaining
	_last_position = position


## Put one decal of the trail at [param position], walking in [param direction].
func place(position: Vector3, direction: Vector3) -> Node3D:
	return _place(position, direction.normalized())


func _place(position: Vector3, direction: Vector3) -> Node3D:
	if _manager == null or not is_instance_valid(_manager):
		_manager = DecalManager.of(self)
	var space := get_world_3d().direct_space_state if is_inside_tree() else null
	if space == null:
		return null
	var query := PhysicsRayQueryParameters3D.create(position + Vector3.UP * ray_up, position - Vector3.UP * ray_down, ground_mask)
	var hit := space.intersect_ray(query)
	if hit.is_empty():
		return null
	var options := spawn_options.duplicate()
	options["forward"] = direction
	options["scale"] = size_scale
	options["collider"] = hit["collider"]
	if style != null:
		options["style"] = style
	var right := direction.cross(Vector3.UP).normalized()
	var point: Vector3 = hit["position"]
	var result: Node3D = null
	if mode == Mode.STEPS:
		_side = -_side
		point += right * side_offset * (_side if alternate else 1.0)
		if alternate:
			# Style variant 0 is the right foot, variant 1 the left one (when the style has two).
			options["variant"] = 0 if _side > 0.0 else 1
		result = _manager.spawn(kind, point, hit["normal"], options)
	else:
		# The piece lies behind the position, as long as the step plus a little overlap.
		options["length"] = spacing * 1.08
		var middle: Vector3 = point - direction * spacing * 0.5
		var gaps := [0.0] if track_width <= 0.0 else [-track_width * 0.5, track_width * 0.5]
		for gap in gaps:
			result = _manager.spawn(kind, middle + right * gap, hit["normal"], options)
	if result != null:
		stamped.emit(result)
	return result
