extends SceneTree
# Loads both imported rigs, plays Hero's "Wave" clip on Giant and compares the poses.
var fails := 0
func ok(c: bool, what: String) -> void:
	print(("PASS " if c else "FAIL ") + what)
	if not c: fails += 1
func find_type(n: Node, t: String) -> Node:
	if n.get_class() == t: return n
	for c in n.get_children():
		var r := find_type(c, t)
		if r: return r
	return null
func _init() -> void:
	var hero: Node = load("res://Hero.gltf").instantiate()
	var giant: Node = load("res://Giant.gltf").instantiate()
	var hs: Skeleton3D = find_type(hero, "Skeleton3D")
	var gs: Skeleton3D = find_type(giant, "Skeleton3D")
	ok(hs != null and gs != null, "both models have a Skeleton3D")
	ok(hs.find_bone("LeftUpperArm") >= 0 and hs.find_bone("A_LeftUpperArm") < 0, "Hero bones carry the humanoid names")
	ok(gs.find_bone("LeftUpperArm") >= 0 and gs.find_bone("B_Head") < 0, "Giant bones carry the humanoid names")
	ok(hs.name == gs.name, "same skeleton node name (%s)" % hs.name)
	var hp: AnimationPlayer = find_type(hero, "AnimationPlayer")
	ok(hp != null and hp.has_animation("Wave"), "Hero has the clip Wave")
	var anim: Animation = hp.get_animation("Wave")
	var paths := []
	for i in anim.get_track_count(): paths.append(str(anim.track_get_path(i)))
	print("tracks: ", paths)
	# Play Hero's clip on Giant.
	root.add_child(giant)
	var player := AnimationPlayer.new()
	giant.add_child(player)
	var lib := AnimationLibrary.new()
	lib.add_animation("Wave", anim)
	player.add_animation_library("", lib)
	player.root_node = player.get_path_to(giant)
	var arm := gs.find_bone("LeftUpperArm")
	var hips := gs.find_bone("Hips")
	var rest_hips := gs.get_bone_pose_position(hips)
	player.play("Wave")
	player.seek(0.5, true)
	player.advance(0)
	var q := gs.get_bone_pose_rotation(arm)
	var rest_q := gs.get_bone_rest(arm).basis.get_rotation_quaternion()
	var turned := rad_to_deg(q.angle_to(rest_q))
	print("giant arm turned by ", turned, " deg; hips ", gs.get_bone_pose_position(hips), " rest ", rest_hips)
	ok(abs(turned - 80.0) < 3.0, "the 80 degree arm raise arrives on the other rig")
	var dy := gs.get_bone_pose_position(hips).y - rest_hips.y
	print("hips rise on giant: ", dy)
	ok(dy > 0.2, "hips rise is scaled up for the taller rig (> 0.2, source was 0.2)")
	# The same through a Unity scene: both characters are model instances with the Wave controller attached.
	var scene: Node = load("res://Cast.unity").instantiate()
	root.add_child(scene)
	var g := scene.find_child("GiantInScene", true, false)
	ok(g != null, "the scene contains the model instance GiantInScene")
	if g:
		var gsk: Skeleton3D = find_type(g, "Skeleton3D")
		ok(gsk != null and gsk.find_bone("LeftUpperArm") >= 0, "the scene's Giant keeps its skeleton with humanoid bone names")
		var gp: AnimationPlayer = null
		for c in g.get_children():
			if c is AnimationPlayer and c.has_animation("Wave"): gp = c
		ok(gp != null, "Giant got an AnimationPlayer with the clip from Hero's model")
		ok(g.find_child("AnimationTree", false, false) != null, "Giant got an AnimationTree for the controller")
		if gp:
			gp.root_node = gp.get_path_to(g)
			gp.play("Wave")
			gp.seek(0.5, true)
			gp.advance(0)
			var a2 := gsk.find_bone("LeftUpperArm")
			var turned2 := rad_to_deg(gsk.get_bone_pose_rotation(a2).angle_to(gsk.get_bone_rest(a2).basis.get_rotation_quaternion()))
			print("scene giant arm turned by ", turned2)
			ok(abs(turned2 - 80.0) < 3.0, "the controller's clip (taken from the other model) moves the scene's Giant")
		print("giant at ", g.position)
		ok(abs(g.position.x - 1.5) < 0.01, "instance position override applied")
	print("DONE" if fails == 0 else "FAILED %d" % fails)
	quit(fails)
