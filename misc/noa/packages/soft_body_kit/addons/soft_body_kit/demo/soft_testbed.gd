class_name SoftTestbed
extends RefCounted
## Builds small test characters from code: a skinned tube with a few bones (a stand-in for a body)
## and a painted soft region. Used by the tests and the demo, so that nothing has to be imported.


## A tube along Y from 0 to [param height], with [param rings] rings and [param sides] sides, skinned to
## [param bone_count] bones that sit at equal heights (weights blend between neighbouring bones).
static func make_tube(radius: float, height: float, rings: int, sides: int, bone_count: int) -> ArrayMesh:
	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var uvs := PackedVector2Array()
	var bones := PackedInt32Array()
	var weights := PackedFloat32Array()
	var indices := PackedInt32Array()
	for r in rings + 1:
		var t := float(r) / rings
		var y := t * height
		# Bone blending: bone i at height i/(count-1).
		var f := t * (bone_count - 1)
		var b0 := mini(int(f), bone_count - 2)
		var w1 := f - b0
		for s in sides + 1:
			var a := TAU * float(s) / sides
			var n := Vector3(sin(a), 0.0, cos(a))
			vertices.append(Vector3(n.x * radius, y, n.z * radius))
			normals.append(n)
			uvs.append(Vector2(float(s) / sides * 4.0, t * 4.0))
			bones.append_array(PackedInt32Array([b0, b0 + 1, 0, 0]))
			weights.append_array(PackedFloat32Array([1.0 - w1, w1, 0.0, 0.0]))
	for r in rings:
		for s in sides:
			var i := r * (sides + 1) + s
			indices.append_array(PackedInt32Array([i, i + 1, i + sides + 1, i + 1, i + sides + 2, i + sides + 1]))
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_BONES] = bones
	arrays[Mesh.ARRAY_WEIGHTS] = weights
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh


## A skeleton with [param bone_count] bones in a line up the Y axis ("bone0" at the origin).
static func make_skeleton(bone_count: int, height: float) -> Skeleton3D:
	var skeleton := Skeleton3D.new()
	skeleton.name = "Skeleton"
	for i in bone_count:
		skeleton.add_bone("bone%d" % i)
		if i > 0:
			skeleton.set_bone_parent(i, i - 1)
		skeleton.set_bone_rest(i, Transform3D(Basis.IDENTITY, Vector3(0.0, 0.0 if i == 0 else height / (bone_count - 1), 0.0)))
	skeleton.reset_bone_poses()
	return skeleton


## Builds Skeleton3D > MeshInstance3D (skinned tube) and returns the skeleton. The mesh instance is
## the child named "Body".
static func make_character(radius := 0.2, height := 1.6, bone_count := 3, rings := 48, sides := 40) -> Skeleton3D:
	var skeleton := make_skeleton(bone_count, height)
	var body := MeshInstance3D.new()
	body.name = "Body"
	body.mesh = make_tube(radius, height, rings, sides, bone_count)
	skeleton.add_child(body)
	body.skeleton = NodePath("..")
	body.skin = skeleton.create_skin_from_rest_transforms()
	return skeleton


## Paints a ball on the mesh into a new mask and returns it.
static func paint_mask(mesh: Mesh, center: Vector3, radius: float, strength := 1.0) -> SoftRegionMask:
	var mask := SoftRegionMask.new()
	var counts := PackedInt32Array()
	var positions: Array = []
	for s in mesh.get_surface_count():
		var arrays := mesh.surface_get_arrays(s)
		var points: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		counts.append(points.size())
		positions.append(points)
	mask.reset_for(counts)
	mask.paint_ball(positions, center, radius, strength, SoftRegionMask.PaintMode.SET, 0.9)
	return mask
