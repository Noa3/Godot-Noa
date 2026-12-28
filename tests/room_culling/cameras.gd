extends Node3D

# Four rooms in a row (A, B, C, D) with open portals. The main camera stands in A and looks away from the others. A second camera in D
# renders into a SubViewport (a minimap or a mirror). By default the manager takes the union of every camera that renders this
# world, so D has to stay visible; an explicit list of cameras narrows it.
# Prints "CAMERAS <case> visible=<rooms> expected=<rooms> -> PASS|FAIL" and "CAMERAS DONE passed=<n> failed=<n>".
#
# Run with: godot --path tests/room_culling res://cameras.tscn --rendering-method mobile --resolution 320x200

const SPACING := 7.0
const NAMES := ["A", "B", "C", "D"]

var rooms: Array[Room3D] = []
var manager: RoomCulling3D
var camera: Camera3D
var sub_camera: Camera3D
var sub_viewport: SubViewport
var container: SubViewportContainer
var passed := 0
var failed := 0

func _build() -> void:
	manager = RoomCulling3D.new()
	manager.hide_delay_frames = 0
	manager.adaptive_hide_delay = false
	add_child(manager)
	var mesh := BoxMesh.new()
	for i in 4:
		var room := Room3D.new()
		room.name = "Room" + NAMES[i]
		room.size = Vector3(6, 3, 6)
		room.position = Vector3(i * SPACING, 0, 0)
		add_child(room)
		rooms.append(room)
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		room.add_child(mi)
	for i in 3:
		var portal := Portal3D.new()
		portal.size = Vector2(2, 2)
		portal.position = Vector3(i * SPACING + 3.5, 0, 0)
		portal.rotation.y = PI / 2.0
		add_child(portal)
	camera = Camera3D.new()
	camera.name = "MainCamera"
	add_child(camera)
	camera.make_current()
	camera.global_position = Vector3(0, 0, 0)
	camera.look_at(Vector3(-5, 0, 0), Vector3.UP)

	container = SubViewportContainer.new()
	container.size = Vector2(64, 64)
	add_child(container)
	sub_viewport = SubViewport.new()
	sub_viewport.size = Vector2i(64, 64)
	sub_viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	container.add_child(sub_viewport)
	sub_camera = Camera3D.new()
	sub_camera.name = "SubCamera"
	sub_viewport.add_child(sub_camera)
	sub_camera.global_position = Vector3(3 * SPACING, 0, 0)
	sub_camera.look_at(Vector3(3 * SPACING + 5, 0, 0), Vector3.UP) # Looks away from C.
	sub_camera.make_current()

func _visible_string() -> String:
	var s := ""
	for i in 4:
		if rooms[i].is_culling_visible():
			s += NAMES[i]
	return s if s != "" else "-"

func _case(name: String, expected: String) -> void:
	for i in 10:
		await get_tree().process_frame
	var got := _visible_string()
	var ok := got == expected
	print("CAMERAS %s visible=%s expected=%s -> %s" % [name, got, expected, "PASS" if ok else "FAIL"])
	if ok:
		passed += 1
	else:
		failed += 1

func _ready() -> void:
	_build()
	await _case("main camera in A and a SubViewport camera in D: union", "AD")

	sub_viewport.render_target_update_mode = SubViewport.UPDATE_DISABLED
	await _case("SubViewport does not render", "A")
	sub_viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	await _case("SubViewport renders again", "AD")

	container.visible = false
	sub_viewport.render_target_update_mode = SubViewport.UPDATE_WHEN_PARENT_VISIBLE
	await _case("container hidden, update only when parent is visible", "A")
	container.visible = true
	await _case("container shown again", "AD")
	sub_viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS

	manager.cameras = [NodePath("../MainCamera")]
	await _case("explicit list with the main camera only narrows it", "A")
	manager.cameras = [NodePath("../MainCamera"), NodePath("../" + container.name + "/" + sub_viewport.name + "/SubCamera")]
	await _case("explicit list with both cameras", "AD")
	manager.cameras = []

	sub_viewport.own_world_3d = true
	await _case("SubViewport with its own world is not part of ours", "A")
	sub_viewport.own_world_3d = false
	await _case("SubViewport shares the world again", "AD")

	sub_camera.projection = Camera3D.PROJECTION_ORTHOGONAL
	sub_camera.size = 10.0
	await _case("orthogonal camera in the SubViewport: everything is shown", "ABCD")

	print("CAMERAS DONE passed=%d failed=%d" % [passed, failed])
	get_tree().quit(1 if failed > 0 else 0)
