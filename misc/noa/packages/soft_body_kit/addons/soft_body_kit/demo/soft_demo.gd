extends Node3D
## Demo of the Soft Body Kit, built entirely in code.
##
## Left: a plain test figure (a skinned tube standing in for a body; the kit does not ship a character)
## with two soft regions painted on it, a jiggling bone, a hand that pokes the region and a floor.
## Right: free soft objects (jelly, cushion, tyre, ball) that fall on the floor.
##
## Keys: 1 to 4 = quality (Low to Ultra)   P = poke the region with the hand   R = drop the objects
## again   C = show the collider shapes   Space = let the figure sway   Left mouse + drag = turn the view.

var skeleton: Skeleton3D
var rig: SoftBodyRig3D
var belly: SoftRegion3D
var side: SoftRegion3D
var hand: SoftCollider3D
var hand_holder: Node3D
var objects: Array[SoftObject3D] = []
var camera: Camera3D
var info: Label
var yaw := -0.5
var pitch := -0.15
var distance := 5.5
var sway := true
var poke_time := -1.0
var time := 0.0


func _ready() -> void:
	SoftSettings.register_project_settings()
	_build_world()
	_build_figure()
	_build_objects()
	_build_ui()


func _build_world() -> void:
	var environment := Environment.new()
	environment.background_mode = Environment.BG_COLOR
	environment.background_color = Color(0.16, 0.18, 0.22)
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	environment.ambient_light_color = Color(0.55, 0.57, 0.62)
	var world_environment := WorldEnvironment.new()
	world_environment.environment = environment
	add_child(world_environment)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-45, 35, 0)
	sun.shadow_enabled = true
	add_child(sun)
	var floor_body := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(30, 1, 30)
	shape.shape = box
	floor_body.add_child(shape)
	floor_body.position = Vector3(0, -0.5, 0)
	var floor_mesh := MeshInstance3D.new()
	var plane := BoxMesh.new()
	plane.size = Vector3(30, 1, 30)
	floor_mesh.mesh = plane
	var floor_material := StandardMaterial3D.new()
	floor_material.albedo_color = Color(0.3, 0.32, 0.35)
	floor_mesh.material_override = floor_material
	floor_body.add_child(floor_mesh)
	add_child(floor_body)
	camera = Camera3D.new()
	camera.fov = 45
	add_child(camera)
	_update_camera()


func _build_figure() -> void:
	skeleton = SoftTestbed.make_character(0.2, 1.6, 4, 48, 40)
	skeleton.position = Vector3(-1.6, 0, 0)
	add_child(skeleton)
	var body := skeleton.get_node("Body") as MeshInstance3D
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.82, 0.66, 0.58)
	material.roughness = 0.55
	var checker := Image.create(64, 64, false, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			checker.set_pixel(x, y, Color(1, 1, 1) if ((x / 8) + (y / 8)) % 2 == 0 else Color(0.78, 0.7, 0.68))
	material.albedo_texture = ImageTexture.create_from_image(checker)
	body.material_override = material
	rig = SoftBodyRig3D.new()
	rig.name = "SoftBodyRig"
	rig.mesh_instance = NodePath("../Skeleton/Body")
	belly = SoftRegion3D.new()
	belly.name = "Belly"
	belly.tissue = SoftTissue.Kind.FAT_SOFT
	belly.mask = SoftTestbed.paint_mask(body.mesh, Vector3(0, 0.75, 0.2), 0.17)
	rig.add_child(belly)
	side = SoftRegion3D.new()
	side.name = "Side"
	side.tissue = SoftTissue.Kind.FAT_FIRM
	side.mask = SoftTestbed.paint_mask(body.mesh, Vector3(0.2, 1.05, 0.0), 0.12)
	rig.add_child(side)
	add_child(rig)
	# A hand that comes from the front and pushes into the belly.
	hand_holder = Node3D.new()
	hand_holder.position = skeleton.position + Vector3(0, 0.75, 0.9)
	add_child(hand_holder)
	hand = SoftCollider3D.new()
	hand.radius = 0.06
	hand.show_debug = true
	hand_holder.add_child(hand)


func _build_objects() -> void:
	var specs := [
		[SoftObject3D.Shape.SPHERE, SoftObject3D.Substance.JELLY, Vector3(0.45, 0.45, 0.45), Color(0.3, 0.85, 0.45)],
		[SoftObject3D.Shape.BOX, SoftObject3D.Substance.CUSHION, Vector3(0.6, 0.14, 0.6), Color(0.85, 0.35, 0.4)],
		[SoftObject3D.Shape.TORUS, SoftObject3D.Substance.TYRE, Vector3(0.7, 0.2, 0.7), Color(0.28, 0.28, 0.32)],
		[SoftObject3D.Shape.SPHERE, SoftObject3D.Substance.BALL, Vector3(0.32, 0.32, 0.32), Color(0.95, 0.75, 0.2)],
	]
	var i := 0
	for spec in specs:
		var object := SoftObject3D.new()
		object.shape = spec[0]
		object.substance = spec[1]
		object.size = spec[2]
		object.color = spec[3]
		object.position = Vector3(1.0 + i * 0.9, 1.2 + i * 0.3, -0.3 + (i % 2) * 0.6)
		add_child(object)
		objects.append(object)
		i += 1


func _build_ui() -> void:
	var layer := CanvasLayer.new()
	add_child(layer)
	info = Label.new()
	info.position = Vector2(16, 12)
	info.add_theme_color_override("font_color", Color(0.9, 0.92, 0.96))
	layer.add_child(info)


func _process(delta: float) -> void:
	time += delta
	if sway and skeleton != null:
		skeleton.set_bone_pose_rotation(1, Quaternion(Vector3(0, 0, 1), sin(time * 1.8) * 0.05) * Quaternion(Vector3(1, 0, 0), sin(time * 1.1) * 0.04))
		skeleton.set_bone_pose_position(0, Vector3(0, absf(sin(time * 2.4)) * 0.025, 0))
	# The hand: waits, comes in, pushes, goes back.
	if poke_time >= 0.0:
		poke_time += delta
		var t := poke_time / 2.4
		var reach := 0.0
		if t < 1.0:
			reach = smoothstep(0.0, 0.35, t) * (1.0 - smoothstep(0.65, 1.0, t))
		else:
			poke_time = -1.0
		hand_holder.position.z = lerpf(0.9, 0.2, reach)
	var quality: String = SoftSettings.Quality.keys()[SoftSettings.get_quality()]
	info.text = "Soft Body Kit demo   quality: %s   regions: %d   simulation: %d us/frame\n1-4 quality   P poke   R drop objects   C colliders   Space sway (%s)   mouse drag = turn" % [
			quality, rig.get_active_region_count(), rig.get_simulation_usec(), "on" if sway else "off"]


func _unhandled_input(event: InputEvent) -> void:
	var motion := event as InputEventMouseMotion
	if motion != null and Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT):
		yaw -= motion.relative.x * 0.006
		pitch = clampf(pitch - motion.relative.y * 0.004, -1.2, 0.3)
		_update_camera()
	var wheel := event as InputEventMouseButton
	if wheel != null and wheel.pressed:
		if wheel.button_index == MOUSE_BUTTON_WHEEL_UP:
			distance = maxf(2.0, distance - 0.4)
		elif wheel.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			distance = minf(14.0, distance + 0.4)
		_update_camera()
	var key := event as InputEventKey
	if key == null or not key.pressed or key.echo:
		return
	match key.keycode:
		KEY_1, KEY_2, KEY_3, KEY_4:
			SoftSettings.set_quality((key.keycode - KEY_1) as SoftSettings.Quality)
		KEY_P:
			poke_time = 0.0
		KEY_SPACE:
			sway = not sway
			if not sway:
				skeleton.reset_bone_poses()
		KEY_C:
			hand.show_debug = not hand.show_debug
		KEY_R:
			for i in objects.size():
				objects[i].queue_free()
			objects.clear()
			_build_objects()


func _update_camera() -> void:
	var target := Vector3(-0.2, 0.9, 0.0)
	camera.position = target + Vector3(sin(yaw) * cos(pitch), -sin(pitch), cos(yaw) * cos(pitch)) * distance
	camera.look_at(target, Vector3.UP)
