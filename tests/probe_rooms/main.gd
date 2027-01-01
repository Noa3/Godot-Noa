extends Node3D

# Reflection probes tied to rooms. Two rooms next to each other, a metal sphere in each. Room A has a red ceiling, room B a green one.
# Probe A (in room A) is far too big and reaches into room B, as probes do when a building is measured roughly.
# Without room isolation sphere B shows the red reflection of probe A through the wall. With it (setting
# rendering/reflections/reflection_probe/room_isolation) probe A lights only room A.
# User arguments (after "--"):
#   --noprobe_b   room B has no probe of its own: with isolation its sphere must show no probe reflection at all
#   --highlayers  the spheres have the layer bits 20 to 31 set and the probes' reflection mask has all 32 bits, as games and the editor (gizmos) can do:
#                 the result must not change (the room bits are kept apart from the layer masks)
#   --door        a third, big sphere D stands in the doorway between the rooms (in the group room_dynamic, below no room), its box reaches
#                 into both rooms: with isolation it must be lit by the probes of both rooms, not drop to nothing
#   --door_static the doorway sphere is not in the group room_dynamic: RoomCulling3D does not know it, it has no room bit and the
#                 probes of the rooms do not light it (SD drops to the dark value with isolation on)
#   --out         save /tmp/probe_rooms_<phase>.png
#   --toggle      turn the isolation on while running (project setting, then RoomCulling3D.rebuild()) and print both pictures
# Prints "PROBEROOMS phase=<name> SA=(r g b) SB=(r g b) [SD=(r g b)]" and "PROBEROOMS done".
# The picture is sRGB encoded, so the values are converted to linear before they are printed.

var cam: Camera3D
var sphere_pos: Array[Vector3] = []
var culling: RoomCulling3D
var door_index := -1

func _px(img: Image, i: int) -> Color:
	var p := cam.unproject_position(sphere_pos[i] + Vector3(0, 0.7 * 0.6, 0))
	return img.get_pixel(int(p.x), int(p.y))

func _make_room(center: Vector3, ceiling_color: Color, with_probe: bool, args: PackedStringArray) -> Node3D:
	var room: Node3D = Node3D.new() if "--plain" in args else Room3D.new()
	if room is Room3D:
		room.size = Vector3(6.6, 4, 6)
	room.position = center
	add_child(room)
	var shaded := StandardMaterial3D.new()
	shaded.albedo_color = Color(0.8, 0.8, 0.8)
	for box in [[Vector3(0, -1.9, 0), Vector3(6, 0.1, 6)], [Vector3(0, 0, -2.9), Vector3(6, 4, 0.1)], [Vector3(-2.9, 0, 0), Vector3(0.1, 4, 6)], [Vector3(2.9, 0, 0), Vector3(0.1, 4, 6)]]:
		var mi := MeshInstance3D.new()
		var bm := BoxMesh.new()
		bm.size = box[1]
		mi.mesh = bm
		mi.material_override = shaded
		mi.position = box[0]
		room.add_child(mi)
	var panel := MeshInstance3D.new()
	var pm := BoxMesh.new()
	pm.size = Vector3(5.6, 0.1, 5.6)
	panel.mesh = pm
	var panel_mat := StandardMaterial3D.new()
	panel_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	panel_mat.albedo_color = ceiling_color
	panel.material_override = panel_mat
	panel.position = Vector3(0, 1.9, 0)
	room.add_child(panel)
	var mat := StandardMaterial3D.new()
	mat.metallic = 1.0
	mat.roughness = 0.1
	var sphere := MeshInstance3D.new()
	var sm := SphereMesh.new()
	sm.radius = 0.6
	sm.height = 1.2
	sphere.mesh = sm
	sphere.material_override = mat
	sphere.position = Vector3(0, -1.0, 0)
	if "--highlayers" in args:
		sphere.layers = 0xFFF00001
	room.add_child(sphere)
	sphere_pos.append(center + sphere.position)
	if not with_probe:
		return room
	var probe := ReflectionProbe.new()
	probe.update_mode = ReflectionProbe.UPDATE_ALWAYS if "--always" in args else ReflectionProbe.UPDATE_ONCE
	probe.ambient_mode = ReflectionProbe.AMBIENT_DISABLED
	probe.blend_distance = 0.0
	probe.interior = false
	if "--highlayers" in args:
		probe.reflection_mask = 0xFFFFFFFF
	# Room A: 20 m wide, it reaches across the wall into room B (and over its sphere).
	probe.size = Vector3(20, 3.9, 5.8) if center.x < 0.0 else Vector3(5.8, 3.9, 5.8)
	room.add_child(probe)
	return room

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.2, 0.2)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 0.3
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	culling = RoomCulling3D.new()
	if not ("--noculling" in args):
		add_child(culling)
	_make_room(Vector3(-4, 0, 0), Color(1, 0, 0), true, args)
	_make_room(Vector3(4, 0, 0), Color(0, 1, 0), not ("--noprobe_b" in args), args)
	cam = Camera3D.new()
	cam.fov = rad_to_deg(2.0 * atan(9.0 / 100.0))
	cam.far = 500.0
	cam.cull_mask = 0xFFFFFFFF
	cam.position = Vector3(0, 0, 100)
	add_child(cam)
	culling.dynamic_interval = 0.0
	if "--door" in args:
		var door_sphere := MeshInstance3D.new()
		var dm := SphereMesh.new()
		dm.radius = 1.0
		dm.height = 2.0
		door_sphere.mesh = dm
		var door_mat := StandardMaterial3D.new()
		door_mat.metallic = 1.0
		door_mat.roughness = 0.1
		door_sphere.material_override = door_mat
		door_sphere.position = Vector3(0, -0.5, 0)
		if not ("--door_static" in args):
			door_sphere.add_to_group("room_dynamic")
		add_child(door_sphere)
		sphere_pos.append(door_sphere.position)
		door_index = 2
	if "--toggle" in args:
		await _measure(args, "isolation_setting_off")
		ProjectSettings.set_setting("rendering/reflections/reflection_probe/room_isolation", true)
		culling.rebuild()
		await _measure(args, "isolation_setting_on")
		ProjectSettings.set_setting("rendering/reflections/reflection_probe/room_isolation", false)
		culling.rebuild()
		await _measure(args, "isolation_setting_off_again")
	else:
		await _measure(args, "isolation=" + str(ProjectSettings.get_setting("rendering/reflections/reflection_probe/room_isolation", false)))
	print("PROBEROOMS done")
	# Free the scene first so that the server objects are gone when the engine checks for leaks.
	for child in get_children():
		child.free()
	await get_tree().process_frame
	get_tree().quit()

func _measure(args: PackedStringArray, phase: String) -> void:
	for i in 40:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	if "--out" in args:
		img.save_png("/tmp/probe_rooms_%s.png" % phase)
	var a := _px(img, 0).srgb_to_linear()
	var b := _px(img, 1).srgb_to_linear()
	var extra := ""
	if door_index >= 0:
		var p := cam.unproject_position(sphere_pos[door_index] + Vector3(0, 0.7, 0))
		var d := img.get_pixel(int(p.x), int(p.y)).srgb_to_linear()
		extra = " SD=(%.3f %.3f %.3f)" % [d.r, d.g, d.b]
	print("PROBEROOMS phase=%s SA=(%.3f %.3f %.3f) SB=(%.3f %.3f %.3f)%s" % [phase, a.r, a.g, a.b, b.r, b.g, b.b, extra])
