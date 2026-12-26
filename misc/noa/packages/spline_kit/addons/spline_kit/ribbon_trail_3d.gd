@tool
class_name RibbonTrail3D
extends RibbonLine3D
## A trail that follows its parent: the swish of a sword, the smoke line of a rocket, the light
## streaks of a car, the tracks of a vehicle lying on the ground. It is the counterpart of
## Unity's Trail Renderer, with the same settings.
##
## Put it below the node that moves. The trail records the parent's position, so it stays where the
## object has been (it ignores its own transform). The head (the newest point) is where the parent is
## now; the tail shrinks away after [member time] seconds. [member RibbonLine3D.width_curve] and
## [member RibbonLine3D.color_gradient] run from the head (0) to the tail (1).
##
## [b]Tracks on the ground:[/b] [member RibbonLine3D.alignment] = LOCAL_Y does not follow the object's
## turns, so use [member ground_normal] instead: the trail then lies flat with that normal (it is
## [constant Vector3.UP] by default) and sits [member ground_offset] above the parent's position.
## Godot's [Trail3D] is the lighter choice when you need nothing more than a camera-facing trail.

signal finished

## How many seconds a point of the trail lives (Unity: Time).
@export_range(0.01, 60.0, 0.01, "or_greater", "suffix:s") var time := 5.0
## A new point is added when the parent has moved this far from the last one (Unity: Min Vertex Distance).
@export_range(0.0, 10.0, 0.001, "or_greater", "suffix:m") var min_vertex_distance := 0.1
## When not emitting, the trail stops adding points and shrinks away (Unity: Emitting).
@export var emitting := true
## Frees the node when it has stopped emitting and the last point has expired (Unity: Autodestruct).
@export var autodestruct := false
## Follow this node instead of the parent.
@export var follow: NodePath
@export_group("Ground")
## Lie flat on this normal instead of facing the camera. Leave at zero for the camera-facing trail.
@export var ground_normal := Vector3.ZERO:
	set(value):
		ground_normal = value
		queue_rebuild()
## Lift above the followed node, to keep a track from fighting with the ground.
@export_range(0.0, 1.0, 0.001, "or_greater", "suffix:m") var ground_offset := 0.01

var _points := PackedVector3Array()
var _born := PackedFloat64Array()
var _clock := 0.0
var _finished := false


func _init() -> void:
	super()
	positions = PackedVector3Array()
	use_world_space = true


func _ready() -> void:
	super()
	set_process(true)
	if not Engine.is_editor_hint():
		# The points are positions in the world. With a FloatingOrigin the world is shifted from time to time:
		# the trail stays at the origin of the world itself and is told how far everything moved.
		add_to_group(&"floating_origin_ignore")
		add_to_group(&"floating_origin_listener")


func _validate_property(property: Dictionary) -> void:
	super(property)
	# The points come from the movement, and the trail always works in world space.
	if property.name in ["positions", "loop", "use_world_space"]:
		property.usage = PROPERTY_USAGE_NONE


func _target() -> Node3D:
	if not follow.is_empty():
		return get_node_or_null(follow) as Node3D
	return get_parent() as Node3D


## Called by a FloatingOrigin (group floating_origin_listener) after the world was moved by [param offset].
## The points of the trail move with the world. Call it yourself for another way of recentring the world.
func apply_world_shift(offset: Vector3) -> void:
	for i in _points.size():
		_points[i] += offset
	if not _points.is_empty():
		queue_rebuild()


## Forget the trail so far (after a teleport).
func clear() -> void:
	_points = PackedVector3Array()
	_born = PackedFloat64Array()
	_finished = false
	queue_rebuild()


## Adds a point by hand (for a trail you drive yourself, for example from a raycast).
func add_point(world_position: Vector3) -> void:
	_points.push_back(world_position)
	_born.push_back(_clock)
	queue_rebuild()


func get_point_count() -> int:
	return _points.size()


func _process(delta: float) -> void:
	if Engine.is_editor_hint() and not _preview_in_editor:
		return
	_clock += delta
	_expire()
	if emitting:
		var target := _target()
		if target != null:
			_record(target.global_position + _lift())
	if _finished_check():
		return
	if not _points.is_empty():
		rebuild()


## In the editor the trail only moves when this is set (for taking pictures of it).
var _preview_in_editor := false


func _lift() -> Vector3:
	return ground_normal.normalized() * ground_offset if ground_normal != Vector3.ZERO else Vector3.ZERO


func _is_view_aligned() -> bool:
	return ground_normal == Vector3.ZERO


func _surface_normal() -> Vector3:
	return ground_normal.normalized()


# The newest point is the head: it is moved every frame and stays the last entry until the parent
# has gone min_vertex_distance, then a new head is started and the old one stays where it is.
func _record(world_position: Vector3) -> void:
	if _points.is_empty():
		_points.push_back(world_position)
		_born.push_back(_clock)
		_points.push_back(world_position)
		_born.push_back(_clock)
		return
	var count := _points.size()
	if count == 1:
		_points.push_back(world_position)
		_born.push_back(_clock)
		return
	var last_fixed := _points[count - 2]
	if last_fixed.distance_to(world_position) >= maxf(min_vertex_distance, 0.0001):
		_points.push_back(world_position)
		_born.push_back(_clock)
	else:
		_points[count - 1] = world_position
		_born[count - 1] = _clock


# Removes the points whose successor is also older than the lifetime.
func _expire() -> void:
	var removed := 0
	while _points.size() - removed >= 2 and _clock - _born[removed + 1] > time:
		removed += 1
	if removed > 0:
		_points = _points.slice(removed)
		_born = _born.slice(removed)


func _finished_check() -> bool:
	if emitting or _finished:
		return false
	if _points.size() < 2 or (_clock - _born[_points.size() - 1] > time):
		_finished = true
		_points = PackedVector3Array()
		_born = PackedFloat64Array()
		rebuild()
		finished.emit()
		if autodestruct and not Engine.is_editor_hint():
			queue_free()
		return true
	return false


## The points of the trail from the head to the tail. The tail end is cut back smoothly while it expires.
func _collect_points() -> PackedVector3Array:
	var result := PackedVector3Array()
	var count := _points.size()
	if count < 2:
		return result
	for i in range(count - 1, -1, -1):
		result.push_back(_points[i])
	# Cut the oldest segment by its age, so that the tail shrinks instead of jumping.
	var age_old := _clock - _born[0]
	if age_old > time and count >= 2:
		var age_next := _clock - _born[1]
		var span := age_old - age_next
		if span > 1e-6:
			var f := clampf((age_old - time) / span, 0.0, 1.0)
			result[count - 1] = _points[0].lerp(_points[1], f)
	return result
