class_name DecalPuddles3D
extends Node3D
## Puddles that grow with the rain. Scatters decals over the ground below the box of this node;
## every puddle has its own threshold: the first appear in light rain, the last only when the ground is soaked.
## The wetness comes from the [DecalManager], which follows the [SurfaceWeather] node of the scene
## (or from you: set [member wetness] and turn [member follow_weather] off). This is the same weather the
## wet-surface overlay uses, so wet ground and puddles arrive together.
##
## Ground that cannot hold puddles is left out: only flat ground (see [member max_slope]) gets one.
##
## With a SurfaceStateMap (engine module surface_state) in the scene, each puddle inside the map's window is as full as
## the standing water the map holds at its spot: water that rain left, that ran together in hollows, soaked in and
## evaporated, or that sits in a footprint. Puddles outside the window, and builds without the module, keep following
## the weather. Use it for ground that does not read the map itself (roads, props, ground of other materials); the
## module's terrain and [SurfaceWeather] already show the map's water on their own.

@export var style: DecalStyle
## Area on the ground that is covered, centered on this node. The box is [member extents] in x and z.
@export var extents := Vector2(20.0, 20.0)
@export_range(0, 500, 1) var puddle_count := 24
@export_range(0.1, 20.0, 0.01, "or_greater", "suffix:m") var min_size := 1.2
@export_range(0.1, 20.0, 0.01, "or_greater", "suffix:m") var max_size := 4.5
@export_flags_3d_physics var ground_mask := 1
@export_range(0.0, 90.0, 1.0, "degrees") var max_slope := 15.0
@export var seed_value := 1
## Puddles keep this distance from each other (as a fraction of their sizes), so that they do not pile up. Each puddle
## texture already has lobes that run into each other, so close groups come from the textures.
@export_range(0.0, 1.5, 0.01) var spacing := 0.6
@export var follow_weather := true
@export_range(0.0, 1.0, 0.01) var wetness := 0.0:
	set(value):
		wetness = clampf(value, 0.0, 1.0)
		_refresh()
## Wetness below which there are no puddles at all, and the wetness at which all are full.
@export_range(0.0, 1.0, 0.01) var first_at := 0.35
@export_range(0.0, 1.0, 0.01) var all_at := 0.95
@export_group("Surface state map")
## Follow the water of a SurfaceStateMap where the scene has one and the puddle is inside its window.
@export var use_surface_state := true
## Standing water (meters) at which a puddle starts to show, and at which it is full.
@export_range(0.0, 0.05, 0.0001, "suffix:m") var water_first_at := 0.0008
@export_range(0.0, 0.05, 0.0001, "suffix:m") var water_full_at := 0.006
## How often the map is asked for the water at the puddles, in seconds.
@export_range(0.1, 10.0, 0.05, "suffix:s") var state_interval := 0.5

class Puddle:
	extends RefCounted
	var decal: Decal
	var threshold := 0.5
	var size := Vector3.ONE
	## From the surface state map: -1 = not covered by a window (follow the weather), otherwise the fill 0..1.
	var state_fill := -1.0

var _puddles: Array[Puddle] = []
var _timer := 0.0
var _state_timer := 0.0
var _map: Node = null
var _asked := PackedVector3Array()


func _ready() -> void:
	if style == null:
		style = DecalExamples.puddle_style()
	scatter.call_deferred()


## Place the puddles on the ground (again). Needs the ground's colliders in the scene.
func scatter() -> void:
	for puddle in _puddles:
		if is_instance_valid(puddle.decal):
			puddle.decal.queue_free()
	_puddles.clear()
	if not is_inside_tree() or not style.is_usable():
		return
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	var space := get_world_3d().direct_space_state
	var cos_limit := cos(deg_to_rad(max_slope))
	for i in range(puddle_count):
		var local := Vector3(rng.randf_range(-extents.x, extents.x) * 0.5, 0.0, rng.randf_range(-extents.y, extents.y) * 0.5)
		var origin := global_transform * local
		var query := PhysicsRayQueryParameters3D.create(origin + Vector3.UP * 20.0, origin - Vector3.UP * 40.0, ground_mask)
		var hit := space.intersect_ray(query)
		var threshold := lerpf(first_at, all_at, rng.randf())
		# Many small ones and a few big: the sizes are squared towards the small end.
		var size := lerpf(min_size, max_size, pow(rng.randf(), 2.2))
		var angle := rng.randf() * TAU
		var variant := style.pick_variant(rng.randf())
		if hit.is_empty() or (hit["normal"] as Vector3).y < cos_limit or variant == null:
			continue
		var crowded := false
		for other in _puddles:
			var d := Vector2(other.decal.global_position.x - hit["position"].x, other.decal.global_position.z - hit["position"].z).length()
			if d < spacing * 0.5 * (other.size.x + size):
				crowded = true
				break
		if crowded:
			continue
		var puddle := Puddle.new()
		var decal := Decal.new()
		var width := size * variant.size_scale
		puddle.size = Vector3(width, maxf(0.2, width * style.depth_factor * 0.5), width * style.aspect)
		decal.size = puddle.size
		decal.texture_albedo = variant.albedo
		decal.texture_normal = variant.normal
		decal.texture_orm = variant.orm
		decal.albedo_mix = style.albedo_mix
		decal.upper_fade = style.upper_fade
		decal.lower_fade = style.lower_fade
		decal.normal_fade = style.normal_fade
		decal.cull_mask = style.affect_layers
		decal.distance_fade_enabled = true
		decal.distance_fade_begin = style.distance_fade_begin
		decal.distance_fade_length = maxf(style.distance_fade_length, 0.01)
		add_child(decal)
		decal.global_transform = Transform3D(Basis(Vector3.UP, angle), hit["position"])
		puddle.decal = decal
		puddle.threshold = threshold
		_puddles.append(puddle)
	_refresh()


func get_puddle_count() -> int:
	return _puddles.size()


func _process(delta: float) -> void:
	_poll_state(delta)
	_timer += delta
	if _timer < 0.25 or not follow_weather:
		return
	_timer = 0.0
	var manager := DecalManager.of(self)
	if not is_equal_approx(manager.wetness, wetness):
		wetness = manager.wetness


# Asks the surface state map for the standing water at the puddles. The answer comes a frame or two later.
func _poll_state(delta: float) -> void:
	if _puddles.is_empty():
		return
	if not use_surface_state or not ClassDB.class_exists(&"SurfaceStateMap"):
		_forget_state()
		return
	_state_timer += delta
	if _state_timer < state_interval:
		return
	_state_timer = 0.0
	if not is_instance_valid(_map) or not _map.is_inside_tree():
		_forget_state()
		_map = null
		for map in get_tree().get_nodes_in_group(&"surface_state_map"):
			if map.is_class("SurfaceStateMap") and map.call(&"is_enabled"):
				_map = map
				map.connect(&"samples_ready", _on_samples_ready)
				break
	if _map == null or not _map.call(&"is_ready"):
		return
	var points := PackedVector3Array()
	for puddle in _puddles:
		points.append(puddle.decal.global_position if is_instance_valid(puddle.decal) else Vector3.ZERO)
	if _map.call(&"request_samples", points):
		_asked = points


func _on_samples_ready(points: PackedVector3Array, data: PackedFloat32Array) -> void:
	# Another node may have asked: only take the answer to our own question.
	if points != _asked or data.size() != points.size() * 5:
		return
	_asked = PackedVector3Array()
	for i in range(_puddles.size()):
		var puddle := _puddles[i]
		if data[i * 5] < 0.5:
			puddle.state_fill = -1.0
		else:
			puddle.state_fill = smoothstep(water_first_at, maxf(water_full_at, water_first_at + 0.0001), data[i * 5 + 3])
	_refresh()


func _forget_state() -> void:
	var changed := false
	for puddle in _puddles:
		if puddle.state_fill >= 0.0:
			puddle.state_fill = -1.0
			changed = true
	if changed:
		_refresh()


func _refresh() -> void:
	for puddle in _puddles:
		if not is_instance_valid(puddle.decal):
			continue
		var fill := smoothstep(puddle.threshold - 0.15, puddle.threshold + 0.1, wetness)
		if puddle.state_fill >= 0.0:
			fill = puddle.state_fill
		puddle.decal.visible = fill > 0.01
		puddle.decal.size = Vector3(puddle.size.x * lerpf(0.4, 1.0, fill), puddle.size.y, puddle.size.z * lerpf(0.4, 1.0, fill))
		puddle.decal.modulate = Color(1.0, 1.0, 1.0, fill)
