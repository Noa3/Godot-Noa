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


# --- A neutral mannequin ------------------------------------------------------------------------

const REGION_SKIN := 0
const REGION_SHIRT := 1
const REGION_TROUSERS := 2
const REGION_SHOES := 3

## Bones of the mannequin: name, parent index, position in the T-pose (world space, metres).
const MANNEQUIN_BONES := [
	["Hips", -1, Vector3(0, 0.95, 0)],
	["Spine", 0, Vector3(0, 1.07, 0)],
	["Chest", 1, Vector3(0, 1.27, 0)],
	["Neck", 2, Vector3(0, 1.47, 0)],
	["Head", 3, Vector3(0, 1.55, 0)],
	["LeftUpperArm", 2, Vector3(0.2, 1.42, 0)],
	["LeftLowerArm", 5, Vector3(0.47, 1.42, 0)],
	["LeftHand", 6, Vector3(0.72, 1.42, 0)],
	["RightUpperArm", 2, Vector3(-0.2, 1.42, 0)],
	["RightLowerArm", 8, Vector3(-0.47, 1.42, 0)],
	["RightHand", 9, Vector3(-0.72, 1.42, 0)],
	["LeftUpperLeg", 0, Vector3(0.09, 0.92, 0)],
	["LeftLowerLeg", 11, Vector3(0.09, 0.5, 0)],
	["LeftFoot", 12, Vector3(0.09, 0.08, 0)],
	["RightUpperLeg", 0, Vector3(-0.09, 0.92, 0)],
	["RightLowerLeg", 14, Vector3(-0.09, 0.5, 0)],
	["RightFoot", 15, Vector3(-0.09, 0.08, 0)],
]


## A plain adult mannequin in a T-pose: a shirt, trousers and shoes, no face and no details. Simple
## shapes with a humanoid skeleton, so that soft regions have something body-like to sit on.
## Returns Skeleton3D > MeshInstance3D "Body" (about 1.65 m tall, feet at y = 0).
static func make_mannequin() -> Skeleton3D:
	var skeleton := Skeleton3D.new()
	skeleton.name = "Skeleton"
	for i in MANNEQUIN_BONES.size():
		var entry: Array = MANNEQUIN_BONES[i]
		skeleton.add_bone(entry[0])
		var parent: int = entry[1]
		if parent >= 0:
			skeleton.set_bone_parent(i, parent)
		var global_pos: Vector3 = entry[2]
		var local_pos := global_pos if parent < 0 else global_pos - (MANNEQUIN_BONES[parent][2] as Vector3)
		skeleton.set_bone_rest(i, Transform3D(Basis.IDENTITY, local_pos))
	skeleton.reset_bone_poses()
	var body := MeshInstance3D.new()
	body.name = "Body"
	body.mesh = _mannequin_mesh()
	skeleton.add_child(body)
	body.skeleton = NodePath("..")
	body.skin = skeleton.create_skin_from_rest_transforms()
	var material := StandardMaterial3D.new()
	var palette := Image.create(4, 1, false, Image.FORMAT_RGB8)
	palette.set_pixel(REGION_SKIN, 0, Color(0.86, 0.69, 0.59))
	palette.set_pixel(REGION_SHIRT, 0, Color(0.36, 0.5, 0.68))
	palette.set_pixel(REGION_TROUSERS, 0, Color(0.24, 0.26, 0.32))
	palette.set_pixel(REGION_SHOES, 0, Color(0.14, 0.14, 0.15))
	material.albedo_texture = ImageTexture.create_from_image(palette)
	material.roughness = 0.6
	body.material_override = material
	return skeleton


static func _bone_index(bone_name: String) -> int:
	for i in MANNEQUIN_BONES.size():
		if MANNEQUIN_BONES[i][0] == bone_name:
			return i
	return 0


## Weights for two bones with a blend from 0 (all [param a]) to 1 (all [param b]).
static func _blend(a: String, b: String, t: float) -> Array:
	t = clampf(t, 0.0, 1.0)
	return [[_bone_index(a), _bone_index(b), 0, 0], [1.0 - t, t, 0.0, 0.0]]


class MeshBuilder:
	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var uvs := PackedVector2Array()
	var bones := PackedInt32Array()
	var weights := PackedFloat32Array()
	var indices := PackedInt32Array()
	var seams: Array[Vector2i] = []

	## Adds a tube made of rings. Every ring is [center, axis_u, axis_v (both already scaled by the
	## radius), region, bone_weights]. The first and last ring should be pinched to close the ends.
	func add_tube(rings: Array, sides: int) -> void:
		var first := vertices.size()
		for ring: Array in rings:
			var c: Vector3 = ring[0]
			var u: Vector3 = ring[1]
			var v: Vector3 = ring[2]
			var bw: Array = ring[4]
			for s in sides + 1:
				var a := TAU * float(s) / sides
				vertices.append(c + u * cos(a) + v * sin(a))
				normals.append(Vector3.ZERO)
				uvs.append(Vector2((float(ring[3]) + 0.5) / 4.0, 0.5))
				bones.append_array(PackedInt32Array(bw[0]))
				weights.append_array(PackedFloat32Array(bw[1]))
		for r in rings.size():
			seams.append(Vector2i(first + r * (sides + 1), first + r * (sides + 1) + sides))
		var tris := PackedInt32Array()
		for r in rings.size() - 1:
			for s in sides:
				var i := first + r * (sides + 1) + s
				tris.append_array(PackedInt32Array([i, i + 1, i + sides + 1, i + 1, i + sides + 2, i + sides + 1]))
		# Orient the triangles clockwise seen from outside, which is what Godot draws.
		var mid := rings[rings.size() / 2] as Array
		var probe_i := first + (rings.size() / 2) * (sides + 1)
		var outward := (vertices[probe_i] - (mid[0] as Vector3)).normalized()
		for r in rings.size() - 1:
			if r == rings.size() / 2:
				var k := probe_i + 0
				var tri := [k, k + 1, k + sides + 1]
				var n := (vertices[tri[1]] - vertices[tri[0]]).cross(vertices[tri[2]] - vertices[tri[0]])
				if n.dot(outward) > 0.0:
					for t in range(0, tris.size(), 3):
						var tmp := tris[t + 1]
						tris[t + 1] = tris[t + 2]
						tris[t + 2] = tmp
				break
		indices.append_array(tris)

	func finish() -> ArrayMesh:
		for t in range(0, indices.size(), 3):
			var a := vertices[indices[t]]
			var n := (vertices[indices[t + 1]] - a).cross(vertices[indices[t + 2]] - a)
			for j in 3:
				normals[indices[t + j]] += n
		for seam in seams:
			var joined := normals[seam.x] + normals[seam.y]
			normals[seam.x] = joined
			normals[seam.y] = joined
		for i in normals.size():
			normals[i] = -normals[i].normalized() if normals[i].length_squared() > 1e-18 else Vector3.UP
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


static func _mannequin_mesh() -> ArrayMesh:
	var builder := MeshBuilder.new()
	var sides := 28
	# Trunk: y, half width, half depth, centre offset in z, region.
	var trunk := [
		[0.84, 0.001, 0.001, 0.0, REGION_TROUSERS],
		[0.85, 0.12, 0.08, 0.0, REGION_TROUSERS],
		[0.90, 0.165, 0.105, 0.0, REGION_TROUSERS],
		[0.97, 0.175, 0.118, 0.0, REGION_TROUSERS],
		[0.99, 0.175, 0.12, 0.0, REGION_SHIRT],
		[1.03, 0.158, 0.118, 0.012, REGION_SHIRT],
		[1.06, 0.15, 0.122, 0.016, REGION_SHIRT],
		[1.12, 0.148, 0.125, 0.018, REGION_SHIRT],
		[1.18, 0.15, 0.115, 0.01, REGION_SHIRT],
		[1.26, 0.16, 0.11, 0.0, REGION_SHIRT],
		[1.34, 0.18, 0.115, 0.0, REGION_SHIRT],
		[1.41, 0.2, 0.105, 0.0, REGION_SHIRT],
		[1.45, 0.14, 0.085, 0.0, REGION_SHIRT],
		[1.475, 0.065, 0.06, 0.0, REGION_SKIN],
		[1.55, 0.055, 0.055, 0.0, REGION_SKIN],
		[1.56, 0.001, 0.001, 0.0, REGION_SKIN],
	]
	var rings := []
	for entry: Array in trunk:
		var y: float = entry[0]
		var w := _trunk_weights(y)
		rings.append([Vector3(0, y, entry[3]), Vector3(entry[1], 0, 0), Vector3(0, 0, entry[2]), entry[4], w])
	builder.add_tube(rings, sides)
	# Head: a plain egg.
	rings = []
	var head_c := Vector3(0, 1.65, 0.005)
	for i in 13:
		var a := PI * float(i) / 12.0
		var y := cos(a)
		var r := maxf(sin(a), 0.001)
		rings.append([head_c + Vector3(0, y * 0.115, 0), Vector3(r * 0.088, 0, 0), Vector3(0, 0, r * 0.1), REGION_SKIN, _blend("Head", "Head", 0.0)])
	builder.add_tube(rings, 24)
	# Arms along x, both sides.
	for side in [1.0, -1.0]:
		var prefix := "Left" if side > 0.0 else "Right"
		var arm := [
			[0.17, 0.001, REGION_SHIRT],
			[0.18, 0.062, REGION_SHIRT],
			[0.3, 0.056, REGION_SHIRT],
			[0.42, 0.05, REGION_SHIRT],
			[0.47, 0.046, REGION_SKIN],
			[0.58, 0.039, REGION_SKIN],
			[0.68, 0.033, REGION_SKIN],
			[0.72, 0.044, REGION_SKIN],
			[0.79, 0.04, REGION_SKIN],
			[0.82, 0.001, REGION_SKIN],
		]
		rings = []
		for entry: Array in arm:
			var x: float = entry[0]
			var rad: float = entry[1]
			var weights: Array
			if x < 0.4:
				weights = _blend(prefix + "UpperArm", prefix + "UpperArm", 0.0)
			elif x < 0.54:
				weights = _blend(prefix + "UpperArm", prefix + "LowerArm", (x - 0.4) / 0.14)
			elif x < 0.68:
				weights = _blend(prefix + "LowerArm", prefix + "LowerArm", 0.0)
			else:
				weights = _blend(prefix + "LowerArm", prefix + "Hand", (x - 0.68) / 0.06)
			rings.append([Vector3(side * x, 1.42, 0), Vector3(0, rad, 0), Vector3(0, 0, rad), entry[2], weights])
		builder.add_tube(rings, 20)
		# Leg along y.
		var leg := [
			[0.96, 0.001, REGION_TROUSERS],
			[0.94, 0.088, REGION_TROUSERS],
			[0.75, 0.085, REGION_TROUSERS],
			[0.55, 0.068, REGION_TROUSERS],
			[0.45, 0.062, REGION_TROUSERS],
			[0.25, 0.056, REGION_TROUSERS],
			[0.12, 0.05, REGION_TROUSERS],
			[0.1, 0.052, REGION_SHOES],
			[0.05, 0.056, REGION_SHOES],
			[0.01, 0.045, REGION_SHOES],
			[0.0, 0.001, REGION_SHOES],
		]
		rings = []
		for entry: Array in leg:
			var y: float = entry[0]
			var rad: float = entry[1]
			var weights: Array
			if y > 0.58:
				weights = _blend(prefix + "UpperLeg", prefix + "UpperLeg", 0.0)
			elif y > 0.42:
				weights = _blend(prefix + "LowerLeg", prefix + "UpperLeg", (y - 0.42) / 0.16)
			elif y > 0.14:
				weights = _blend(prefix + "LowerLeg", prefix + "LowerLeg", 0.0)
			else:
				weights = _blend(prefix + "Foot", prefix + "LowerLeg", y / 0.14)
			rings.append([Vector3(side * 0.09, y, 0.0), Vector3(rad, 0, 0), Vector3(0, 0, rad * (1.5 if y < 0.1 else 1.0)), entry[2], weights])
		builder.add_tube(rings, 20)
	return builder.finish()


static func _trunk_weights(y: float) -> Array:
	if y < 0.97:
		return _blend("Hips", "Hips", 0.0)
	if y < 1.07:
		return _blend("Hips", "Spine", (y - 0.97) / 0.1)
	if y < 1.27:
		return _blend("Spine", "Chest", (y - 1.07) / 0.2)
	if y < 1.47:
		return _blend("Chest", "Neck", (y - 1.27) / 0.2)
	if y < 1.55:
		return _blend("Neck", "Head", (y - 1.47) / 0.08)
	return _blend("Head", "Head", 0.0)


## Paints several balls ([center, radius] pairs) into one new mask.
static func paint_mask_balls(mesh: Mesh, balls: Array, strength := 1.0) -> SoftRegionMask:
	var mask := SoftRegionMask.new()
	var counts := PackedInt32Array()
	var positions: Array = []
	for s in mesh.get_surface_count():
		var points: PackedVector3Array = mesh.surface_get_arrays(s)[Mesh.ARRAY_VERTEX]
		counts.append(points.size())
		positions.append(points)
	mask.reset_for(counts)
	for ball: Array in balls:
		mask.paint_ball(positions, ball[0], ball[1], strength, SoftRegionMask.PaintMode.SET, 0.9)
	return mask
