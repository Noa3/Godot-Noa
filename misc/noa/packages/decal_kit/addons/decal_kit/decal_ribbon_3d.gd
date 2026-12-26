@tool
class_name DecalRibbon3D
extends Node3D
## Leaves one unbroken mark on the ground behind whatever it is attached to: a tyre track, a skid mark,
## the trail of something dragged, a smear of blood. Put one on every wheel.
##
## The mark is a single ribbon, not a row of decals: the path is smoothed into a curve, the pieces share their
## edges, the texture runs by the length driven, and the ribbon lies on bumps and slopes. It grows cheaply
## while driving (a short mesh in front is rebuilt, everything behind is left alone), fades in at its start and
## out at its end, and fades by age. See [RibbonStyle] for the look and [RibbonBuilder] for the mesh.
##
## The width follows [member wheel_load], the strength and the darkness follow [member slip]: a wheel that
## spins or is locked by the brake leaves a darker, smeared mark. If this node is a child of a
## [VehicleWheel3D], contact and slip are read from it. Mud and snow get a raised edge when the style has one.
##
## The style comes from the [member style] you set, or from the [DecalLibrary] of the [DecalManager] by
## [member kind], by the surface below (see [DecalSurface]) and by the weather, so the same wheel leaves a dust
## track on dry ground and a dark wet one on rain. When the style changes the ribbon is continued with the new one
## (same edge, same length, no fade between).

@export var active := true
@export var kind: StringName = &"tyre"
## Use this style and not the library's. Leave empty to take the library's by kind, surface and weather.
@export var style: RibbonStyle
## Width of the track relative to the style's (a wide tyre: more than 1).
@export_range(0.1, 10.0, 0.01, "or_greater") var width_scale := 1.0
## The strength of the mark relative to the style's.
@export_range(0.0, 2.0, 0.01) var strength := 1.0
## How much the wheel is loaded (1 = normal). Changes the width by [member RibbonStyle.load_width].
@export_range(0.0, 4.0, 0.01, "or_greater") var wheel_load := 1.0
## 0 = rolling, 1 = locked or spinning (brake, burnout, drift): the mark gets darker and smeared.
@export_range(0.0, 1.0, 0.01) var slip := 0.0
## Work out the slip from the direction the node points to (-Z) and the direction it moves: a car that drifts sideways.
@export var slip_from_heading := false
## Offset to the side of the node (the track is at the wheel, not at the middle of the car).
@export_range(-5.0, 5.0, 0.01, "or_greater", "or_less", "suffix:m") var side_offset := 0.0
@export_flags_3d_physics var ground_mask := 1
## The rays start this high above the node and reach this far below it.
@export_range(0.0, 20.0, 0.01, "suffix:m") var ray_up := 0.6
@export_range(0.0, 50.0, 0.01, "suffix:m") var ray_down := 1.5
## Slower than this (meters per second) leaves nothing.
@export_range(0.0, 20.0, 0.01, "suffix:m/s") var min_speed := 0.2
## Most sections of all ribbons of this node (about [member RibbonStyle.sample_spacing] x 12 meters each); the oldest go first.
@export_range(2, 2000, 1) var max_sections := 120
## Follow the wetness of the [DecalManager].
@export var follow_weather := true

signal strand_started(strand: RibbonStrand)
signal strand_finished(strand: RibbonStrand)

var _manager: DecalManager
var _strand: RibbonStrand
var _strands: Array[RibbonStrand] = []
var _last_ground := Vector3.ZERO
var _has_last := false
var _carried_from := Vector3.ZERO
var _last_style: RibbonStyle
var _time := 0.0
var _timer := 0.0
var _last_raw := Vector3.ZERO
var _last_velocity := Vector3.ZERO
var _space: PhysicsDirectSpaceState3D
# True right after a change of style: the next ribbon continues the last one.
var _joinable := false


func _ready() -> void:
	if Engine.is_editor_hint():
		set_physics_process(false)
		set_process(false)
		return
	_manager = DecalManager.of(self)


func _exit_tree() -> void:
	if not Engine.is_editor_hint():
		clear()


## Start again (after a teleport): the ribbon so far stays, the next piece begins somewhere else.
func reset() -> void:
	end_strand()
	_has_last = false


## Remove all marks of this node.
func clear() -> void:
	for strand in _strands:
		strand.free_all()
	_strands.clear()
	_strand = null


func get_strand_count() -> int:
	return _strands.size()


func get_section_count() -> int:
	var count := 0
	for strand in _strands:
		count += strand.get_section_count()
	return count


## The ribbon that is growing now (null while standing or in the air).
func get_current_strand() -> RibbonStrand:
	return _strand


## Close the ribbon that is growing: it fades out at its end. The next movement starts a new one.
func end_strand() -> void:
	if _strand != null:
		var ended := _strand
		_strand.finish(_time)
		_strand = null
		_joinable = false
		strand_finished.emit(ended)


func _physics_process(delta: float) -> void:
	_time += delta
	_space = get_world_3d().direct_space_state if is_inside_tree() else null
	if _space == null:
		return
	var contact := true
	var wheel := get_parent() as VehicleWheel3D
	var wheel_slip := slip
	if wheel != null:
		contact = wheel.is_in_contact()
		wheel_slip = clampf(1.0 - wheel.get_skidinfo(), 0.0, 1.0) if contact else 0.0
	var origin := global_position + global_basis.x * side_offset
	var hit := _ray(origin) if (active and contact) else {}
	if hit.is_empty():
		end_strand()
		_has_last = false
		return
	var point: Vector3 = hit["position"]
	if not _has_last:
		_last_raw = point
		_has_last = true
		return
	var moved := point - _last_raw
	var distance := Vector2(moved.x, moved.z).length()
	var speed := distance / maxf(delta, 1e-5)
	if speed < min_speed:
		# Standing still: the ribbon ends here (otherwise it would be a dot that grows into a blob).
		end_strand()
		_last_raw = point
		return
	_last_velocity = moved / maxf(delta, 1e-5)
	var current := _resolve_style(hit)
	if current == null or not current.is_usable():
		end_strand()
		_last_raw = point
		return
	if _strand != null and current != _last_style:
		# New ground, new look: continue with the new style at the same edge.
		var ended := _strand
		_strand.finish(_time, false)
		_strand = null
		_joinable = true
		strand_finished.emit(ended)
	if _strand == null:
		_start_strand(current, _last_raw)
		_last_style = current
	var spacing := current.sample_spacing
	var attrs := _attributes(current, wheel_slip)
	# Points at an even distance along the way of this tick.
	var from := _strand.get_last_point() if _strand.get_point_count() > 0 else _last_raw
	var path_to := point
	var travelled := Vector2(path_to.x - from.x, path_to.z - from.z).length()
	var guard := 0
	while travelled >= spacing and guard < 64:
		var direction := (path_to - from)
		var step_point := from + direction * (spacing / maxf(travelled, 1e-5))
		_strand.add_point(step_point, attrs.x, attrs.y, attrs.z, attrs.w, _time)
		from = step_point
		travelled = Vector2(path_to.x - from.x, path_to.z - from.z).length()
		guard += 1
	_strand.set_tip(point, attrs.x, attrs.y, attrs.z, attrs.w, _time)
	_last_raw = point
	_budget()


func _process(delta: float) -> void:
	_timer += delta
	if _timer < 0.25:
		return
	_timer = 0.0
	_update_strands()


func _update_strands() -> void:
	var wet := 0.0
	if follow_weather and _manager != null and is_instance_valid(_manager):
		wet = _manager.wetness
	var index := 0
	while index < _strands.size():
		var strand := _strands[index]
		if follow_weather:
			strand.set_wetness(wet)
		if not strand.update(_time) and strand != _strand:
			strand.free_all()
			_strands.remove_at(index)
			continue
		index += 1


func _start_strand(current: RibbonStyle, point: Vector3) -> void:
	var container := _container()
	var continues := false
	var start_distance := 0.0
	if not _strands.is_empty() and _joinable:
		var previous := _strands[_strands.size() - 1]
		continues = true
		start_distance = previous.get_end_distance()
		point = previous.get_last_point() if previous.get_point_count() > 0 else point
	_joinable = false
	_strand = RibbonStrand.new(current, container, _ground_at, start_distance, continues)
	_strands.append(_strand)
	strand_started.emit(_strand)
	# The first point lies where the wheel was a step ago.
	var attrs := _attributes(current, slip)
	_strand.add_point(point, attrs.x, attrs.y, attrs.z, attrs.w, _time)
	_strand.set_wetness(_manager.wetness if follow_weather and _manager != null else 0.0)


func _attributes(current: RibbonStyle, wheel_slip: float) -> Vector4:
	var load_factor := 1.0 + current.load_width * (wheel_load - 1.0)
	var width := current.width * width_scale * maxf(load_factor, 0.1)
	var skid := clampf(wheel_slip, 0.0, 1.0)
	if slip_from_heading and _last_velocity.length() > 0.5:
		var forward := -global_basis.z
		var flat_velocity := Vector3(_last_velocity.x, 0.0, _last_velocity.z).normalized()
		var flat_forward := Vector3(forward.x, 0.0, forward.z).normalized()
		skid = maxf(skid, clampf((1.0 - absf(flat_velocity.dot(flat_forward))) * 3.0, 0.0, 1.0))
	# A harder push (skid) leaves a stronger mark.
	var power := clampf(strength * (1.0 + skid * 0.25), 0.0, 2.0)
	return Vector4(width, power, skid, current.berm)


func _resolve_style(hit: Dictionary) -> RibbonStyle:
	if style != null:
		return style
	if _manager == null or not is_instance_valid(_manager):
		_manager = DecalManager.of(self)
	var library := _manager.library
	if library == null:
		return _last_style
	var surface := DecalSurface.of(hit.get("collider"), library)
	var found := library.find_ribbon(kind, surface, _manager.get_weather_state())
	return found if found != null else _last_style


func _container() -> Node3D:
	if _manager == null or not is_instance_valid(_manager):
		_manager = DecalManager.of(self)
	return _manager.get_container()


func _ray(point: Vector3) -> Dictionary:
	if _space == null:
		return {}
	var query := PhysicsRayQueryParameters3D.create(point + Vector3.UP * ray_up, point - Vector3.UP * ray_down, ground_mask)
	return _space.intersect_ray(query)


func _ground_at(point: Vector3) -> Dictionary:
	var hit := _ray(point)
	if hit.is_empty():
		return {}
	return {"position": hit["position"], "normal": hit["normal"]}


func _budget() -> void:
	var total := get_section_count()
	for strand in _strands:
		total -= strand.get_dying_count()
	var guard := 0
	while total > max_sections and guard < 8:
		var dropped := false
		for strand in _strands:
			if strand.drop_oldest(_time):
				dropped = true
				break
		if not dropped:
			break
		total -= 1
		guard += 1
