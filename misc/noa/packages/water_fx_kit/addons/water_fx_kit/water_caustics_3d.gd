class_name WaterCaustics3D
extends Node3D
## Sunlight that the waves of a BBWater node focus into bright, moving lines on the floor under the water.
##
## Add it as a child of the BBWater node (or point [member water] at one). Every few frames the waves are
## turned into a map of focused light on the graphics card, and a compositor effect brightens the lit floor
## below the water level with it. Because the effect works on the colour the scene has already lit, shadows
## and the colour of the floor are respected: a floor in shadow stays dark, a dark floor shows weak lines.
##
## Forward+ only for now. In the Compatibility renderer (no compute shaders, no compositor effects) and in the
## Mobile renderer (its colour buffer cannot be written by compute shaders) the node does nothing and
## [member status] says so. Nothing changes in a project until the node is in a scene.

enum Quality { LOW, MEDIUM, HIGH, ULTRA }

## Cells of the caustics map per side, floor map cells per side, frames between updates, floor rays per frame.
const CELLS := [128, 192, 320, 512]
const FLOOR_CELLS := [32, 32, 64, 128]
const UPDATE_EVERY := [4, 3, 2, 1]
const RAYS := [24, 48, 96, 192]
## Mean angular radius of the sun disc in radians. The map is soft on this scale.
const SUN_RADIUS := 0.0047

## The water that makes the waves. Empty: the parent if it is a BBWater, else the first BBWater in the scene.
@export var water: Node3D
## The sun. Empty: the first DirectionalLight3D in the scene.
@export var sun: DirectionalLight3D
## What the window follows (its position). Empty: the current camera.
@export var target: Node3D
## Width of the square area, in meters, that gets caustics around the target.
@export_range(8.0, 400.0, 1.0, "or_greater") var window_size := 30.0
@export var quality: Quality = Quality.HIGH:
	set(value):
		quality = value
		if is_inside_tree():
			rebuild()
## How strongly the floor is modulated. 1 is the physical ratio to flat water: the lines are brighter and the floor
## between them darker by the same amount, so the mean brightness does not change. 0 switches the effect off.
@export_range(0.0, 4.0, 0.05, "or_greater") var strength := 1.0
## Colour of the change (white: lines and the floor between them keep its colour; bluish: tinted lines).
@export var tint := Color(0.9, 0.97, 1.0)
## Widens the sun's disc: 1 is the real sun (hair-thin lines), larger values give softer, calmer lines.
@export_range(0.5, 12.0, 0.1) var softness := 3.0
## Depth in meters at which the lines have faded to a third.
@export_range(0.5, 60.0, 0.5, "or_greater") var fade_depth := 8.0
## Depth of the floor where no ray finds one, in meters below the water.
@export_range(0.2, 200.0, 0.1, "or_greater") var default_floor_depth := 6.0
## Physics layers that count as floor for the depth rays.
@export_flags_3d_physics var ground_mask := 1
## Hides the lines where something on the screen is between the floor and the sun (a shadow of a pier, a boat, a
## rock). The scene's own lighting already darkens such a floor, but the lines would keep their share of the
## remaining ambient light. Looks at the depth buffer only, so it misses occluders that are off screen.
@export_range(0.0, 1.0, 0.05) var occlusion := 1.0
## How far towards the sun, in meters, the occlusion test looks.
@export_range(1.0, 200.0, 1.0, "or_greater") var occlusion_reach := 20.0
## Adds the effect to the compositor of the current camera. Turn off to place [method get_effect] yourself.
@export var attach_to_camera := true
@export var enabled := true:
	set(value):
		enabled = value
		if _effect != null:
			_effect.enabled = value

## "GPU" when it works, else why not.
var status := "starting"

var _gpu: WaterCausticsGpu
var _effect: WaterCausticsEffect
var _waves := WaterFxWaves.new()
var _origin := Vector2.ZERO
var _has_window := false
var _floor := PackedFloat32Array()
var _floor_valid := PackedByteArray()
var _dirty: Array[int] = []
var _cursor := 0
var _floor_changed := false
var _frame := 0
var _attached_camera: Camera3D
var _last_toward := Vector3.UP
var _ripple_strength := 0.15
var _ripple_scale := 2.0


func _ready() -> void:
	rebuild()


func _exit_tree() -> void:
	_detach_effect()
	if _gpu != null:
		_gpu.free_resources()
		_gpu = null
	_effect = null


## The compositor effect, for placing it by hand (see attach_to_camera).
func get_effect() -> WaterCausticsEffect:
	return _effect


func get_gpu() -> WaterCausticsGpu:
	return _gpu


## Counts of the map, to compare with the quality table (diagnostics).
func get_map_cells() -> int:
	return CELLS[quality]


func rebuild() -> void:
	_detach_effect()
	if _gpu != null:
		_gpu.free_resources()
	_gpu = null
	_effect = null
	_has_window = false
	if not WaterCausticsGpu.is_supported():
		status = "unsupported: needs compute shaders and compositor effects (Forward+ renderer)"
		return
	_gpu = WaterCausticsGpu.new()
	if not _gpu.setup(CELLS[quality], FLOOR_CELLS[quality]):
		status = "unsupported: " + _gpu.error
		return
	_effect = WaterCausticsEffect.new()
	_effect.gpu = _gpu
	_effect.enabled = enabled
	status = "GPU"


func _find_water() -> Node3D:
	if water != null and is_instance_valid(water):
		return water
	var p := get_parent()
	if WaterFxWaves.is_water(p):
		return p as Node3D
	for n in get_tree().root.find_children("*", "BBWater", true, false):
		return n as Node3D
	return null


func _find_sun() -> DirectionalLight3D:
	if sun != null and is_instance_valid(sun):
		return sun
	for n in get_tree().root.find_children("*", "DirectionalLight3D", true, false):
		var l := n as DirectionalLight3D
		if l.visible:
			return l
	return null


func _target_position() -> Vector3:
	if target != null and is_instance_valid(target):
		return target.global_position
	var cam := get_viewport().get_camera_3d()
	if cam != null:
		return cam.global_position
	return global_position


func _process(_delta: float) -> void:
	if _gpu == null or _effect == null or _gpu.failed:
		if _gpu != null and _gpu.failed:
			status = "failed: " + _gpu.error
		return
	_frame += 1
	if _frame % 30 == 1:
		_attach_effect()
	var w := _find_water()
	var l := _find_sun()
	if w == null or l == null or not WaterFxWaves.is_water(w):
		status = "waiting for a BBWater node and a DirectionalLight3D"
		_effect.tint.a = 0.0
		return
	if _effect.unsupported_reason != "":
		status = "unsupported: " + _effect.unsupported_reason
		return
	status = "GPU"
	_waves.read(w)
	_ripple_strength = float(w.get("detail_strength"))
	_ripple_scale = float(w.get("detail_scale"))
	var toward := l.global_basis.z.normalized()
	_last_toward = toward
	var level := _waves.level
	_update_window(level)
	var sun_up := clampf(toward.y * 4.0, 0.0, 1.0)
	_effect.window = Vector4(_origin.x, _origin.y, window_size, level)
	_effect.fade_depth = fade_depth
	_effect.sun_direction = toward
	_effect.occlusion = occlusion
	_effect.occlusion_reach = occlusion_reach
	_effect.tint = Color(tint.r, tint.g, tint.b, strength * sun_up)
	if not enabled or sun_up <= 0.0 or _frame % UPDATE_EVERY[quality] != 0:
		return
	_gpu.update(_build_params(toward, level), _take_floor())


func _build_params(toward: Vector3, level: float) -> PackedFloat32Array:
	var p := PackedFloat32Array()
	p.resize(WaterCausticsGpu.PARAM_FLOATS)
	_waves.write_to(p)
	var cells: int = CELLS[quality]
	var cell := window_size / float(cells)
	set_vec4(p, 8, _origin.x, _origin.y, cell, float(cells))
	# The beams start on the water surface, shifted against the way they travel so that they land inside the window.
	var run := horizontal_run(toward)
	var depth := _mean_depth(level)
	var start := _origin - run * depth
	set_vec4(p, 9, start.x, start.y, float(FLOOR_CELLS[quality]), 0.0)
	set_vec4(p, 10, toward.x, toward.y, toward.z, level)
	set_vec4(p, 11, _waves.time, SUN_RADIUS * softness, 1.0 / 1.333, 0.02)
	set_vec4(p, 12, 0.0, fade_depth, 16.0, 0.0)
	set_vec4(p, 13, _ripple_strength, _ripple_scale, 0.0, 0.0)
	return p


static func set_vec4(p: PackedFloat32Array, slot: int, x: float, y: float, z: float, w: float) -> void:
	p[slot * 4] = x
	p[slot * 4 + 1] = y
	p[slot * 4 + 2] = z
	p[slot * 4 + 3] = w


## Horizontal way per meter of descent of sunlight that has entered flat water.
static func horizontal_run(toward: Vector3) -> Vector2:
	# Snell's law at a flat surface: the horizontal part shrinks by the ratio of the indices.
	var eta := 1.0 / 1.333
	var horizontal := Vector2(-toward.x, -toward.z) * eta
	var rest := 1.0 - horizontal.length_squared()
	if rest <= 0.0001:
		return Vector2.ZERO
	return horizontal / sqrt(rest)


func _mean_depth(level: float) -> float:
	var sum := 0.0
	var count := 0
	for i in _floor.size():
		if _floor_valid[i] != 0:
			sum += level - _floor[i]
			count += 1
	if count == 0:
		return default_floor_depth
	return clampf(sum / count, 0.1, 200.0)


func _take_floor() -> PackedFloat32Array:
	if not _floor_changed:
		return PackedFloat32Array()
	_floor_changed = false
	return _floor.duplicate()


# --- the window and the floor map -------------------------------------------------------------------------------

func _update_window(level: float) -> void:
	var m: int = FLOOR_CELLS[quality]
	var fcell := window_size / float(m)
	var c := _target_position()
	var center := Vector2(c.x, c.z)
	var win_center := _origin + Vector2.ONE * window_size * 0.5
	if _has_window and absf(center.x - win_center.x) < window_size * 0.2 and absf(center.y - win_center.y) < window_size * 0.2:
		return
	var new_origin := Vector2(snappedf(center.x - window_size * 0.5, fcell), snappedf(center.y - window_size * 0.5, fcell))
	var old := _floor
	var old_valid := _floor_valid
	var dx := roundi((new_origin.x - _origin.x) / fcell)
	var dz := roundi((new_origin.y - _origin.y) / fcell)
	_floor = PackedFloat32Array()
	_floor.resize(m * m)
	_floor.fill(level - default_floor_depth)
	_floor_valid = PackedByteArray()
	_floor_valid.resize(m * m)
	_dirty.clear()
	var had_old := _has_window and old.size() == m * m
	for j in m:
		for i in m:
			var oi := i + dx
			var oj := j + dz
			if had_old and oi >= 0 and oj >= 0 and oi < m and oj < m and old_valid[oj * m + oi] != 0:
				_floor[j * m + i] = old[oj * m + oi]
				_floor_valid[j * m + i] = 1
			else:
				_dirty.append(j * m + i)
	_origin = new_origin
	_has_window = true
	_floor_changed = true


func _physics_process(_delta: float) -> void:
	if not _has_window or _gpu == null or not is_inside_tree():
		return
	var w := _find_water()
	if w == null:
		return
	var m: int = FLOOR_CELLS[quality]
	var fcell := window_size / float(m)
	var level := w.global_position.y
	var space := get_world_3d().direct_space_state
	var budget: int = RAYS[quality]
	# New cells first; once the map is complete, a slow sweep notices a moved floor.
	var refresh := _dirty.is_empty()
	if refresh:
		budget = maxi(1, budget / 4)
	for n in budget:
		var idx := 0
		if refresh:
			_cursor = (_cursor + 1) % (m * m)
			idx = _cursor
		else:
			if _dirty.is_empty():
				break
			idx = _dirty.pop_back()
		var x := _origin.x + (float(idx % m) + 0.5) * fcell
		var z := _origin.y + (float(idx / m) + 0.5) * fcell
		var q := PhysicsRayQueryParameters3D.create(Vector3(x, level + 40.0, z), Vector3(x, level - 200.0, z), ground_mask)
		var hit := space.intersect_ray(q)
		var h := level - default_floor_depth
		if not hit.is_empty():
			h = (hit["position"] as Vector3).y
		if absf(_floor[idx] - h) > 0.005:
			_floor[idx] = h
			_floor_changed = true
		if not refresh or _floor_valid[idx] == 0:
			_floor_valid[idx] = 1
			_floor_changed = true


# --- compositor ----------------------------------------------------------------------------------------------------

func _attach_effect() -> void:
	if not attach_to_camera or _effect == null:
		return
	var cam := get_viewport().get_camera_3d()
	if cam == _attached_camera:
		return
	_detach_effect()
	if cam == null:
		return
	if cam.compositor == null:
		cam.compositor = Compositor.new()
	var list := cam.compositor.compositor_effects.duplicate()
	if not list.has(_effect):
		list.append(_effect)
	cam.compositor.compositor_effects = list
	_attached_camera = cam


func _detach_effect() -> void:
	if _attached_camera != null and is_instance_valid(_attached_camera) and _attached_camera.compositor != null and _effect != null:
		var list := _attached_camera.compositor.compositor_effects.duplicate()
		list.erase(_effect)
		_attached_camera.compositor.compositor_effects = list
	_attached_camera = null


func _get_configuration_warnings() -> PackedStringArray:
	var w := PackedStringArray()
	if water == null and not WaterFxWaves.is_water(get_parent()):
		w.append("Put this node below a BBWater node or set Water.")
	return w
