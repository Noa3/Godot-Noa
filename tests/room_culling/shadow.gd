extends Node3D

# Room B is a closed room with a window in its west wall. Room A is a courtyard without a ceiling on the other side of the window,
# with a post in it. A never shows from B (never_show_rooms), so A is hidden for the camera in B. The sun (or a lamp in A) shines
# through the window, so the post in the hidden room A casts a shadow onto the floor of B. With room culling on, the picture from B
# must be identical to the one with room culling off, and with cast_shadows_when_hidden = false the shadow must be missing.
# Prints "SHADOW <case> ... -> PASS|FAIL" and "SHADOW DONE passed=<n> failed=<n>".
#
# Run with: godot --path tests/room_culling res://shadow.tscn --rendering-method mobile --resolution 320x200

var manager: RoomCulling3D
var room_a: Room3D
var room_b: Room3D
var sun: DirectionalLight3D
var lamp: OmniLight3D
var camera: Camera3D
var passed := 0
var failed := 0

func _box(parent: Node, pos: Vector3, size: Vector3, color: Color) -> MeshInstance3D:
	var mi := MeshInstance3D.new()
	var mesh := BoxMesh.new()
	mesh.size = size
	var mat := StandardMaterial3D.new()
	mat.albedo_color = color
	mesh.material = mat
	mi.mesh = mesh
	mi.position = pos
	parent.add_child(mi)
	return mi

func _build() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.05, 0.05, 0.08)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 0.05
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	manager = RoomCulling3D.new()
	manager.hide_delay_frames = 0
	manager.adaptive_hide_delay = false
	add_child(manager)

	room_b = Room3D.new()
	room_b.name = "RoomB"
	room_b.size = Vector3(6, 3, 6)
	add_child(room_b)
	# Floor, ceiling, the walls, and the west wall with a window (x -3.5, opening y -0.5..1.5, z -1.5..1.5).
	_box(room_b, Vector3(0, -1.55, 0), Vector3(7, 0.1, 6.2), Color(0.8, 0.8, 0.8))
	_box(room_b, Vector3(0, 1.55, 0), Vector3(7, 0.1, 6.2), Color(0.8, 0.8, 0.8))
	_box(room_b, Vector3(0, 0, -3.05), Vector3(7, 3, 0.1), Color(0.8, 0.8, 0.8))
	_box(room_b, Vector3(0, 0, 3.05), Vector3(7, 3, 0.1), Color(0.8, 0.8, 0.8))
	_box(room_b, Vector3(3.5, 0, 0), Vector3(1, 3, 6), Color(0.8, 0.8, 0.8))
	_box(room_b, Vector3(-3.5, 0, -2.25), Vector3(1, 3, 1.5), Color(0.8, 0.8, 0.8))
	_box(room_b, Vector3(-3.5, 0, 2.25), Vector3(1, 3, 1.5), Color(0.8, 0.8, 0.8))
	_box(room_b, Vector3(-3.5, -1.0, 0), Vector3(1, 1.0, 3), Color(0.8, 0.8, 0.8))
	_box(room_b, Vector3(-3.5, 1.25, 0), Vector3(1, 0.5, 3), Color(0.8, 0.8, 0.8))

	room_a = Room3D.new()
	room_a.name = "RoomA"
	room_a.size = Vector3(6, 3, 6)
	room_a.position = Vector3(-7, 0, 0)
	room_a.hide_lights = false # The lamp in the courtyard stays on while the room is hidden.
	add_child(room_a)
	_box(room_a, Vector3(0, -1.55, 0), Vector3(7, 0.1, 6.2), Color(0.5, 0.6, 0.5))
	_box(room_a, Vector3(1.5, 0, 0), Vector3(0.6, 3, 0.6), Color(0.9, 0.5, 0.2)) # The post, at x = -5.5.
	lamp = OmniLight3D.new()
	lamp.position = Vector3(-1.5, 1.0, 0.0)
	lamp.omni_range = 12.0
	lamp.shadow_enabled = true
	lamp.visible = false
	room_a.add_child(lamp)

	# The sun comes from the west, 30 degrees above the horizon.
	sun = DirectionalLight3D.new()
	sun.rotation = Vector3(deg_to_rad(-30), deg_to_rad(-90), 0)
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 40.0
	add_child(sun)

	var portal := Portal3D.new() # The window.
	portal.size = Vector2(3, 2)
	portal.position = Vector3(-3.5, 0.5, 0)
	portal.rotation.y = PI / 2.0
	add_child(portal)
	room_b.never_show_rooms = [NodePath("../RoomA")]

	camera = Camera3D.new()
	camera.fov = 60.0
	camera.far = 60.0
	add_child(camera)
	camera.make_current()
	camera.global_position = Vector3(-1.5, 1.2, 0)
	camera.rotation = Vector3(deg_to_rad(-90), 0, 0)

func _capture() -> Image:
	for i in 8:
		await get_tree().process_frame
	return get_viewport().get_texture().get_image()

func _differing(a_img: Image, b_img: Image) -> int:
	var a := a_img.get_data()
	var b := b_img.get_data()
	var n := 0
	for i in range(0, a.size(), 4):
		if a[i] != b[i] or a[i + 1] != b[i + 1] or a[i + 2] != b[i + 2]:
			n += 1
	return n

func _lit_pixels(img: Image, threshold: int = 120) -> int:
	# How many pixels are lit by the light that comes through the window (the rest is ambient light only).
	var d := img.get_data()
	var n := 0
	for i in range(0, d.size(), 4):
		if d[i] > threshold:
			n += 1
	return n

func _report(name: String, ok: bool, extra: String) -> void:
	print("SHADOW %s %s -> %s" % [name, extra, "PASS" if ok else "FAIL"])
	if ok:
		passed += 1
	else:
		failed += 1

func _compare(name: String, expect_identical: bool) -> void:
	manager.enabled = true
	var on_img: Image = await _capture()
	var hidden: int = manager.get_statistics()["hidden_rooms"]
	manager.enabled = false
	var off_img: Image = await _capture()
	manager.enabled = true
	var differing := _differing(on_img, off_img)
	var ok := (differing == 0) == expect_identical and hidden == 1
	var lit := _lit_pixels(off_img)
	_report(name, ok, "hidden_rooms=%d differing_pixels=%d lit_pixels_off=%d" % [hidden, differing, lit])
	if not ok:
		on_img.save_png("/tmp/rc_shadow_%s_on.png" % name.replace(" ", "_"))
		off_img.save_png("/tmp/rc_shadow_%s_off.png" % name.replace(" ", "_"))

func _ready() -> void:
	_build()
	await get_tree().process_frame

	# The sun must light a patch of the floor of B through the window, otherwise the cases below prove nothing.
	manager.enabled = false
	var reference: Image = await _capture()
	var lit_pixels := _lit_pixels(reference)
	_report("sun: light comes through the window", lit_pixels > 1000, "lit_pixels=%d" % lit_pixels)
	manager.enabled = true

	await _compare("sun, room A hidden, shadows kept", true)

	room_a.cast_shadows_when_hidden = false
	await _compare("sun, room A hidden, cast_shadows_when_hidden=false (shadow must be gone)", false)
	room_a.cast_shadows_when_hidden = true
	await _compare("sun, switched back to cast_shadows_when_hidden=true", true)

	# A lamp in the hidden courtyard instead of the sun.
	sun.visible = false
	lamp.visible = true
	manager.enabled = false
	var lamp_ref: Image = await _capture()
	manager.enabled = true
	var lamp_lit := _lit_pixels(lamp_ref, 52)
	_report("lamp: light comes through the window", lamp_lit > 1000, "lit_pixels=%d" % lamp_lit)
	await _compare("lamp in hidden room A (hide_lights=false), shadows kept", true)
	room_a.cast_shadows_when_hidden = false
	await _compare("lamp in hidden room A, cast_shadows_when_hidden=false (shadow must be gone)", false)

	print("SHADOW DONE passed=%d failed=%d" % [passed, failed])
	get_tree().quit(1 if failed > 0 else 0)
