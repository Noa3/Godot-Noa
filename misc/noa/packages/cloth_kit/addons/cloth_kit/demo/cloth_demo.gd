extends Node3D
## Demo of the Cloth Kit: a flag on a pole, a character with a cape, a curtain in a doorway and a
## tablecloth that falls onto a table, all in the same wind.
##
## Keys: 1 to 4 quality (low to ultra), W wind on/off, Left / Right wind direction, Space the character
## walks or stands, R builds the cloth again.
## Command line (after --): --quality=2 --wind=6 --shot=out.png (saves an image after 5 s and quits).

const BONES := [
	# name, parent, rest position relative to the parent
	["Hips", -1, Vector3(0, 0.95, 0)],
	["Spine", 0, Vector3(0, 0.15, 0)],
	["Chest", 1, Vector3(0, 0.2, 0)],
	["UpperChest", 2, Vector3(0, 0.15, 0)],
	["Neck", 3, Vector3(0, 0.12, 0)],
	["Head", 4, Vector3(0, 0.1, 0)],
	["LeftUpperArm", 3, Vector3(0.2, 0.0, 0)],
	["LeftLowerArm", 6, Vector3(0, -0.28, 0)],
	["LeftHand", 7, Vector3(0, -0.26, 0)],
	["RightUpperArm", 3, Vector3(-0.2, 0.0, 0)],
	["RightLowerArm", 9, Vector3(0, -0.28, 0)],
	["RightHand", 10, Vector3(0, -0.26, 0)],
	["LeftUpperLeg", 0, Vector3(0.1, -0.05, 0)],
	["LeftLowerLeg", 12, Vector3(0, -0.42, 0)],
	["LeftFoot", 13, Vector3(0, -0.42, 0)],
	["RightUpperLeg", 0, Vector3(-0.1, -0.05, 0)],
	["RightLowerLeg", 15, Vector3(0, -0.42, 0)],
	["RightFoot", 16, Vector3(0, -0.42, 0)],
]

var walker: Node3D
var skeleton: Skeleton3D
var label: Label
var walking := true
var wind_on := true
var wind_bearing := 0.0
var wind_speed := 5.0
var clock := 0.0
var shot_path := ""
var cloths: Array[ClothPatch3D] = []
var _legs: Array[int] = []


func _ready() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--quality="):
			ClothSettings.set_quality(int(arg.get_slice("=", 1)) as ClothSettings.Quality)
		elif arg.begins_with("--wind="):
			wind_speed = float(arg.get_slice("=", 1))
		elif arg.begins_with("--shot="):
			shot_path = arg.get_slice("=", 1)
	_build_environment()
	_build_ground()
	_build_flag()
	_build_character()
	_build_curtain()
	_build_table()
	_build_hud()
	_apply_wind()


func _process(delta: float) -> void:
	clock += delta
	if walking and walker != null:
		walker.position.x = sin(clock * 0.6) * 2.5
		walker.rotation.y = PI * 0.5 if cos(clock * 0.6) > 0.0 else -PI * 0.5
		_pose_legs()
	var manager := ClothManager.instance
	label.text = "Cloth Kit demo\nquality %s   wind %s   %d m/s from %d deg   cloths awake %s\n1 to 4 quality   W wind   Left/Right turn wind   Space walk   R rebuild" % [
		ClothSettings.Quality.keys()[ClothSettings.get_quality()], "on" if wind_on else "off", int(wind_speed), int(wind_bearing),
		str(manager.get_active_count()) if manager != null else "0"]
	if shot_path != "" and clock > 5.0:
		get_viewport().get_texture().get_image().save_png(shot_path)
		get_tree().quit()


func _unhandled_key_input(event: InputEvent) -> void:
	if not (event is InputEventKey and event.pressed):
		return
	match event.keycode:
		KEY_1: ClothSettings.set_quality(ClothSettings.Quality.LOW)
		KEY_2: ClothSettings.set_quality(ClothSettings.Quality.MEDIUM)
		KEY_3: ClothSettings.set_quality(ClothSettings.Quality.HIGH)
		KEY_4: ClothSettings.set_quality(ClothSettings.Quality.ULTRA)
		KEY_W:
			wind_on = not wind_on
			_apply_wind()
		KEY_LEFT:
			wind_bearing -= 30.0
			_apply_wind()
		KEY_RIGHT:
			wind_bearing += 30.0
			_apply_wind()
		KEY_SPACE: walking = not walking
		KEY_R:
			for cloth in cloths:
				cloth.rebuild()


func _apply_wind() -> void:
	# Bearing 0: the wind blows towards -Z (north), 90: towards +X.
	var direction := Vector3(sin(deg_to_rad(wind_bearing)), 0.0, -cos(deg_to_rad(wind_bearing)))
	ClothSettings.manual_wind = direction * wind_speed if wind_on else Vector3.ZERO


func _build_environment() -> void:
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, -30, 0)
	sun.shadow_enabled = true
	add_child(sun)
	var environment := Environment.new()
	environment.background_mode = Environment.BG_COLOR
	environment.background_color = Color(0.55, 0.7, 0.9)
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	environment.ambient_light_color = Color(0.6, 0.65, 0.75)
	var world := WorldEnvironment.new()
	world.environment = environment
	add_child(world)
	var camera := Camera3D.new()
	camera.position = Vector3(0, 2.2, 9.0)
	camera.look_at_from_position(camera.position, Vector3(0, 1.5, 0))
	add_child(camera)


func _build_ground() -> void:
	var ground := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(60, 1, 60)
	shape.shape = box
	shape.position.y = -0.5
	ground.add_child(shape)
	var mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(60, 60)
	mesh.mesh = plane
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.45, 0.55, 0.38)
	mesh.material_override = material
	ground.add_child(mesh)
	add_child(ground)


func _box(size: Vector3, position: Vector3, color: Color) -> MeshInstance3D:
	var mesh := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = size
	mesh.mesh = box
	var material := StandardMaterial3D.new()
	material.albedo_color = color
	mesh.material_override = material
	mesh.position = position
	return mesh


func _build_flag() -> void:
	var pole := Node3D.new()
	pole.position = Vector3(-6.0, 0, 0)
	pole.add_child(_box(Vector3(0.08, 4.0, 0.08), Vector3(0, 2.0, 0), Color(0.8, 0.8, 0.8)))
	add_child(pole)
	var flag := ClothPatch3D.new()
	flag.shape = ClothPatch3D.Shape.FLAG
	flag.size = Vector2(1.8, 1.1)
	flag.pin_edge = ClothPatch3D.Edge.LEFT
	flag.fabric = ClothPatch3D.Fabric.SILK
	flag.color = Color(0.85, 0.12, 0.1)
	flag.position = Vector3(0.04, 3.4, 0)
	flag.always_active = true
	pole.add_child(flag)
	cloths.append(flag)


func _build_character() -> void:
	walker = Node3D.new()
	add_child(walker)
	skeleton = Skeleton3D.new()
	skeleton.name = "Skeleton3D"
	walker.add_child(skeleton)
	for i in BONES.size():
		skeleton.add_bone(BONES[i][0])
		skeleton.set_bone_parent(i, BONES[i][1])
		skeleton.set_bone_rest(i, Transform3D(Basis(), BONES[i][2]))
	skeleton.reset_bone_poses()
	for name in ["LeftUpperLeg", "RightUpperLeg"]:
		_legs.append(skeleton.find_bone(name))
	# Simple body: one capsule per bone that has a child.
	var colliders := ClothColliders3D.new()
	colliders.skeleton = NodePath("../Skeleton3D")
	colliders.build_on_ready = false
	walker.add_child(colliders)
	colliders.build()
	for attachment in colliders.get_bodies():
		var body := attachment.get_child(0)
		var collision := body.get_child(0) as CollisionShape3D
		var visual := MeshInstance3D.new()
		if collision.shape is CapsuleShape3D:
			var capsule := CapsuleMesh.new()
			capsule.radius = collision.shape.radius
			capsule.height = collision.shape.height
			visual.mesh = capsule
		else:
			var sphere := SphereMesh.new()
			sphere.radius = collision.shape.radius
			sphere.height = collision.shape.radius * 2.0
			visual.mesh = sphere
		var material := StandardMaterial3D.new()
		material.albedo_color = Color(0.85, 0.7, 0.55)
		visual.material_override = material
		visual.transform = collision.transform
		body.add_child(visual)
	# The cape hangs from a BoneAttachment3D on the upper chest.
	var shoulders := BoneAttachment3D.new()
	shoulders.name = "Shoulders"
	skeleton.add_child(shoulders)
	shoulders.bone_idx = skeleton.find_bone("UpperChest")
	var cape := ClothPatch3D.new()
	cape.shape = ClothPatch3D.Shape.CAPE
	cape.size = Vector2(0.6, 1.2)
	cape.curve_degrees = 130.0
	cape.bottom_width = 1.5
	cape.pin_edge = ClothPatch3D.Edge.TOP
	cape.fabric = ClothPatch3D.Fabric.COTTON
	cape.color = Color(0.15, 0.2, 0.6)
	cape.position = Vector3(0, 0.1, 0.1)
	cape.priority = 10
	cape.always_active = true
	cape.collision_mask |= ClothColliders3D.LAYER
	shoulders.add_child(cape)
	cape.pin_target = cape.get_path_to(shoulders)
	cloths.append(cape)


func _pose_legs() -> void:
	var swing := sin(clock * 5.0) * 0.5
	skeleton.set_bone_pose_rotation(_legs[0], Quaternion(Vector3.RIGHT, swing))
	skeleton.set_bone_pose_rotation(_legs[1], Quaternion(Vector3.RIGHT, -swing))


func _build_curtain() -> void:
	var frame := Node3D.new()
	frame.position = Vector3(6.0, 0, 0)
	frame.add_child(_box(Vector3(2.4, 0.1, 0.1), Vector3(0, 2.6, 0), Color(0.35, 0.25, 0.15)))
	frame.add_child(_box(Vector3(0.1, 2.6, 0.1), Vector3(-1.2, 1.3, 0), Color(0.35, 0.25, 0.15)))
	frame.add_child(_box(Vector3(0.1, 2.6, 0.1), Vector3(1.2, 1.3, 0), Color(0.35, 0.25, 0.15)))
	add_child(frame)
	var curtain := ClothPatch3D.new()
	curtain.shape = ClothPatch3D.Shape.CURTAIN
	curtain.size = Vector2(2.3, 2.4)
	curtain.fabric = ClothPatch3D.Fabric.COTTON
	curtain.color = Color(0.8, 0.65, 0.2)
	curtain.wind_scale = 0.6
	curtain.position = Vector3(0, 2.55, 0)
	frame.add_child(curtain)
	cloths.append(curtain)


func _build_table() -> void:
	var table := StaticBody3D.new()
	table.position = Vector3(0, 0, 3.0)
	var top := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(1.2, 0.08, 0.8)
	top.shape = box
	top.position.y = 0.8
	table.add_child(top)
	table.add_child(_box(Vector3(1.2, 0.08, 0.8), Vector3(0, 0.8, 0), Color(0.5, 0.35, 0.2)))
	table.add_child(_box(Vector3(0.1, 0.8, 0.1), Vector3(-0.5, 0.4, -0.3), Color(0.4, 0.28, 0.16)))
	table.add_child(_box(Vector3(0.1, 0.8, 0.1), Vector3(0.5, 0.4, -0.3), Color(0.4, 0.28, 0.16)))
	table.add_child(_box(Vector3(0.1, 0.8, 0.1), Vector3(-0.5, 0.4, 0.3), Color(0.4, 0.28, 0.16)))
	table.add_child(_box(Vector3(0.1, 0.8, 0.1), Vector3(0.5, 0.4, 0.3), Color(0.4, 0.28, 0.16)))
	add_child(table)
	var cloth := ClothPatch3D.new()
	cloth.shape = ClothPatch3D.Shape.SHEET
	cloth.size = Vector2(1.8, 1.4)
	cloth.pin_edge = ClothPatch3D.Edge.NONE
	cloth.fabric = ClothPatch3D.Fabric.SILK
	cloth.color = Color(0.95, 0.95, 0.9)
	cloth.wind_scale = 0.0
	cloth.position = Vector3(0, 1.4, 3.0)
	add_child(cloth)
	cloths.append(cloth)


func _build_hud() -> void:
	var layer := CanvasLayer.new()
	label = Label.new()
	label.position = Vector2(12, 8)
	layer.add_child(label)
	add_child(layer)
