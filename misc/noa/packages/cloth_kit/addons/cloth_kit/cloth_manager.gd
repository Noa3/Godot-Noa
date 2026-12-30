class_name ClothManager
extends Node
## Decides which cloth simulates. Four times a second it looks at every [ClothPatch3D]: cloth that is
## too far from the camera or has been out of view for longer than its grace time sleeps, and when
## more cloth wants to simulate than [method ClothSettings.get_max_active] allows, the nearest ones
## (and those with the higher priority) win. A sleeping cloth keeps its last pose and costs nothing.
##
## One manager is created by the first cloth that enters the tree. Games need not touch it.

const TICK_SECONDS := 0.25

static var instance: ClothManager

var patches: Array[ClothPatch3D] = []
var _timer := 0.0


## Returns the manager of the scene tree, creating it when needed.
static func ensure(tree: SceneTree) -> ClothManager:
	if instance != null and is_instance_valid(instance):
		return instance
	instance = ClothManager.new()
	instance.name = "ClothManager"
	tree.root.add_child.call_deferred(instance)
	return instance


func register(patch: ClothPatch3D) -> void:
	if not patches.has(patch):
		patches.append(patch)


func unregister(patch: ClothPatch3D) -> void:
	patches.erase(patch)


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
	var sleep_distance := ClothSettings.get_sleep_distance()
	var wanting: Array = []
	patches = patches.filter(func(p: ClothPatch3D) -> bool: return is_instance_valid(p))
	for patch in patches:
		if not patch.is_inside_tree():
			continue
		var distance := 0.0
		var in_view := true
		if camera != null:
			var center := patch.get_world_center()
			distance = camera.global_position.distance_to(center)
			in_view = _sphere_in_view(planes, center, patch.get_bounding_radius())
		if in_view:
			patch._offscreen_time = 0.0
		else:
			patch._offscreen_time += delta
		var too_far := distance > sleep_distance * patch.sleep_distance_scale
		var hidden := not in_view and patch._offscreen_time > patch.offscreen_grace
		if patch.always_active or not (too_far or hidden):
			wanting.append([patch, distance])
		else:
			patch.set_wanted_awake(false)
	wanting.sort_custom(func(a: Array, b: Array) -> bool:
		var pa: int = a[0].priority
		var pb: int = b[0].priority
		return pa > pb if pa != pb else a[1] < b[1])
	var budget := ClothSettings.get_max_active()
	for i in wanting.size():
		if i < budget:
			wanting[i][0].set_wanted_awake(true)
		else:
			wanting[i][0].set_wanted_awake(false)


## Number of cloths that simulate now.
func get_active_count() -> int:
	var count := 0
	for patch in patches:
		if is_instance_valid(patch) and patch.is_awake():
			count += 1
	return count


static func _sphere_in_view(planes: Array[Plane], center: Vector3, radius: float) -> bool:
	for plane in planes:
		if plane.distance_to(center) > radius:
			return false
	return true
