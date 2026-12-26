class_name DecalPathStrip3D
extends Node3D
## A ribbon on the ground along the curve of a [Path3D]: a tyre track that was driven before the game starts,
## a dirt path worn into the grass, a smear where something was dragged, a painted line. The same ribbon
## as [DecalRibbon3D] makes (smooth, no gaps, texture by length, lying on the ground), built at once from the
## curve. It reads only the curve, so any tool that edits a [Curve3D] can drive it.
##
## It is built when the scene starts ([member build_on_ready]) or when you call [method rebuild]. It stays until
## you call [method clear] (it does not fade by age, unless [member fade_by_age] is on).

@export var path: Path3D
## The look. Empty = the [DecalManager]'s library by [member kind] (and by the weather).
@export var style: RibbonStyle
@export var kind: StringName = &"tyre"
@export_range(0.1, 10.0, 0.01, "or_greater") var width_scale := 1.0
@export_range(0.0, 2.0, 0.01) var strength := 1.0
## 0..1: darker and smeared, like a skid.
@export_range(0.0, 1.0, 0.01) var skid := 0.0
## Fade in and out at the two ends.
@export var fade_ends := true
@export var fade_by_age := false
@export_flags_3d_physics var ground_mask := 1
@export_range(0.0, 50.0, 0.01, "suffix:m") var ray_up := 3.0
@export_range(0.0, 100.0, 0.01, "suffix:m") var ray_down := 6.0
@export var build_on_ready := true
## A lateral offset, in meters, to the right of the curve (two strips along one curve make two tracks).
@export_range(-20.0, 20.0, 0.01, "or_greater", "or_less", "suffix:m") var side_offset := 0.0
@export var follow_weather := true

var _strand: RibbonStrand
var _manager: DecalManager
var _timer := 0.0
var _time := 0.0


func _ready() -> void:
	if Engine.is_editor_hint():
		return
	_manager = DecalManager.of(self)
	if build_on_ready:
		rebuild.call_deferred()


func _exit_tree() -> void:
	clear()


func clear() -> void:
	if _strand != null:
		_strand.free_all()
		_strand = null


func get_strand() -> RibbonStrand:
	return _strand


## Build the ribbon again from the curve. Needs the ground's colliders in the scene.
func rebuild() -> void:
	clear()
	if path == null or path.curve == null or not is_inside_tree():
		return
	# The physics space can be asked in the physics frame.
	if get_tree() != null and not Engine.is_in_physics_frame():
		await get_tree().physics_frame
		if not is_inside_tree():
			return
	var curve := path.curve
	var length := curve.get_baked_length()
	if length < 0.05:
		return
	if _manager == null or not is_instance_valid(_manager):
		_manager = DecalManager.of(self)
	var current := _style()
	if current == null or not current.is_usable():
		return
	var space := get_world_3d().direct_space_state
	var mask := ground_mask
	var up := ray_up
	var down := ray_down
	var ground := func(point: Vector3) -> Dictionary:
		var query := PhysicsRayQueryParameters3D.create(point + Vector3.UP * up, point - Vector3.UP * down, mask)
		var hit := space.intersect_ray(query)
		if hit.is_empty():
			return {}
		return {"position": hit["position"], "normal": hit["normal"]}
	var count := maxi(2, int(ceil(length / current.sample_spacing)) + 1)
	_strand = RibbonStrand.new(current, _manager.get_container(), ground, 0.0, not fade_ends)
	var transform_ := path.global_transform
	var width := current.width * width_scale
	for i in range(count):
		var local := curve.sample_baked(length * float(i) / (count - 1))
		var world := transform_ * local
		var ahead := transform_ * curve.sample_baked(minf(length * float(i + 1) / (count - 1), length))
		var behind := transform_ * curve.sample_baked(maxf(length * float(i - 1) / (count - 1), 0.0))
		var tangent := (ahead - behind)
		tangent.y = 0.0
		if side_offset != 0.0 and tangent.length_squared() > 1e-8:
			world += tangent.normalized().cross(Vector3.UP) * side_offset
		_strand.add_point(world, width, current.strength * strength / maxf(current.strength, 0.001), skid, current.berm, 0.0)
	_strand.finish(0.0, fade_ends)
	_strand.set_wetness(_manager.wetness if follow_weather else 0.0)


func _style() -> RibbonStyle:
	if style != null:
		return style
	if _manager == null or _manager.library == null:
		return null
	return _manager.library.find_ribbon(kind, &"", _manager.get_weather_state())


func _process(delta: float) -> void:
	_time += delta
	_timer += delta
	if _timer < 0.25 or _strand == null:
		return
	_timer = 0.0
	if follow_weather and _manager != null and is_instance_valid(_manager):
		_strand.set_wetness(_manager.wetness)
	if fade_by_age:
		_strand.update(_time)
