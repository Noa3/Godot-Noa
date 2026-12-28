@tool
class_name SoftJiggle3D
extends Node
## The cheap level: bones that wobble. Name the bones that should jiggle (a breast bone, a belly bone,
## a cheek bone, a tail), pick a material and the bones swing on springs with damping and gravity,
## following the movement of the character. It uses the skeleton's own [SpringBoneSimulator3D], so
## it costs a fraction of a [SoftBodyRig3D] and fits crowds. It does not keep volume and does not
## yield to colliders; for close-ups use a [SoftRegion3D] on the same part.
##
## Each listed bone becomes a short chain with a virtual tail. The bone's rotation is what moves, so
## the mesh must be skinned to that bone. It sleeps when far from the camera (the bone then follows
## the animation only).

## The character's Skeleton3D.
@export var skeleton: NodePath:
	set(value):
		skeleton = value
		_request_build()
## Names of the bones that jiggle.
@export var bones: PackedStringArray = PackedStringArray():
	set(value):
		bones = value
		_request_build()
## The material of the tissue. It sets the swing speed and how fast it settles.
@export var tissue := SoftTissue.Kind.FAT_SOFT:
	set(value):
		tissue = value
		_request_build()
## Faster or slower swing (1 = the material's own speed).
@export_range(0.25, 4.0, 0.05) var wobble_speed := 1.0:
	set(value):
		wobble_speed = value
		_request_build()
## How quickly the swing dies out (1 = the material's own, 0 = never).
@export_range(0.0, 4.0, 0.05) var settling := 1.0:
	set(value):
		settling = value
		_request_build()
## Pull of gravity on the tail, in metres per second squared (0 = none). Gravity sags the tissue
## towards the ground, which the animation usually has already, so keep it small.
@export_range(0.0, 10.0, 0.05, "or_greater") var gravity := 0.0:
	set(value):
		gravity = value
		_request_build()
## Length of the virtual tail beyond the bone, in metres. Longer tails swing wider.
@export_range(0.01, 1.0, 0.005, "suffix:m") var tail_length := 0.08:
	set(value):
		tail_length = value
		_request_build()
## Radius of the tail for collisions with [SpringBoneCollision3D] shapes that are children of the skeleton.
@export_range(0.0, 0.5, 0.005, "suffix:m") var radius := 0.02:
	set(value):
		radius = value
		_request_build()
## Keep the swing from the character's own movement only (the world does not matter). Off = the
## character's movement through the world also makes it wobble (running, jumping, being hit).
@export var follow_character_only := false:
	set(value):
		follow_character_only = value
		_request_build()
@export_group("Budget")
## Never sleeps because of distance.
@export var always_active := false
## Factor on the sleep distance of the project settings (Noa > Soft Body > Sleep Distance).
@export_range(0.1, 10.0, 0.1, "or_greater") var sleep_distance_scale := 1.0

## The engine's spring bones push the tail back by a fixed step per frame, so the strength that gives
## a wanted swing speed depends on the frame rate. The values are calibrated for this one (the swing
## is a little faster at a lower frame rate and slower at a higher one).
const REFERENCE_FPS := 60.0

var _simulator: SpringBoneSimulator3D
var _timer := 0.0
var _build_queued := false


func _ready() -> void:
	build()
	set_process(not Engine.is_editor_hint())


func _exit_tree() -> void:
	_clear()


func _request_build() -> void:
	if not is_inside_tree() or _build_queued:
		return
	_build_queued = true
	build.call_deferred()


## Makes the spring chains (again). Returns the number of bones that jiggle.
func build() -> int:
	_build_queued = false
	_clear()
	var skel := get_node_or_null(skeleton) as Skeleton3D
	if skel == null:
		return 0
	var valid: PackedStringArray = PackedStringArray()
	for bone_name in bones:
		if skel.find_bone(bone_name) >= 0:
			valid.append(bone_name)
		else:
			push_warning("SoftJiggle3D: bone '%s' is not in the skeleton." % bone_name)
	if valid.is_empty():
		return 0
	var params := SoftTissue.get_parameters(tissue)
	var frequency := float(params["frequency"]) * wobble_speed
	var damping := float(params["damping"]) * settling
	_simulator = SpringBoneSimulator3D.new()
	_simulator.name = "SoftJiggleSimulator"
	_simulator.setting_count = valid.size()
	_simulator.external_force = Vector3.ZERO
	skel.add_child(_simulator, false, Node.INTERNAL_MODE_BACK)
	# The tail swings like a pendulum of the tail's length: omega^2 = stiffness * fps / length. The drag
	# takes away a share of the speed each frame.
	var stiffness := pow(TAU * frequency, 2.0) * tail_length / REFERENCE_FPS
	var drag := clampf(1.0 - exp(-damping / REFERENCE_FPS), 0.0, 1.0)
	for i in valid.size():
		_simulator.set_root_bone_name(i, valid[i])
		_simulator.set_end_bone_name(i, valid[i])
		_simulator.set_extend_end_bone(i, true)
		_simulator.set_end_bone_direction(i, SkeletonModifier3D.BONE_DIRECTION_FROM_PARENT)
		_simulator.set_end_bone_length(i, tail_length)
		_simulator.set_radius(i, radius)
		_simulator.set_stiffness(i, stiffness)
		_simulator.set_drag(i, drag)
		_simulator.set_gravity(i, gravity)
		_simulator.set_gravity_direction(i, Vector3.DOWN)
		_simulator.set_rotation_axis(i, SkeletonModifier3D.ROTATION_AXIS_ALL)
		if follow_character_only:
			_simulator.set_center_from(i, SpringBoneSimulator3D.CENTER_FROM_BONE)
			_simulator.set_center_bone_name(i, skel.get_bone_name(maxi(skel.get_bone_parent(skel.find_bone(valid[i])), 0)))
		else:
			_simulator.set_center_from(i, SpringBoneSimulator3D.CENTER_FROM_WORLD_ORIGIN)
	_simulator.reset()
	return valid.size()


## The spring simulator that was made (null before [method build] or when no bone is valid).
func get_simulator() -> SpringBoneSimulator3D:
	return _simulator


## Puts the bones back to rest, without swing.
func reset() -> void:
	if _simulator != null:
		_simulator.reset()


## Switches the swing on or off by hand (the budget check below does this by itself).
func set_jiggle_active(value: bool) -> void:
	if _simulator != null and _simulator.active != value:
		_simulator.active = value
		if value:
			_simulator.reset()


func _clear() -> void:
	if _simulator != null and is_instance_valid(_simulator):
		var parent := _simulator.get_parent()
		if parent != null:
			parent.remove_child(_simulator)
		_simulator.queue_free()
	_simulator = null


func _process(delta: float) -> void:
	_timer += delta
	if _timer < 0.25 or _simulator == null:
		return
	_timer = 0.0
	if always_active:
		set_jiggle_active(true)
		return
	var camera := get_viewport().get_camera_3d()
	var skel := get_node_or_null(skeleton) as Skeleton3D
	if camera == null or skel == null:
		return
	var distance := camera.global_position.distance_to(skel.global_position)
	set_jiggle_active(distance <= SoftSettings.get_sleep_distance() * sleep_distance_scale)
