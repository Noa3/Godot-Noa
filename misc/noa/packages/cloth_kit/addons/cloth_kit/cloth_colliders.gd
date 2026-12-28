@tool
class_name ClothColliders3D
extends Node3D
## Simple shapes on the bones of a character that cloth bumps into: a capsule for each limb and the
## trunk, a sphere for the head. They move with the animation. Put one of these next to the
## Skeleton3D, point [member skeleton] at it and press Build (or call [method build]).
##
## The shapes sit on collision layer 20, which [ClothPatch3D] has in its mask. They are not on the
## layers of the character's own body, so they do not push the character or block bullets.
##
## It finds the bones by their usual names (Godot's humanoid names, Mixamo, Unity's names).

## Collision layer that the shapes are on (layer 20 in the editor).
const LAYER := 1 << 19

## Part name, bone name candidates (lower case, without separators), radius in metres for a 1.75 m
## character, and the bone whose position is the other end of the capsule ("" = a sphere).
const PARTS := [
	["hips", ["hips", "pelvis"], 0.15, "spine"],
	["spine", ["spine", "spine1"], 0.15, "chest"],
	["chest", ["chest", "spine2"], 0.16, "upperchest"],
	["upperchest", ["upperchest", "spine3"], 0.16, "neck"],
	["neck", ["neck"], 0.055, "head"],
	["head", ["head"], 0.11, ""],
	["left_upper_arm", ["leftupperarm", "leftarm", "upperarml", "lupperarm"], 0.055, "left_lower_arm"],
	["left_lower_arm", ["leftlowerarm", "leftforearm", "forearml", "lforearm"], 0.045, "left_hand"],
	["right_upper_arm", ["rightupperarm", "rightarm", "upperarmr", "rupperarm"], 0.055, "right_lower_arm"],
	["right_lower_arm", ["rightlowerarm", "rightforearm", "forearmr", "rforearm"], 0.045, "right_hand"],
	["left_upper_leg", ["leftupperleg", "leftupleg", "thighl", "lthigh"], 0.09, "left_lower_leg"],
	["left_lower_leg", ["leftlowerleg", "leftleg", "calfl", "lcalf"], 0.065, "left_foot"],
	["right_upper_leg", ["rightupperleg", "rightupleg", "thighr", "rthigh"], 0.09, "right_lower_leg"],
	["right_lower_leg", ["rightlowerleg", "rightleg", "calfr", "rcalf"], 0.065, "right_foot"],
	["left_hand", ["lefthand", "handl", "lhand"], 0.05, ""],
	["right_hand", ["righthand", "handr", "rhand"], 0.05, ""],
	["left_foot", ["leftfoot", "footl", "lfoot"], 0.06, ""],
	["right_foot", ["rightfoot", "footr", "rfoot"], 0.06, ""],
]

## The skeleton of the character.
@export var skeleton: NodePath
## Height of the character in metres. The radii of the shapes scale with it.
@export_range(0.3, 5.0, 0.05, "suffix:m") var character_height := 1.75
## Extra size for all radii. Above 1 keeps the cloth a little further from the body.
@export_range(0.5, 2.0, 0.05) var radius_scale := 1.0
## Build the shapes when the scene starts.
@export var build_on_ready := true
## Parts that get no shape (names from the table: "head", "left_hand", ...).
@export var skip_parts: PackedStringArray = PackedStringArray()

var _built: Array[Node] = []


func _ready() -> void:
	if build_on_ready and not Engine.is_editor_hint():
		build()


## Builds the shapes (again). Returns the number of parts made.
func build() -> int:
	clear()
	var skel := get_node_or_null(skeleton) as Skeleton3D
	if skel == null:
		push_warning("ClothColliders3D: the skeleton path does not point to a Skeleton3D.")
		return 0
	var bones := _find_bones(skel)
	var scale := character_height / 1.75 * radius_scale
	var count := 0
	for part in PARTS:
		var name: String = part[0]
		if skip_parts.has(name) or not bones.has(name):
			continue
		var radius: float = part[2] * scale
		if radius <= 0.0:
			continue
		var bone: int = bones[name]
		var end_name: String = part[3]
		var shape: Shape3D
		var offset := Transform3D.IDENTITY
		if end_name == "" or not bones.has(end_name):
			var sphere := SphereShape3D.new()
			sphere.radius = radius
			shape = sphere
		else:
			# Direction from this bone to the next one, in this bone's own space.
			var axis := _bone_to_bone(skel, bone, bones[end_name])
			var length := axis.length()
			if length < 0.01:
				continue
			var capsule := CapsuleShape3D.new()
			capsule.radius = radius
			capsule.height = maxf(length + radius * 2.0, radius * 2.0 + 0.001)
			shape = capsule
			var up := axis / length
			var basis := Basis(Quaternion(Vector3.UP, up))
			offset = Transform3D(basis, axis * 0.5)
		_attach(skel, bone, "ClothCollider_" + name, shape, offset)
		count += 1
	return count


## Removes the shapes that [method build] made.
func clear() -> void:
	for node in _built:
		if is_instance_valid(node):
			node.get_parent().remove_child(node)
			node.queue_free()
	_built.clear()


## The bodies made by [method build] (one per part).
func get_bodies() -> Array[Node]:
	return _built


func _attach(skel: Skeleton3D, bone: int, part_name: String, shape: Shape3D, offset: Transform3D) -> void:
	var attachment := BoneAttachment3D.new()
	attachment.name = part_name + "_Bone"
	skel.add_child(attachment)
	attachment.bone_idx = bone
	var body := AnimatableBody3D.new()
	body.name = part_name
	body.collision_layer = LAYER
	body.collision_mask = 0
	body.sync_to_physics = false
	var collision := CollisionShape3D.new()
	collision.shape = shape
	collision.transform = offset
	body.add_child(collision)
	attachment.add_child(body)
	_built.append(attachment)


## Vector from bone [param from] to bone [param to] in the rest pose, in the space of [param from].
static func _bone_to_bone(skel: Skeleton3D, from: int, to: int) -> Vector3:
	var from_pose := skel.get_bone_global_rest(from)
	var to_pose := skel.get_bone_global_rest(to)
	return from_pose.basis.inverse() * (to_pose.origin - from_pose.origin)


## Maps part names to bone indices by comparing names without case and separators.
static func _find_bones(skel: Skeleton3D) -> Dictionary:
	var by_name := {}
	for i in skel.get_bone_count():
		by_name[_simplify(skel.get_bone_name(i))] = i
	var found := {}
	for part in PARTS:
		for candidate: String in part[1]:
			if by_name.has(candidate):
				found[part[0]] = by_name[candidate]
				break
	return found


static func _simplify(bone_name: String) -> String:
	var simple := bone_name.to_lower()
	# Drop a prefix such as "mixamorig:" or "Armature|".
	for separator in [":", "|", "/"]:
		if simple.contains(separator):
			simple = simple.get_slice(separator, simple.get_slice_count(separator) - 1)
	return simple.replace("_", "").replace(" ", "").replace(".", "").replace("-", "")
