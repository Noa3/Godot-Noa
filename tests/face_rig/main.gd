extends SceneTree

# FaceRig3D checks without a window: godot --headless --path tests/face_rig
# Builds a small made-up head (a plane with blend shapes named the way different tools name them) and a small skeleton,
# so no model is needed. Prints "RESULT: PASS" or the failed checks, exit code 1 on failure.

var failures := 0
var checks := 0

func check(cond: bool, what: String) -> void:
	checks += 1
	if not cond:
		failures += 1
		print("FAIL: ", what)

func near(a: float, b: float, eps := 0.01) -> bool:
	return absf(a - b) <= eps

func make_mesh(shape_names: PackedStringArray) -> ArrayMesh:
	var mesh := ArrayMesh.new()
	for n in shape_names:
		mesh.add_blend_shape(n)
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0)])
	arrays[Mesh.ARRAY_NORMAL] = PackedVector3Array([Vector3.BACK, Vector3.BACK, Vector3.BACK])
	var shapes := []
	for n in shape_names:
		shapes.append({
			Mesh.ARRAY_VERTEX: PackedVector3Array([Vector3(0, 0, 0.1), Vector3(1, 0, 0.1), Vector3(0, 1, 0.1)]),
			Mesh.ARRAY_NORMAL: PackedVector3Array([Vector3.BACK, Vector3.BACK, Vector3.BACK]),
		})
	var blend_arrays := []
	for s in shapes:
		var a := []
		a.resize(Mesh.ARRAY_MAX)
		a[Mesh.ARRAY_VERTEX] = s[Mesh.ARRAY_VERTEX]
		a[Mesh.ARRAY_NORMAL] = s[Mesh.ARRAY_NORMAL]
		blend_arrays.append(a)
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays, blend_arrays)
	return mesh

func blend(mi: MeshInstance3D, shape: String) -> float:
	return mi.get_blend_shape_value(mi.find_blend_shape_by_name(shape))

func frames(n: int) -> void:
	for i in n:
		await process_frame

func _initialize() -> void:
	_run.call_deferred()

func _run() -> void:
	test_names()
	await test_meshes()
	await test_bones()
	print("%d checks, %d failed" % [checks, failures])
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	quit(0 if failures == 0 else 1)

func test_names() -> void:
	# The 52 ARKit names find themselves and are unique.
	check(FaceRig3D.SHAPE_MAX == 52, "52 shapes")
	var seen := {}
	for i in FaceRig3D.SHAPE_MAX:
		var n := FaceRig3D.get_shape_name(i)
		check(FaceRig3D.match_shape_name(n) == i, "canonical name matches itself: " + n)
		check(FaceRig3D.match_shape_name(n.to_upper()) == i, "upper case matches: " + n)
		check(not seen.has(n), "name unique: " + n)
		seen[n] = true
	# Other tools' spellings.
	var cases := {
		"mouthSmile_L": "mouthSmileLeft", "mouthSmile_R": "mouthSmileRight", "MouthSmile.L": "mouthSmileLeft",
		"blendShape1.jawOpen": "jawOpen", "Head_Mesh.Eye_Blink_Right": "eyeBlinkRight",
		"EyeClosedLeft": "eyeBlinkLeft", "arkit_browInnerUp": "browInnerUp", "cheekPuffLeft": "cheekPuff",
		"eye_look_out_left": "eyeLookOutLeft", "Tongue_Out": "tongueOut", "mouth-funnel": "mouthFunnel",
		"eyeLookUpR": "eyeLookUpRight",
	}
	for k in cases:
		var s := FaceRig3D.match_shape_name(k)
		check(s >= 0 and FaceRig3D.get_shape_name(s) == cases[k], "%s -> %s (got %d)" % [k, cases[k], s])
	for k in ["Smile", "Basis", "Key 1", "E", "mouthSmile", "eyeBlink", "viseme_aa", ""]:
		check(FaceRig3D.match_shape_name(k) == -1, "not a face shape: '%s'" % k)
	# Visemes need the word viseme; a bare "E" or "I" is not one.
	check(FaceRig3D.match_viseme_name("viseme_PP") == FaceRig3D.VISEME_PP, "viseme_PP")
	check(FaceRig3D.match_viseme_name("Viseme_aa") == FaceRig3D.VISEME_AA, "Viseme_aa")
	check(FaceRig3D.match_viseme_name("viseme_ih") == FaceRig3D.VISEME_I, "viseme_ih")
	check(FaceRig3D.match_viseme_name("vrc.v_pp") == FaceRig3D.VISEME_PP, "vrc.v_pp")
	check(FaceRig3D.match_viseme_name("E") == -1, "bare E is no viseme")
	check(FaceRig3D.match_viseme_name("jawOpen") == -1, "jawOpen is no viseme")
	# Expressions.
	check(FaceExpression.get_preset_names().size() >= 8, "presets")
	var happy := FaceExpression.create_preset("happy")
	check(near(happy.get_weight("mouthSmile_L"), 0.75), "happy smiles (alias spelling)")
	var smirk := FaceExpression.create_preset("smirk")
	var mirrored := smirk.get_mirrored()
	check(near(mirrored.get_weight("mouthSmileLeft"), smirk.get_weight("mouthSmileRight")) and mirrored.get_weight("mouthSmileLeft") > 0.0, "mirrored swaps sides")
	var half := FaceExpression.create_preset("neutral").blend_with(happy, 0.5)
	check(near(half.get_weight("mouthSmileLeft"), 0.375), "blend_with halves")

func test_meshes() -> void:
	var root := Node3D.new()
	get_root().add_child(root)
	var head := MeshInstance3D.new()
	head.name = "Head"
	head.mesh = make_mesh(PackedStringArray([
		"mouthSmile_L", "mouthSmile_R", "jawOpen", "eyeBlinkLeft", "eyeBlinkRight",
		"eyeLookInLeft", "eyeLookOutLeft", "eyeLookUpLeft", "eyeLookDownLeft",
		"eyeLookInRight", "eyeLookOutRight", "eyeLookUpRight", "eyeLookDownRight",
		"viseme_aa", "custom_wink", "Unrelated"]))
	root.add_child(head)
	var teeth := MeshInstance3D.new()
	teeth.name = "Teeth"
	teeth.mesh = make_mesh(PackedStringArray(["jawOpen", "mouthFunnel"]))
	root.add_child(teeth)
	var rig := FaceRig3D.new()
	rig.name = "FaceRig"
	root.add_child(rig)
	await frames(2)

	var report := rig.get_report()
	check(report["meshes"].size() == 2, "both meshes found")
	check(rig.get_matched_shape_count() == 14, "14 channels matched (got %d)" % rig.get_matched_shape_count())
	check("Unrelated" in report["meshes"][0]["unmatched"] or "Unrelated" in report["meshes"][1]["unmatched"], "unmatched shape is reported")
	check("tongueOut" in report["missing_shapes"], "missing channel is reported")

	# Plain values and the properties an AnimationPlayer would use.
	rig.set("shapes/jawOpen", 0.5)
	await frames(2)
	check(near(blend(head, "jawOpen"), 0.5) and near(blend(teeth, "jawOpen"), 0.5), "shapes/jawOpen reaches every mesh")
	check(near(rig.get("shapes/jawOpen"), 0.5), "shape property reads back")
	rig.reset_shapes()
	await frames(2)
	check(near(blend(head, "jawOpen"), 0.0), "reset")

	# Expressions.
	rig.expression = &"happy"
	await frames(2)
	check(near(blend(head, "mouthSmile_L"), 0.75) and near(blend(head, "mouthSmile_R"), 0.75), "expression happy")
	rig.expression_weight = 0.5
	await frames(2)
	check(near(blend(head, "mouthSmile_L"), 0.375), "expression weight 0.5")
	rig.expression = &"neutral"
	rig.blend_to_expression(&"happy", 1.0, 0.0)
	await frames(2)
	check(near(blend(head, "mouthSmile_L"), 0.75), "blend_to_expression with no duration")
	rig.blend_to_expression(&"neutral", 1.0, 0.0)
	rig.blend_to_expression(&"happy", 1.0, 100.0)
	await frames(3)
	check(blend(head, "mouthSmile_L") < 0.05, "a long fade has barely started")
	rig.expression_weight = 1.0
	rig.expression = &"neutral"
	await frames(2)

	# Own expressions, with a shape that is not an ARKit channel.
	var wink := FaceExpression.new()
	wink.set_weight("eyeBlinkLeft", 1.0)
	wink.set_weight("custom_wink", 0.6)
	rig.expressions = {&"wink": wink}
	check("wink" in rig.get_expression_names(), "own expression listed")
	rig.expression = &"wink"
	await frames(2)
	check(near(blend(head, "eyeBlinkLeft"), 1.0), "own expression: ARKit shape")
	check(near(blend(head, "custom_wink"), 0.6), "own expression: custom shape by exact name")
	rig.expression = &"neutral"
	await frames(2)
	check(near(blend(head, "custom_wink"), 0.0), "custom shape back to 0")

	# Gaze through shapes. The model faces +Z, so its left is +X: yaw > 0 is to the left, "out" for the left eye.
	rig.gaze_degrees = Vector2(35, 0)
	await frames(30)
	check(near(blend(head, "eyeLookOutLeft"), 1.0) and near(blend(head, "eyeLookInRight"), 1.0), "looking left: out for the left eye, in for the right")
	check(near(blend(head, "eyeLookInLeft"), 0.0) and near(blend(head, "eyeLookOutRight"), 0.0), "looking left: the other two stay 0")
	rig.gaze_degrees = Vector2(0, 12.5)
	await frames(30)
	check(near(blend(head, "eyeLookUpLeft"), 0.5, 0.02), "looking up half way")
	rig.gaze_degrees = Vector2(0, -25)
	await frames(30)
	check(near(blend(head, "eyeLookDownLeft"), 1.0), "looking down")
	check(blend(head, "eyeBlinkLeft") > 0.1, "the lids follow the eyes down")
	rig.gaze_degrees = Vector2.ZERO
	await frames(30)
	var target := Node3D.new()
	root.add_child(target)
	target.position = Vector3(1, 1.6, 1) # 45 degrees to the left of the face
	rig.look_target = rig.get_path_to(target)
	await frames(30)
	check(near(blend(head, "eyeLookOutLeft"), 1.0), "look target to the left (clamped to the limit)")
	target.position = Vector3(-0.3, 1.6, 1) # a little to the right
	await frames(30)
	check(blend(head, "eyeLookInLeft") > 0.2 and blend(head, "eyeLookInLeft") < 0.6, "look target a little to the right")
	rig.look_target = NodePath()
	rig.gaze_degrees = Vector2.ZERO
	await frames(30)
	check(near(blend(head, "eyeLookInLeft"), 0.0), "gaze back to the front")

	# Blinking.
	rig.blink(0.3)
	var peak := 0.0
	var t := 0.0
	while t < 1.0:
		await process_frame
		t += 1.0 / 60.0 if Engine.max_fps == 0 else 1.0 / Engine.max_fps
		peak = maxf(peak, blend(head, "eyeBlinkLeft"))
	await frames(60)
	check(peak > 0.9, "a blink closes the eye (peak %.2f)" % peak)
	check(blend(head, "eyeBlinkLeft") < 0.05, "and opens it again")

	# Visemes: the head has its own viseme_aa, the teeth do not.
	rig.set_viseme_weight(FaceRig3D.VISEME_AA, 1.0)
	await frames(2)
	check(near(blend(head, "viseme_aa"), 1.0), "own viseme shape used")
	check(near(blend(head, "jawOpen"), 0.0), "no ARKit fallback on a mesh with its own visemes")
	check(near(blend(teeth, "jawOpen"), 0.7), "ARKit fallback on the mesh without them (got %.2f)" % blend(teeth, "jawOpen"))
	rig.set_viseme_weight(FaceRig3D.VISEME_O, 1.0)
	rig.set_viseme_weight(FaceRig3D.VISEME_AA, 0.0)
	await frames(2)
	check(near(blend(teeth, "mouthFunnel"), 0.7), "viseme O funnels the mouth")
	rig.clear_visemes()
	await frames(2)
	check(near(blend(teeth, "mouthFunnel"), 0.0) and near(blend(head, "viseme_aa"), 0.0), "visemes cleared")
	rig.set_vowel_weights({"A": 0.5})
	await frames(2)
	check(near(blend(head, "viseme_aa"), 0.5), "vowel weights: a -> viseme AA")
	check(near(rig.get_viseme_weight(FaceRig3D.VISEME_O), 0.0), "vowel weights: the others are 0")
	rig.set_vowel_weights({})
	await frames(2)
	check(near(blend(head, "viseme_aa"), 0.0), "vowel weights: empty clears them")

	# Smoothing.
	rig.smoothing = 0.5
	rig.set("shapes/jawOpen", 1.0)
	await frames(2)
	check(blend(head, "jawOpen") < 0.5, "smoothing delays the value")
	rig.smoothing = 0.0
	rig.reset_shapes()
	await frames(2)
	root.queue_free()
	await frames(2)

func test_bones() -> void:
	# A head with eyes and a jaw as bones and no gaze shapes. Rest poses are the identity so the axes are easy to read.
	var root := Node3D.new()
	get_root().add_child(root)
	var skeleton := Skeleton3D.new()
	skeleton.name = "Skeleton"
	root.add_child(skeleton)
	skeleton.add_bone("Head")
	skeleton.add_bone("mixamorig_LeftEye")
	skeleton.add_bone("RightEye")
	skeleton.add_bone("Jaw")
	skeleton.add_bone("LeftEyelid")
	skeleton.set_bone_parent(1, 0)
	skeleton.set_bone_parent(2, 0)
	skeleton.set_bone_parent(3, 0)
	skeleton.set_bone_parent(4, 0)
	for i in 5:
		skeleton.set_bone_rest(i, Transform3D(Basis(), Vector3(0, 1.6 + 0.01 * i, 0)))
	skeleton.reset_bone_poses()
	var mesh := MeshInstance3D.new()
	mesh.name = "Face"
	mesh.mesh = make_mesh(PackedStringArray(["mouthSmile_L", "browInnerUp"]))
	skeleton.add_child(mesh)
	var rig := FaceRig3D.new()
	root.add_child(rig)
	await frames(2)
	var report := rig.get_report()
	check(report["left_eye_bone"] == "mixamorig_LeftEye", "left eye bone found (got '%s')" % report["left_eye_bone"])
	check(report["right_eye_bone"] == "RightEye", "right eye bone found")
	check(report["jaw_bone"] == "Jaw", "jaw bone found")
	check(report["eyes_driven_by"] == "bones", "eyes by bones when no gaze shapes exist")

	rig.gaze_degrees = Vector2(30, 0)
	await frames(30)
	var q := skeleton.get_bone_pose_rotation(1)
	check(near(rad_to_deg(q.get_angle()), 30.0, 0.5), "left eye turned 30 degrees (got %.1f)" % rad_to_deg(q.get_angle()))
	check(q.get_axis().dot(Vector3.UP) > 0.99, "about the up axis, to the character's left")
	# The eye looks along +Z at rest; to the left (+X) it must now point toward +X.
	var forward := q * Vector3(0, 0, 1)
	check(forward.x > 0.4, "the eye now looks toward the character's left")
	check(skeleton.get_bone_pose_rotation(4).is_equal_approx(Quaternion()), "the eyelid bone is left alone")
	rig.gaze_degrees = Vector2(0, 20)
	await frames(30)
	forward = skeleton.get_bone_pose_rotation(2) * Vector3(0, 0, 1)
	check(forward.y > 0.25, "looking up lifts the eye direction")

	rig.gaze_degrees = Vector2.ZERO
	rig.set("shapes/jawOpen", 1.0)
	await frames(2)
	var jaw := skeleton.get_bone_pose_rotation(3)
	check(near(rad_to_deg(jaw.get_angle()), 20.0, 0.5), "jaw opened 20 degrees")
	check((jaw * Vector3(0, 0, 0.1)).y < -0.02, "the chin goes down")
	rig.jaw_open_degrees = 10.0
	await frames(2)
	check(near(rad_to_deg(skeleton.get_bone_pose_rotation(3).get_angle()), 10.0, 0.5), "jaw angle follows jaw_open_degrees")

	# Rotating the whole rig keeps the gaze relative to the character.
	rig.set("shapes/jawOpen", 0.0)
	rig.gaze_degrees = Vector2(20, 0)
	root.rotate_y(deg_to_rad(90))
	await frames(30)
	check(near(rad_to_deg(skeleton.get_bone_pose_rotation(1).get_angle()), 20.0, 0.5), "gaze angle does not depend on the character's yaw")
	root.queue_free()
	await frames(2)
