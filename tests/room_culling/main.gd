extends Node3D

# Four rooms in a row along the X axis (A, B, C, D), one wall of 1 m between them, a portal in every wall, boxes and a light in every room.
# Runs a list of cases, prints "CHECK <name> visible=<rooms> drawn=<n> -> PASS|FAIL" for each and "ROOMCULLING DONE passed=<n> failed=<n>".
# "drawn" is only meaningful with a real or software renderer (not --headless).
#
# User arguments (after "--"):
#   --boxes=<n>   boxes per room (default 200)

const ROOM_SIZE := Vector3(6, 3, 6)
const SPACING := 7.0
const NAMES := ["A", "B", "C", "D"]

var rooms: Array[Room3D] = []
var portals: Array[Portal3D] = []
var outside_portal: Portal3D
var manager: RoomCulling3D
var camera: Camera3D
var passed := 0
var failed := 0

func _arg(name: String, default_value: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--" + name + "="):
			return a.substr(name.length() + 3)
	return default_value

func _build() -> void:
	var boxes := int(_arg("boxes", "200"))
	var mesh := BoxMesh.new()
	mesh.size = Vector3(0.4, 0.4, 0.4)
	manager = RoomCulling3D.new()
	manager.hide_delay_frames = 2
	manager.adaptive_hide_delay = false # The cases below switch rooms back and forth within a few frames.
	add_child(manager)
	for i in 4:
		var room := Room3D.new()
		room.name = "Room" + NAMES[i]
		room.size = ROOM_SIZE
		room.position = Vector3(i * SPACING, 0, 0)
		add_child(room)
		rooms.append(room)
		for j in boxes:
			var mi := MeshInstance3D.new()
			mi.mesh = mesh
			mi.position = Vector3(randf_range(-2.8, 2.8), randf_range(-1.3, 1.3), randf_range(-2.8, 2.8))
			room.add_child(mi)
		var light := OmniLight3D.new()
		light.omni_range = 5.0
		room.add_child(light)
	for i in 3:
		var portal := Portal3D.new()
		portal.name = "Portal" + NAMES[i] + NAMES[i + 1]
		portal.size = Vector2(2.0, 2.0)
		portal.position = Vector3(i * SPACING + 3.5, 0, 0)
		portal.rotation.y = PI / 2.0 # The +Z side (room A of the portal) faces +X.
		add_child(portal)
		portals.append(portal)
	camera = Camera3D.new()
	camera.far = 200.0
	add_child(camera)
	camera.make_current()

func _visible_string() -> String:
	var s := ""
	for i in 4:
		if rooms[i].is_culling_visible():
			s += NAMES[i]
	return s if s != "" else "-"

func _drawn() -> int:
	return RenderingServer.viewport_get_render_info(get_viewport().get_viewport_rid(), RenderingServer.VIEWPORT_RENDER_INFO_TYPE_VISIBLE, RenderingServer.VIEWPORT_RENDER_INFO_OBJECTS_IN_FRAME)

func _look(from: Vector3, dir: Vector3) -> void:
	camera.global_position = from
	camera.look_at(from + dir, Vector3.UP)

func _settle() -> void:
	for i in 12:
		await get_tree().process_frame

func _case(name: String, expected: String) -> int:
	await _settle()
	var got := _visible_string()
	var ok := got == expected
	var drawn := _drawn()
	print("CHECK %s visible=%s expected=%s drawn=%d -> %s" % [name, got, expected, drawn, "PASS" if ok else "FAIL"])
	if ok:
		passed += 1
	else:
		failed += 1
	return drawn

func _ready() -> void:
	_build()
	await _settle()

	var stats: Dictionary = manager.get_statistics()
	var link_ok: bool = stats["portals"] == 3 and stats["rooms"] == 4
	print("CHECK linking stats=%s -> %s" % [manager.get_statistics(), "PASS" if link_ok else "FAIL"])
	passed += 1 if link_ok else 0
	failed += 0 if link_ok else 1

	# Looking along the line of the open portals.
	_look(Vector3(0, 0, 0), Vector3.RIGHT)
	var drawn_open := await _case("all open, looking through every portal", "ABCD")

	# Looking away from the portals.
	_look(Vector3(0, 0, 0), Vector3.LEFT)
	await _case("looking away", "A")

	# A closed door ends the view.
	_look(Vector3(0, 0, 0), Vector3.RIGHT)
	portals[0].open = false
	var drawn_closed := await _case("portal A-B closed", "A")
	var fewer := drawn_closed < drawn_open or drawn_open == 0
	print("CHECK fewer objects drawn with the portal closed (%d < %d) -> %s" % [drawn_closed, drawn_open, "PASS" if fewer else "FAIL"])
	passed += 1 if fewer else 0
	failed += 0 if fewer else 1
	portals[0].open = true
	await _case("portal A-B open again", "ABCD")

	# Only the second door closed.
	portals[1].open = false
	await _case("portal B-C closed", "AB")
	portals[1].open = true

	# The view to the side is clipped by the portal: standing in A, looking at a steep angle through the portal does not reach D.
	_look(Vector3(-2.5, 0, 2.8), Vector3(1, 0, -0.9))
	await _case("steep view through the first portal only shows B", "AB")

	# Camera in room C.
	_look(Vector3(14, 0, 0), Vector3.RIGHT)
	await _case("camera in C looking at D", "CD")
	_look(Vector3(14, 0, 0), Vector3.LEFT)
	await _case("camera in C looking at B and A", "ABC")

	# A rule of the developer: from A, C is never shown.
	_look(Vector3(0, 0, 0), Vector3.RIGHT)
	rooms[0].never_show_rooms = [rooms[0].get_path_to(rooms[2])]
	await _case("never_show C from A", "AB")
	rooms[0].never_show_rooms = []
	manager.rebuild()
	rooms[0].always_show_rooms = [rooms[0].get_path_to(rooms[3])]
	_look(Vector3(0, 0, 0), Vector3.LEFT)
	await _case("always_show D from A", "AD")
	rooms[0].always_show_rooms = []

	# A room that is not seen can pause what is below it.
	rooms[3].pause_when_hidden = true
	_look(Vector3(0, 0, 0), Vector3.LEFT)
	await _settle()
	var paused: bool = rooms[3].process_mode == Node.PROCESS_MODE_DISABLED
	_look(Vector3(0, 0, 0), Vector3.RIGHT)
	await _settle()
	var resumed: bool = rooms[3].process_mode == Node.PROCESS_MODE_INHERIT
	print("CHECK pause_when_hidden pauses (%s) and resumes (%s) -> %s" % [paused, resumed, "PASS" if (paused and resumed) else "FAIL"])
	passed += 1 if (paused and resumed) else 0
	failed += 0 if (paused and resumed) else 1
	rooms[3].pause_when_hidden = false

	# Camera outside, no portal to the outside: nothing is visible. Then a window to the outside.
	_look(Vector3(-20, 0, 0), Vector3.RIGHT)
	await _case("outside without a window", "-")
	outside_portal = Portal3D.new()
	outside_portal.size = Vector2(2, 2)
	outside_portal.position = Vector3(-3.5, 0, 0)
	outside_portal.rotation.y = PI / 2.0
	add_child(outside_portal)
	await _case("outside, looking through a window into A, B, C, D", "ABCD")
	outside_portal.open = false
	await _case("outside, window closed", "-")
	outside_portal.queue_free()
	await get_tree().process_frame

	# A moving object in the dynamic group follows the room it is in.
	var walker := MeshInstance3D.new()
	walker.mesh = BoxMesh.new()
	walker.add_to_group("room_dynamic")
	add_child(walker)
	manager.dynamic_interval = 0.0
	walker.global_position = Vector3(0, 0, 0)
	await _settle()
	var in_a := rooms[0].get_member_count()
	walker.global_position = Vector3(14, 0, 0)
	await _settle()
	var moved := rooms[2].get_member_count() > 0 and rooms[0].get_member_count() == in_a - 1
	print("CHECK dynamic object moved from A to C (A %d -> %d, C %d) -> %s" % [in_a, rooms[0].get_member_count(), rooms[2].get_member_count(), "PASS" if moved else "FAIL"])
	passed += 1 if moved else 0
	failed += 0 if moved else 1

	# Taking a room out of the tree and freeing a member must not leave anything hidden or leave errors.
	_look(Vector3(0, 0, 0), Vector3.LEFT)
	await _settle()
	var hidden_room := rooms[3]
	var was_hidden := not hidden_room.is_culling_visible()
	remove_child(hidden_room)
	await _settle()
	var shown_again := hidden_room.is_culling_visible()
	print("CHECK room taken out of the tree is shown again (was hidden %s) -> %s" % [was_hidden, "PASS" if (was_hidden and shown_again) else "FAIL"])
	passed += 1 if (was_hidden and shown_again) else 0
	failed += 0 if (was_hidden and shown_again) else 1
	hidden_room.queue_free()

	# Switching the manager off shows everything.
	manager.enabled = false
	await _settle()
	var all_shown := rooms[1].is_culling_visible() and rooms[2].is_culling_visible()
	print("CHECK manager disabled shows all rooms -> %s" % ("PASS" if all_shown else "FAIL"))
	passed += 1 if all_shown else 0
	failed += 0 if all_shown else 1

	print("ROOMCULLING DONE passed=%d failed=%d stats=%s" % [passed, failed, manager.get_statistics()])
	get_tree().quit(1 if failed > 0 else 0)
