class_name SoftBodyManager
extends Node
## Decides which soft rigs simulate. Four times a second it looks at every [SoftBodyRig3D]: rigs that
## are too far from the camera or have been out of view for a while sleep (the mesh shows the plain
## skinned pose), and when more regions want to simulate than [method SoftSettings.get_max_active]
## allows, the nearest ones (and those with the higher priority) win.
##
## One manager is created by the first rig that enters the tree. Games need not touch it.

const TICK_SECONDS := 0.25
const OFFSCREEN_GRACE := 2.0
## Shares of the sleep distance where the detail drops (see SoftBodyRig3D.set_detail_level).
const DETAIL_NEAR := 0.25
const DETAIL_MID := 0.5

static var instance: SoftBodyManager

var rigs: Array[SoftBodyRig3D] = []
var _timer := 0.0
var _offscreen := {}


static func ensure(tree: SceneTree) -> SoftBodyManager:
	if instance != null and is_instance_valid(instance):
		return instance
	instance = SoftBodyManager.new()
	instance.name = "SoftBodyManager"
	tree.root.add_child.call_deferred(instance)
	return instance


func register(rig: SoftBodyRig3D) -> void:
	if not rigs.has(rig):
		rigs.append(rig)


func unregister(rig: SoftBodyRig3D) -> void:
	rigs.erase(rig)
	_offscreen.erase(rig)


func _exit_tree() -> void:
	if instance == self:
		instance = null


func _process(delta: float) -> void:
	_timer += delta
	if _timer >= TICK_SECONDS:
		update(_timer)
		_timer = 0.0


## One decision round; [param delta] is the time since the last one. Public so that tests and games
## with their own timing can call it.
func update(delta: float) -> void:
	var camera := get_viewport().get_camera_3d() if is_inside_tree() else null
	var planes: Array[Plane] = []
	if camera != null:
		planes = camera.get_frustum()
	var sleep_distance := SoftSettings.get_sleep_distance()
	var wanting: Array = []
	rigs = rigs.filter(func(r: SoftBodyRig3D) -> bool: return is_instance_valid(r))
	for rig in rigs:
		if not rig.is_inside_tree() or not rig.is_built():
			continue
		var distance := 0.0
		var in_view := true
		if camera != null:
			var center := rig.get_world_center()
			distance = camera.global_position.distance_to(center)
			in_view = _sphere_in_view(planes, center, rig.get_bounding_radius())
		if in_view:
			_offscreen[rig] = 0.0
		else:
			_offscreen[rig] = float(_offscreen.get(rig, 0.0)) + delta
		var too_far := distance > sleep_distance * rig.sleep_distance_scale
		var hidden := not in_view and float(_offscreen[rig]) > OFFSCREEN_GRACE
		if rig.always_active or not (too_far or hidden):
			# Further away the tissue is small on the screen: fewer small steps are enough.
			var share := distance / maxf(sleep_distance * rig.sleep_distance_scale, 0.001)
			rig.set_detail_level(0 if share < DETAIL_NEAR else (1 if share < DETAIL_MID else 2))
			wanting.append([rig, distance])
		else:
			rig.set_wanted_awake(false)
	wanting.sort_custom(func(a: Array, b: Array) -> bool:
		var pa: int = a[0].priority
		var pb: int = b[0].priority
		return pa > pb if pa != pb else a[1] < b[1])
	var budget := SoftSettings.get_max_active()
	for entry: Array in wanting:
		var rig: SoftBodyRig3D = entry[0]
		var cost := maxi(1, rig.get_regions().size())
		if cost <= budget:
			rig.set_wanted_awake(true)
			budget -= cost
		else:
			rig.set_wanted_awake(false)


## Number of regions that simulate now.
func get_active_region_count() -> int:
	var count := 0
	for rig in rigs:
		if is_instance_valid(rig):
			count += rig.get_active_region_count()
	return count


static func _sphere_in_view(planes: Array[Plane], center: Vector3, radius: float) -> bool:
	for plane in planes:
		if plane.distance_to(center) > radius:
			return false
	return true
