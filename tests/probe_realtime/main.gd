extends Node3D

# Does a realtime reflection probe (UPDATE_ALWAYS) light a metal sphere, and does it follow changes of the scene?
# A closed room of unshaded colored walls, a probe in the middle, a rough metal sphere, the camera inside. The sphere center reflects the
# wall behind the camera (cyan first, then red). The Compatibility renderer filtered the probe right after rendering its faces with back
# face culling still on: the sphere stayed black for UPDATE_ALWAYS and worked for UPDATE_ONCE.
# Prints "PROBEMODE <phase> center=<colour> ok|FAIL" per phase and "PROBEMODE done". User arguments (after "--"): --once (use
# UPDATE_ONCE for comparison), --mat=<roughness> (default 0.3), --frames=<n> (default 30).

var wall_material: StandardMaterial3D
var failed := false

func _wall(pos: Vector3, size: Vector3, col: Color) -> void:
	var mi := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = size
	mi.mesh = box
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.albedo_color = col
	mi.material_override = m
	mi.position = pos
	if pos.z > 4.0:
		wall_material = m
	add_child(mi)

func _centre() -> Color:
	var img := get_viewport().get_texture().get_image()
	return img.get_pixel(img.get_width() / 2, img.get_height() / 2)

func _check(phase: String, want: Color) -> void:
	var c := _centre()
	var ok := absf(c.r - want.r) < 0.15 and absf(c.g - want.g) < 0.15 and absf(c.b - want.b) < 0.15
	if not ok:
		failed = true
	print("PROBEMODE %s center=(%.2f, %.2f, %.2f) %s" % [phase, c.r, c.g, c.b, "ok" if ok else "FAIL"])

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var rough := 0.3
	var frames := 30
	for a in args:
		if a.begins_with("--mat="):
			rough = float(a.substr(6))
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.2, 0.2)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	_wall(Vector3(-5, 0, 0), Vector3(0.2, 10, 10), Color(1, 0, 0))
	_wall(Vector3(5, 0, 0), Vector3(0.2, 10, 10), Color(0, 1, 0))
	_wall(Vector3(0, 5, 0), Vector3(10, 0.2, 10), Color(0, 0, 1))
	_wall(Vector3(0, -5, 0), Vector3(10, 0.2, 10), Color(1, 1, 0))
	_wall(Vector3(0, 0, -5), Vector3(10, 10, 0.2), Color(1, 0, 1))
	_wall(Vector3(0, 0, 5), Vector3(10, 10, 0.2), Color(0, 1, 1))
	var sphere := MeshInstance3D.new()
	sphere.mesh = SphereMesh.new()
	var m := StandardMaterial3D.new()
	m.metallic = 1.0
	m.roughness = rough
	m.albedo_color = Color(1, 1, 1)
	sphere.material_override = m
	sphere.position = Vector3(0, -2, 0)
	add_child(sphere)
	var probe := ReflectionProbe.new()
	probe.size = Vector3(10.2, 10.2, 10.2) # the walls (inner face at 4.9) have to lie inside the capture range
	probe.box_projection = true
	probe.interior = true
	probe.update_mode = ReflectionProbe.UPDATE_ONCE if "--once" in args else ReflectionProbe.UPDATE_ALWAYS
	probe.ambient_mode = ReflectionProbe.AMBIENT_DISABLED
	probe.blend_distance = 0.0
	add_child(probe)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 4)
	add_child(cam)
	cam.look_at(Vector3(0, -2, 0))
	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	_check("first picture (cyan wall)", Color(0, 0.93, 0.93))
	if "--once" in args:
		# UPDATE_ONCE does not follow the scene: restart it by switching the mode.
		wall_material.albedo_color = Color(1, 0, 0)
		probe.update_mode = ReflectionProbe.UPDATE_ALWAYS
		probe.update_mode = ReflectionProbe.UPDATE_ONCE
	else:
		wall_material.albedo_color = Color(1, 0, 0)
	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	_check("after the wall turned red", Color(0.93, 0, 0))
	print("PROBEMODE done %s" % ("FAIL" if failed else "ok"))
	get_tree().quit()
