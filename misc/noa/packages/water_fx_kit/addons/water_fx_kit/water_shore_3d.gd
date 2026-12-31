class_name WaterShore3D
extends Node3D
## Spray, foam and bubbles where the waves of a BBWater node hit rocks, walls and the beach, and wet rock that dries again.
##
## Add it as a child of the BBWater node (or point [member water] at one). Physics rays around the target find the
## places where ground meets the wave band (the "sites"). On the graphics card each site is checked against the speed
## of the water running into it, and hard hits release spray that flies and falls back, foam that rides the surface
## and bubbles that rise. The pool of tracers has a fixed size per quality level, so the cost is bounded.
##
## The wetness of the sites goes into a [SurfaceStateMap] (if the scene has one), where it dries by itself. That part
## works in every renderer; the tracers need compute shaders (Forward+ and Mobile). Nothing changes in a project
## until the node is in a scene.

enum Quality { LOW, MEDIUM, HIGH, ULTRA }

## Tracer pool size, site limit, scan radius in meters, site spacing in meters, rays per physics frame.
const TRACERS := [512, 2048, 8192, 32768]
const SITES := [128, 512, 1024, 2048]
const RADIUS := [20.0, 30.0, 40.0, 60.0]
const SPACING := [1.5, 1.0, 0.75, 0.6]
const RAYS := [24, 48, 96, 192]
## Sites whose wetness is updated per physics frame.
const WET_PER_FRAME := 8
const TRACER_SHADER := preload("res://addons/water_fx_kit/shaders/shore_tracers.gdshader")

## The water that makes the waves. Empty: the parent if it is a BBWater, else the first BBWater in the scene.
@export var water: Node3D
## What the scan area follows. Empty: the current camera.
@export var target: Node3D
## The map that keeps the wet rock. Empty: the first SurfaceStateMap in the scene, if there is one.
@export var surface_map: Node
@export var quality: Quality = Quality.MEDIUM:
	set(value):
		quality = value
		if is_inside_tree():
			rebuild()
## How hard spray is thrown for a given hit. 0 switches spray, foam and bubbles off.
@export_range(0.0, 8.0, 0.1, "or_greater") var splash_energy := 3.0
## Foam that stays on the water, in seconds.
@export_range(0.5, 12.0, 0.1, "or_greater") var foam_seconds := 4.0
## How much of the wave height around the water level counts as the zone where waves reach the ground.
@export_range(0.1, 3.0, 0.05, "or_greater") var band := 0.7
## Wet the rock and sand the waves reach (needs a SurfaceStateMap).
@export var wet_ground := true
## Radius of one wet spot in meters, and how fast it wets.
@export_range(0.05, 3.0, 0.05, "or_greater") var wet_radius := 0.5
@export_range(0.0, 4.0, 0.05, "or_greater") var wet_rate := 1.0
## Physics layers that count as ground and walls.
@export_flags_3d_physics var ground_mask := 1
## Colour of the spray and foam (a bit of light is added from the sun).
@export var color := Color(1, 1, 1)
@export var enabled := true:
	set(value):
		enabled = value
		if _draw != null:
			_draw.visible = value

## "GPU" when the tracers run on the graphics card, "wetness only" without compute shaders, else why not.
var status := "starting"
## Number of sites found so far.
var site_count := 0

var _gpu: WaterShoreGpu
var _draw: MultiMeshInstance3D
var _material: ShaderMaterial
var _waves := WaterFxWaves.new()
var _sites: Array[Dictionary] = []
var _next_sites: Array[Dictionary] = []
var _cells: Array[Vector2i] = []
var _cursor := 0
var _origin := Vector2.ZERO
var _has_scan := false
var _upload := false
var _wet_cursor := 0
var _wet_time := {}
var _frame := 0
var _map_cache: Node


func _ready() -> void:
	rebuild()


func _exit_tree() -> void:
	_free_gpu()


func get_gpu() -> WaterShoreGpu:
	return _gpu


## The sites found so far: dictionaries with "position" and "normal".
func get_sites() -> Array[Dictionary]:
	return _sites


func rebuild() -> void:
	_free_gpu()
	_has_scan = false
	_sites.clear()
	site_count = 0
	if not WaterShoreGpu.is_supported():
		status = "wetness only: no compute shaders in this renderer"
		return
	_gpu = WaterShoreGpu.new()
	if not _gpu.setup(TRACERS[quality], SITES[quality]):
		status = "wetness only: " + _gpu.error
		return
	_draw = MultiMeshInstance3D.new()
	_draw.name = "ShoreTracers"
	_draw.top_level = true
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	var quad := QuadMesh.new()
	quad.size = Vector2.ONE
	mm.mesh = quad
	mm.instance_count = _gpu.capacity
	var identity := PackedFloat32Array()
	identity.resize(_gpu.capacity * 12)
	for i in _gpu.capacity:
		identity[i * 12] = 1.0
		identity[i * 12 + 5] = 1.0
		identity[i * 12 + 10] = 1.0
	mm.buffer = identity
	_draw.multimesh = mm
	_draw.custom_aabb = AABB(Vector3(-1000, -1000, -1000), Vector3(2000, 2000, 2000))
	_draw.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_material = ShaderMaterial.new()
	_material.shader = TRACER_SHADER
	# Drawn after the water, which is transparent too and would otherwise cover the foam on its surface.
	_material.render_priority = 10
	_material.set_shader_parameter("pos_tex", _gpu.position_texture)
	_draw.material_override = _material
	_draw.visible = enabled
	add_child(_draw, false, Node.INTERNAL_MODE_BACK)
	status = "GPU"


func _free_gpu() -> void:
	if _draw != null:
		_draw.queue_free()
		_draw = null
	_material = null
	if _gpu != null:
		_gpu.free_resources()
		_gpu = null


func _find_water() -> Node3D:
	if water != null and is_instance_valid(water):
		return water
	var p := get_parent()
	if WaterFxWaves.is_water(p):
		return p as Node3D
	for n in get_tree().root.find_children("*", "BBWater", true, false):
		return n as Node3D
	return null


func _find_map() -> Node:
	if surface_map != null and is_instance_valid(surface_map):
		return surface_map
	if _map_cache != null and is_instance_valid(_map_cache):
		return _map_cache
	if ClassDB.class_exists(&"SurfaceStateMap"):
		for n in get_tree().root.find_children("*", "SurfaceStateMap", true, false):
			_map_cache = n
			return n
	return null


func _target_position() -> Vector3:
	if target != null and is_instance_valid(target):
		return target.global_position
	var cam := get_viewport().get_camera_3d()
	if cam != null:
		return cam.global_position
	return global_position


# --- sites ---------------------------------------------------------------------------------------------------------


func _start_scan(center: Vector2) -> void:
	var spacing: float = SPACING[quality]
	var n := int(ceil(RADIUS[quality] / spacing))
	_origin = Vector2(snappedf(center.x, spacing), snappedf(center.y, spacing))
	_cells.clear()
	for z in range(-n, n + 1):
		for x in range(-n, n + 1):
			if x * x + z * z <= n * n:
				_cells.append(Vector2i(x, z))
	_cells.sort_custom(func(a: Vector2i, b: Vector2i) -> bool:
		return a.length_squared() < b.length_squared())
	_cursor = 0
	_next_sites.clear()
	_has_scan = true


func _scan(level: float, max_h: float) -> void:
	var space := get_world_3d().direct_space_state
	var spacing: float = SPACING[quality]
	var budget: int = RAYS[quality] * (8 if _sites.is_empty() else 1)
	var cap: int = SITES[quality]
	var reach_up := max_h + band
	var reach_down := max_h + band
	while budget > 0 and _cursor < _cells.size():
		var c := _cells[_cursor]
		_cursor += 1
		var x := _origin.x + c.x * spacing
		var z := _origin.y + c.y * spacing
		var q := PhysicsRayQueryParameters3D.create(Vector3(x, level + 60.0, z), Vector3(x, level - 100.0, z), ground_mask)
		var hit := space.intersect_ray(q)
		budget -= 1
		var ground := level - 100.0
		if not hit.is_empty():
			var p: Vector3 = hit["position"]
			ground = p.y
			if p.y > level - reach_down and p.y < level + reach_up:
				_add_site(p, hit["normal"], cap)
		# Water cells: walls at the water line are found by rays along the surface.
		if ground < level + reach_up:
			for d in [Vector2(1, 0), Vector2(-1, 0), Vector2(0, 1), Vector2(0, -1)]:
				var from := Vector3(x, level, z)
				var wq := PhysicsRayQueryParameters3D.create(from, from + Vector3(d.x, 0, d.y) * spacing * 1.1, ground_mask)
				var wh := space.intersect_ray(wq)
				budget -= 1
				if not wh.is_empty():
					var nrm: Vector3 = wh["normal"]
					if nrm.y < 0.8:
						_add_site(wh["position"], nrm, cap)
	if _cursor >= _cells.size():
		_finish_scan()


func _add_site(p: Vector3, n: Vector3, cap: int) -> void:
	if _next_sites.size() < cap:
		_next_sites.append({"position": p, "normal": n.normalized()})


func _finish_scan() -> void:
	_sites = _next_sites.duplicate()
	_next_sites.clear()
	site_count = _sites.size()
	_upload = true
	_has_scan = false
	_wet_time.clear()


func _pack_sites() -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(_sites.size() * 8)
	for i in _sites.size():
		var p: Vector3 = _sites[i]["position"]
		var n: Vector3 = _sites[i]["normal"]
		out[i * 8] = p.x
		out[i * 8 + 1] = p.y
		out[i * 8 + 2] = p.z
		out[i * 8 + 4] = n.x
		out[i * 8 + 5] = n.y
		out[i * 8 + 6] = n.z
	return out


# --- frame ---------------------------------------------------------------------------------------------------------


func _physics_process(delta: float) -> void:
	if not enabled:
		return
	var w := _find_water()
	if w == null or not WaterFxWaves.is_water(w):
		return
	_waves.read(w)
	var tp := _target_position()
	var center := Vector2(tp.x, tp.z)
	if not _has_scan:
		# Rescan slowly when the target has moved; the first scan starts at once.
		var moved: bool = center.distance_to(_origin) > float(RADIUS[quality]) * 0.35
		if _sites.is_empty() and _next_sites.is_empty() and _cursor == 0 or moved or _frame % 600 == 599:
			_start_scan(center)
	if _has_scan:
		_scan(_waves.level, _waves.max_height())
	_frame += 1
	if wet_ground:
		_wet_sites(delta)


func _process(delta: float) -> void:
	if _gpu == null or not enabled or _gpu.failed:
		if _gpu != null and _gpu.failed:
			status = "failed: " + _gpu.error
		return
	var w := _find_water()
	if w == null or not WaterFxWaves.is_water(w) or not _gpu.ready_on_gpu:
		return
	_waves.read(w)
	var block := PackedFloat32Array()
	block.resize(WaterShoreGpu.PARAM_FLOATS)
	_waves.write_to(block)
	var count := _sites.size()
	var energy := splash_energy
	block[32] = float(count) if energy > 0.0 else 0.0
	block[33] = float(_gpu.capacity)
	block[34] = _waves.time
	block[35] = minf(delta, 0.05)
	block[36] = _waves.level
	block[37] = 9.81
	block[38] = energy
	block[39] = foam_seconds
	block[40] = band
	block[41] = 0.9 * energy
	block[42] = float(Engine.get_process_frames() % 65536)
	block[43] = float(_gpu.rows())
	var sites := PackedFloat32Array()
	if _upload:
		sites = _pack_sites()
		_upload = false
		_gpu.update(block, sites, true)
	else:
		_gpu.update(block)
	_material.set_shader_parameter("tint", _tint())


func _tint() -> Vector3:
	var light := 0.55
	var sun: DirectionalLight3D
	for n in get_tree().root.find_children("*", "DirectionalLight3D", true, false):
		sun = n
		break
	if sun != null:
		light = clampf(0.45 + 0.4 * sun.light_energy, 0.3, 1.0)
	return Vector3(color.r, color.g, color.b) * light


# --- wetness -------------------------------------------------------------------------------------------------------


func _wet_sites(delta: float) -> void:
	var map := _find_map()
	if map == null or _sites.is_empty():
		return
	if map.has_method("is_ready") and not map.is_ready():
		return
	var now := _waves.time
	var n := mini(WET_PER_FRAME, _sites.size())
	for k in n:
		_wet_cursor = (_wet_cursor + 1) % _sites.size()
		var s := _sites[_wet_cursor]
		var p: Vector3 = s["position"]
		var nrm: Vector3 = s["normal"]
		var last: float = _wet_time.get(_wet_cursor, now - delta * float(_sites.size()) / float(WET_PER_FRAME))
		_wet_time[_wet_cursor] = now
		var elapsed := clampf(now - last, 0.0, 1.0)
		var xz := Vector2(p.x, p.z)
		var h := _waves.height_at(xz)
		var rel := p.y - h
		var v := _waves.velocity_at(xz)
		var impact := maxf(-v.dot(nrm), 0.0) + 0.8 * maxf(v.y, 0.0) * (1.0 - maxf(nrm.y, 0.0))
		# Spray reaches higher than the water does.
		var reach := band + impact * splash_energy * 0.15
		if rel > reach or rel < -band:
			continue
		var cover := 1.0 - clampf(rel / reach, 0.0, 1.0) * 0.5 if rel > 0.0 else 1.0
		var amount := (cover * 0.5 + impact * 0.5) * elapsed * wet_rate
		if amount > 0.004:
			map.wet(p, wet_radius, amount)
