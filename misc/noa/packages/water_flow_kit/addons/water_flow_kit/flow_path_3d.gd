class_name FlowPath3D
extends Path3D
## A river or brook as a [Path3D]: draw the curve from the spring downstream, set the width and the amount of water, and every
## point of it knows how fast the water runs, how deep it is and where it shoots into white water. The speeds come from the
## fall of the curve (a level stretch is slow and deep, a steep one fast and shallow), the discharge, the roughness of the bed
## and the width at that point.
##
## Use it for
##  - the speed of a scrolling water shader: [method apply_to_material] sets [code]flow_speed[/code] (and the foam) of a
##    material for a stretch of the river, so the texture runs as fast as the water does;
##  - things that float or swim: [method velocity_at] is the velocity of the water at a world position;
##  - gameplay: [method travel_time], [method sample_at_offset] (depth, speed, froude number).
##
## The curve is the water surface line. With a non-uniform scale on the node the metres are the node's metres, not the world's.

## Emitted when the profile was rebuilt (the curve or a setting changed).
signal profile_changed

## Width of the water in metres.
@export_range(0.1, 200.0, 0.1, "or_greater", "suffix:m") var width_m := 3.0:
	set(value):
		width_m = value
		_invalidate()
## Multiplies the width along the river: the curve runs over the length (x 0 to 1), y is the factor. Narrow places run faster.
@export var width_profile: Curve:
	set(value):
		width_profile = value
		_invalidate()
## All the water of the river, cubic metres per second. A brook carries 0.1 to 1, a small river 5 to 50.
@export_range(0.001, 5000.0, 0.001, "or_greater", "suffix:m³/s") var discharge_m3s := 0.5:
	set(value):
		discharge_m3s = value
		_invalidate()
## Roughness of the bed (Manning's n), see the constants of [WaterFlow]: 0.03 canal, 0.045 brook, 0.1 rocky torrent.
@export_range(0.01, 0.2, 0.001) var roughness := 0.045:
	set(value):
		roughness = value
		_invalidate()
## The fall is measured over this length, so that a bump of the curve does not become a waterfall.
@export_range(1.0, 100.0, 0.5, "suffix:m") var smoothing_m := 6.0:
	set(value):
		smoothing_m = value
		_invalidate()
## Deepest the water gets before it is a pond; sets the slowest speed of level water.
@export_range(0.1, 20.0, 0.05, "suffix:m") var max_depth_m := 0.6:
	set(value):
		max_depth_m = value
		_invalidate()
## Upper limit of the speed.
@export_range(0.5, 12.0, 0.1, "suffix:m/s") var max_speed := 4.0:
	set(value):
		max_speed = value
		_invalidate()
## Distance between the samples of the profile, metres.
@export_range(0.25, 20.0, 0.25, "suffix:m") var sample_interval_m := 1.0:
	set(value):
		sample_interval_m = value
		_invalidate()
## Water also pulls a floating thing this far beyond the bank edge ([method velocity_at]).
@export_range(0.0, 10.0, 0.1, "suffix:m") var reach_margin_m := 0.5

var _profile: FlowProfile


func _init() -> void:
	curve_changed.connect(_invalidate)


func _invalidate() -> void:
	_profile = null


## The profile of the whole river (built on first use, after a change of the curve or a setting built again).
func get_profile() -> FlowProfile:
	if _profile == null:
		_profile = _build()
		profile_changed.emit()
	return _profile


func _build() -> FlowProfile:
	if curve == null or curve.point_count < 2:
		return FlowProfile.new()
	var points := PackedVector3Array()
	var baked := curve.get_baked_points()
	for p in baked:
		points.append(p)
	return FlowProfile.build(points, width_m, discharge_m3s, roughness, smoothing_m, sample_interval_m, max_depth_m, max_speed, width_profile)


## Length of the river in metres.
func get_length() -> float:
	return get_profile().length


## Speed, depth, slope, froude, foam, width, position (local to this node) and direction at a distance along the river.
func sample_at_offset(offset: float) -> Dictionary:
	return get_profile().sample(offset)


func speed_at_offset(offset: float) -> float:
	return float(get_profile().sample(offset)["speed"])


## Seconds a floating thing needs from [param from_offset] to [param to_offset].
func travel_time(from_offset := 0.0, to_offset := -1.0) -> float:
	var profile := get_profile()
	return profile.travel_time(from_offset, profile.length if to_offset < 0.0 else to_offset)


## Velocity of the water at a world position: along the river at that point, with the speed there. Zero farther from the middle
## of the river than half the width plus [member reach_margin_m]. Speeds fall off to the banks (a quarter at the edge).
func velocity_at(world_position: Vector3) -> Vector3:
	var info := flow_info_at(world_position)
	return info.get("velocity", Vector3.ZERO)


## Offset along the river, distance from its middle, speed, depth, froude and velocity at a world position; empty if outside.
func flow_info_at(world_position: Vector3) -> Dictionary:
	var profile := get_profile()
	if not profile.is_valid():
		return {}
	var local := to_local(world_position)
	var near := profile.nearest(local)
	var s := profile.sample(near["offset"])
	var half_width: float = float(s["width"]) * 0.5
	var distance: float = near["distance"]
	if distance > half_width + reach_margin_m:
		return {}
	# fastest in the middle, a quarter of that at the bank edge
	var across := clampf(distance / maxf(half_width, 0.01), 0.0, 1.0)
	var factor := 1.0 - 0.75 * across * across
	var direction: Vector3 = global_transform.basis * s["direction"]
	var v: float = float(s["speed"]) * factor
	return {"offset": near["offset"], "distance": distance, "speed": v, "depth": s["depth"], "froude": s["froude"], "foam": s["foam"], "velocity": direction.normalized() * v}


## Mean speed of a stretch of the river, m/s.
func mean_speed(from_offset := 0.0, to_offset := -1.0) -> float:
	return get_profile().mean_speed(from_offset, to_offset)


## Speed in texture repeats per second for a scrolling shader: [param repeat_length_m] is how long one repeat of the texture
## is on the water.
func texture_speed_at(offset: float, repeat_length_m: float) -> float:
	return WaterFlow.texture_speed(speed_at_offset(offset), repeat_length_m)


## Sets [param speed_parameter] of a material's shader to the speed of the stretch from [param from_offset] to [param to_offset]
## (in texture repeats per second, with one repeat [param repeat_length_m] long; pass 1.0 to get metres per second) and, if the
## shader has a uniform called [param foam_parameter] (empty to skip), the foam amount (0 to 1). Returns false if the material
## has no such uniform.
func apply_to_material(material: ShaderMaterial, from_offset := 0.0, to_offset := -1.0, repeat_length_m := 1.0, speed_parameter := &"flow_speed", foam_parameter := &"") -> bool:
	if material == null or material.shader == null:
		return false
	var profile := get_profile()
	if not profile.is_valid():
		return false
	var end := profile.length if to_offset < 0.0 else to_offset
	var names := {}
	for uniform in material.shader.get_shader_uniform_list():
		names[uniform["name"]] = true
	var applied := false
	if names.has(String(speed_parameter)):
		material.set_shader_parameter(speed_parameter, WaterFlow.texture_speed(profile.mean_speed(from_offset, end), repeat_length_m))
		applied = true
	if foam_parameter != &"" and names.has(String(foam_parameter)):
		material.set_shader_parameter(foam_parameter, float(profile.sample((from_offset + end) * 0.5)["foam"]))
	return applied
