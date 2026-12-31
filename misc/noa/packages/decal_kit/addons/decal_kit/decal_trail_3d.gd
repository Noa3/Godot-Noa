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
	## A continuous ribbon behind the node, one per track (tyre tracks, drag marks): see [DecalRibbon3D].
	## Where the library has no ribbon style for the [member kind] (and [member ribbon_style] is empty) it falls
	## back to decals as long as the step, one behind the other, as wide as the style.
	STRIP,
}

@export var active := true
@export var kind: StringName = &"footprint"
## Use this style instead of the library's. Leave empty to use the library by kind and surface.
@export var style: DecalStyle
@export var mode := Mode.STEPS
## STRIP: the look of the ribbon. Empty = the library's ribbon by kind, surface and weather.
@export var ribbon_style: RibbonStyle
## STRIP: leave a ribbon where there is a ribbon style, and decal pieces only where there is none. Turn off to always use pieces.
@export var use_ribbons := true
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
@export_group("Surface state map")
## Where the scene has a SurfaceStateMap (engine module surface_state) and the ground below is inside its window,
## press the print or track into the map instead of spawning decals: real depth, tread, mud, water in the print,
## and no decal budget. Ground outside the window, walls and slopes still get decals. Without such a node (or
## without the module) nothing changes.
@export var use_surface_state := true
## Depth of a footprint (STEPS) or a track (STRIP) pressed into the map, in meters.
@export_range(0.0005, 0.3, 0.0005, "or_greater", "suffix:m") var state_depth := 0.012
## STRIP: width of one track in the map, in meters (STEPS: the foot is sized by [member size_scale]).
@export_range(0.02, 2.0, 0.01, "or_greater", "suffix:m") var state_width := 0.2
## More options for [code]SurfaceStateMap.stamp[/code] (compaction, mud, tread_period, tread_depth, roughness ...).
## By default plants lie down under the print ([code]flatten[/code]) and the sole has a tread.
@export var state_options: Dictionary = {}

signal stamped(decal: Node3D)
## A print or a track piece was pressed into the surface state map instead of spawning a decal.
signal stamped_state(position: Vector3)

var _last_position := Vector3.ZERO
var _has_last := false
var _carried := 0.0
var _side := 1.0
var _last_direction := Vector3.FORWARD
var _manager: DecalManager
var _ribbons: Array[DecalRibbon3D] = []


func _ready() -> void:
	_manager = DecalManager.of(self)
	reset()
	if not Engine.is_editor_hint():
		add_to_group(&"floating_origin_listener")
	if mode == Mode.STRIP and use_ribbons and not Engine.is_editor_hint():
		_make_ribbons()


func _make_ribbons() -> void:
	var has_style := ribbon_style != null or (_manager != null and _manager.library != null and _manager.library.find_ribbon(kind) != null)
	if not has_style:
		return
	var offsets := [0.0] if track_width <= 0.0 else [-track_width * 0.5, track_width * 0.5]
	for offset in offsets:
		var ribbon := DecalRibbon3D.new()
		ribbon.kind = kind
		ribbon.style = ribbon_style
		ribbon.side_offset = offset
		ribbon.width_scale = size_scale
		ribbon.ground_mask = ground_mask
		ribbon.ray_up = ray_up
		ribbon.ray_down = ray_down
		ribbon.min_speed = min_speed
		add_child(ribbon)
		_ribbons.append(ribbon)


## The ribbons of a STRIP trail (empty when it leaves decal pieces).
func get_ribbons() -> Array[DecalRibbon3D]:
	return _ribbons


## Called by a FloatingOrigin (group floating_origin_listener) after the world was moved by [param offset],
## so that the shift does not count as a long walk. Call it yourself for another way of recentring the world.
func apply_world_shift(offset: Vector3) -> void:
	_last_position += offset


## Forget the way so far (after a teleport).
func reset() -> void:
	_has_last = false
	_carried = 0.0
	_last_position = global_position


func _physics_process(delta: float) -> void:
	if not _ribbons.is_empty():
		for ribbon in _ribbons:
			ribbon.active = active
		return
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
	# Not the car or character that carries this node.
	var node := get_parent()
	while node != null:
		var body := node as CollisionObject3D
		if body != null:
			query.exclude.append(body.get_rid())
		node = node.get_parent()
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
	var state_map := _find_state_map(point, hit["normal"])
	if mode == Mode.STEPS:
		_side = -_side
		point += right * side_offset * (_side if alternate else 1.0)
		if state_map != null:
			_stamp_step(state_map, point, direction)
			return null
		if alternate:
			# Style variant 0 is the right foot, variant 1 the left one (when the style has two).
			options["variant"] = 0 if _side > 0.0 else 1
		result = _manager.spawn(kind, point, hit["normal"], options)
	else:
		# The piece lies behind the position, as long as the step plus a little overlap.
		options["length"] = spacing * 1.08
		var middle: Vector3 = point - direction * spacing * 0.5
		var gaps := [0.0] if track_width <= 0.0 else [-track_width * 0.5, track_width * 0.5]
		if state_map != null:
			for gap in gaps:
				_stamp_track(state_map, middle + right * gap, direction)
			return null
		for gap in gaps:
			result = _manager.spawn(kind, middle + right * gap, hit["normal"], options)
	if result != null:
		stamped.emit(result)
	return result


# The surface state map that covers [param point], or null (no module, no map, outside its window, not flat ground).
func _find_state_map(point: Vector3, normal: Vector3) -> Node:
	if not use_surface_state or normal.y < 0.7 or not ClassDB.class_exists(&"SurfaceStateMap") or not is_inside_tree():
		return null
	for map in get_tree().get_nodes_in_group(&"surface_state_map"):
		if not map.call(&"is_ready"):
			continue
		# The finest level that is in use must cover the point, with a margin for the fading edge.
		var level := 1 if int(map.call(&"get_level_size", 1)) > 0 else 0
		var centre: Vector2 = map.call(&"get_level_centre", level)
		var half := 0.5 * float(map.call(&"get_level_size", level)) * float(map.call(&"get_level_cell", level)) * 0.8
		if absf(point.x - centre.x) < half and absf(point.z - centre.y) < half:
			return map
	return null


func _stamp_step(map: Node, point: Vector3, direction: Vector3) -> void:
	var options := {"flatten": 0.9, "tread_period": 0.02, "tread_depth": 0.7, "compaction": 0.8}
	options.merge(state_options, true)
	# 2 = SurfaceStateMap.PATTERN_BOOT. The foot is 28 cm long at size_scale 1.
	map.call(&"stamp", point, atan2(direction.z, direction.x), 0.14 * size_scale, 0.055 * size_scale, state_depth, 2, options)
	stamped_state.emit(point)


func _stamp_track(map: Node, middle: Vector3, direction: Vector3) -> void:
	var options := {"flatten": 0.9, "tread_period": 0.04, "tread_depth": 0.55, "compaction": 0.8, "fade": 0.0}
	options.merge(state_options, true)
	var half := direction * spacing * 0.54
	map.call(&"stamp_line", middle - half, middle + half, state_width * size_scale, state_depth, options)
	stamped_state.emit(middle)
