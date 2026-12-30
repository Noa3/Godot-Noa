@tool
class_name SoftColliders3D
extends Node3D
## Makes [SoftCollider3D] shapes for the limbs of a character in one go: a capsule for every arm,
## leg and the trunk, a sphere for the head, the hands and the feet. They sit on bone attachments
## and follow the animation. Put one of these next to the Skeleton3D, point [member skeleton] at it
## and call [method build] (or let [member build_on_ready] do it).
##
## It finds the bones by their usual names (Godot's humanoid names, Mixamo, Unity's names). A soft
## region ignores the shapes of its own bones, so the trunk's capsule does not fight a belly region.

## Part name, bone name candidates (lower case, without separators), radius in metres for a 1.75 m
## character, and the part whose bone is the other end of the capsule ("" = a sphere).
const PARTS := [
	["hips", ["hips", "pelvis"], 0.15, "spine"],
	["spine", ["spine", "spine1"], 0.15, "chest"],
	["chest", ["chest", "spine2"], 0.16, "upperchest"],
	["upperchest", ["upperchest", "spine3"], 0.16, "neck"],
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
## Height of the character in metres. The radii scale with it.
@export_range(0.3, 5.0, 0.05, "suffix:m") var character_height := 1.75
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
		push_warning("SoftColliders3D: the skeleton path does not point to a Skeleton3D.")
		return 0
	var bones := _find_bones(skel)
	var scale := character_height / 1.75 * radius_scale
	var count := 0
	for part in PARTS:
		var part_name: String = part[0]
		if skip_parts.has(part_name) or not bones.has(part_name):
			continue
		var radius: float = part[2] * scale
		var bone: int = bones[part_name]
		var end_name: String = part[3]
		var collider := SoftCollider3D.new()
		collider.name = "SoftCollider_" + part_name
		collider.radius = radius
		collider.bone_name = skel.get_bone_name(bone)
		var offset := Transform3D.IDENTITY
		if end_name == "" or not bones.has(end_name):
			collider.shape = SoftCollider3D.Shape.SPHERE
		else:
			var axis := _bone_to_bone(skel, bone, bones[end_name])
			var length := axis.length()
			if length < 0.01:
				collider.free()
				continue
			collider.shape = SoftCollider3D.Shape.CAPSULE
			collider.height = maxf(length + radius * 2.0, radius * 2.0 + 0.001)
			offset = Transform3D(Basis(Quaternion(Vector3.UP, axis / length)), axis * 0.5)
		var attachment := BoneAttachment3D.new()
		attachment.name = part_name + "_Bone"
		skel.add_child(attachment)
		attachment.bone_idx = bone
		attachment.add_child(collider)
		collider.transform = offset
		_built.append(attachment)
		count += 1
	return count


## Removes the shapes that [method build] made.
func clear() -> void:
	for node in _built:
		if is_instance_valid(node):
			node.get_parent().remove_child(node)
			node.queue_free()
	_built.clear()


func get_colliders() -> Array[Node]:
	return _built


static func _bone_to_bone(skel: Skeleton3D, from: int, to: int) -> Vector3:
	var from_pose := skel.get_bone_global_rest(from)
	var to_pose := skel.get_bone_global_rest(to)
	return from_pose.basis.inverse() * (to_pose.origin - from_pose.origin)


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
	for separator in [":", "|", "/"]:
		if simple.contains(separator):
			simple = simple.get_slice(separator, simple.get_slice_count(separator) - 1)
	return simple.replace("_", "").replace(" ", "").replace(".", "").replace("-", "")
