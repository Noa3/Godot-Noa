extends Node3D

# A row of four closed rooms with walls, a floor and a ceiling, and a doorway in every wall between them. Takes pictures from
# many places with room culling on and off and compares them. Room culling must only hide what cannot be seen, so every
# pair of pictures must be identical. Prints "COMPARE <view> differing_pixels=<n> -> PASS|FAIL" and "COMPARE DONE passed=<n> failed=<n>".
#
# Run with: godot --path tests/room_culling res://compare.tscn --rendering-method mobile --resolution 320x200

const NAMES := ["A", "B", "C", "D"]
const COLORS := [Color(1, 0.3, 0.3), Color(0.3, 1, 0.3), Color(0.3, 0.4, 1), Color(1, 1, 0.3)]
const SPACING := 7.0

var manager: RoomCulling3D
var camera: Camera3D
var passed := 0
var failed := 0

func _box(parent: Node, pos: Vector3, size: Vector3, color: Color) -> void:
	var mi := MeshInstance3D.new()
	var mesh := BoxMesh.new()
	mesh.size = size
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color = color
	mesh.material = mat
	mi.mesh = mesh
	mi.position = pos
	parent.add_child(mi)

func _build() -> void:
	manager = RoomCulling3D.new()
	manager.hide_delay_frames = 0
	manager.adaptive_hide_delay = false
	add_child(manager)
	for i in 4:
		var room := Room3D.new()
		room.name = "Room" + NAMES[i]
		room.size = Vector3(6, 3, 6)
		room.position = Vector3(i * SPACING, 0, 0)
		add_child(room)
		var c: Color = COLORS[i]
		# Floor, ceiling and the two side walls.
		_box(room, Vector3(0.5, -1.55, 0), Vector3(7, 0.1, 6.2), c * 0.6)
		_box(room, Vector3(0.5, 1.55, 0), Vector3(7, 0.1, 6.2), c * 0.8)
		_box(room, Vector3(0.5, 0, -3.05), Vector3(7, 3, 0.1), c)
		_box(room, Vector3(0.5, 0, 3.05), Vector3(7, 3, 0.1), c)
		# Things in the room to look at.
		for k in 6:
			_box(room, Vector3(-2 + k * 0.8, -1.0, sin(k * 1.7) * 2.0), Vector3(0.5, 1.0, 0.5), c * (0.4 + k * 0.1))
		# The wall to the next room, with a doorway of 2 x 2 m.
		if i < 3:
			var wx := 3.5
			_box(room, Vector3(wx, 0, -2.0), Vector3(1, 3, 2), c * 0.9)
			_box(room, Vector3(wx, 0, 2.0), Vector3(1, 3, 2), c * 0.9)
			_box(room, Vector3(wx, 1.25, 0), Vector3(1, 0.5, 2), c * 0.9)
			_box(room, Vector3(wx, -1.25, 0), Vector3(1, 0.5, 2), c * 0.9)
		else:
			# The outer walls of the building are not in a room, so they are drawn when seen from the outside.
			_box(self, Vector3(i * SPACING + 3.5, 0, 0), Vector3(1, 3, 6), c * 0.9)
		if i == 0:
			_box(self, Vector3(-3.5, 0, 0), Vector3(1, 3, 6), c * 0.9)
	for i in 3:
		var portal := Portal3D.new()
		portal.size = Vector2(2, 2)
		portal.position = Vector3(i * SPACING + 3.5, 0, 0)
		portal.rotation.y = PI / 2.0
		add_child(portal)
	# Something outside that is not in any room.
	_box(self, Vector3(14, 4, 0), Vector3(30, 0.2, 10), Color(0.5, 0.5, 0.5))
	camera = Camera3D.new()
	camera.far = 100.0
	add_child(camera)
	camera.make_current()

func _capture() -> Image:
	for i in 6:
		await get_tree().process_frame
	return get_viewport().get_texture().get_image()

func _view(name: String, pos: Vector3, yaw_deg: float, pitch_deg: float = 0.0) -> void:
	camera.global_position = pos
	camera.rotation = Vector3(deg_to_rad(pitch_deg), deg_to_rad(yaw_deg), 0)
	manager.enabled = true
	var with_culling: Image = await _capture()
	var stats: Dictionary = manager.get_statistics()
	var hidden: int = stats["hidden_rooms"]
	manager.enabled = false
	var without_culling: Image = await _capture()
	var a := with_culling.get_data()
	var b := without_culling.get_data()
	var differing := 0
	for i in range(0, a.size(), 4):
		if a[i] != b[i] or a[i + 1] != b[i + 1] or a[i + 2] != b[i + 2]:
			differing += 1
	var ok := differing == 0
	print("COMPARE %s hidden_rooms=%d differing_pixels=%d -> %s" % [name, hidden, differing, "PASS" if ok else "FAIL"])
	if ok:
		passed += 1
	else:
		failed += 1
		with_culling.save_png("/tmp/rc_fail_%s_on.png" % name.replace(" ", "_"))
		without_culling.save_png("/tmp/rc_fail_%s_off.png" % name.replace(" ", "_"))

func _ready() -> void:
	_build()
	await get_tree().process_frame
	# -90 degrees looks along +X.
	await _view("A looking through all doorways", Vector3(0, 0, 0), -90)
	await _view("A looking to the left", Vector3(0, 0, 0), -60)
	await _view("A looking to the right", Vector3(0, 0, 0), -120)
	await _view("A looking away", Vector3(0, 0, 0), 90)
	await _view("A near the door looking at it", Vector3(2.0, 0, 1.5), -75)
	await _view("A in the corner looking along the wall", Vector3(-2.5, 0, 2.5), -50)
	await _view("A looking down", Vector3(0, 0, 0), -90, -60)
	await _view("B in the middle", Vector3(7, 0, 0), -90)
	await _view("B looking back", Vector3(7, 0, 0), 90)
	await _view("C looking at D and B", Vector3(14, 0.5, 1.0), -100)
	await _view("D looking back at everything", Vector3(21, 0, 0), 90)
	await _view("standing in the doorway", Vector3(3.5, 0, 0), -90)
	await _view("standing in the doorway looking back", Vector3(10.5, 0, 0.2), 90)
	await _view("outside, above the building", Vector3(10, 8, 12), 180, -30)
	await _view("outside, far left looking in", Vector3(-12, 0, 0), -90)
	print("COMPARE DONE passed=%d failed=%d" % [passed, failed])
	get_tree().quit(1 if failed > 0 else 0)
