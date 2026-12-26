extends SceneTree
## Renders the test character with a soft region at rest and pushed, and saves pictures.

var frame := 0
var rig: SoftBodyRig3D
var region: SoftRegion3D
var skeleton: Skeleton3D
var cam: Camera3D

var mode := ""

func _initialize() -> void:
	mode = OS.get_cmdline_user_args()[0] if OS.get_cmdline_user_args().size() > 0 else ""
	var root3d := Node3D.new()
	root.add_child(root3d)
	skeleton = SoftTestbed.make_character()
	root3d.add_child(skeleton)
	if mode == "A":
		skeleton.position = Vector3(2, 0, 0)
		skeleton.rotation_degrees = Vector3(0, 90, 0)
	if mode == "B":
		skeleton.get_node("Body").position = Vector3(0, 0, 0.5)
	var body := skeleton.get_node("Body") as MeshInstance3D
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.9, 0.7, 0.6)
	mat.roughness = 0.5
	var checker := Image.create(64, 64, false, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			checker.set_pixel(x, y, Color(1, 1, 1) if ((x / 8) + (y / 8)) % 2 == 0 else Color(0.6, 0.45, 0.4))
	mat.albedo_texture = ImageTexture.create_from_image(checker)
	body.material_override = mat
	rig = SoftBodyRig3D.new()
	rig.mesh_instance = NodePath("../Skeleton/Body")
	rig.character_height = 1.75
	region = SoftRegion3D.new()
	region.mask = SoftTestbed.paint_mask(body.mesh, Vector3(0, 1.0, 0.2), 0.16)
	region.tissue = SoftTissue.Kind.FAT_SOFT
	rig.add_child(region)
	root3d.add_child(rig)
	# Scene dressing.
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-35, 30, 0)
	root3d.add_child(light)
	var env := WorldEnvironment.new()
	var e := Environment.new()
	e.background_mode = Environment.BG_COLOR
	e.background_color = Color(0.2, 0.22, 0.25)
	e.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	e.ambient_light_color = Color(0.6, 0.6, 0.65)
	env.environment = e
	root3d.add_child(env)
	cam = Camera3D.new()
	root3d.add_child(cam)
	if mode == "A":
		cam.look_at_from_position(Vector3(2.2, 1.0, 1.4), Vector3(2.2, 1.0, 0.0), Vector3.UP)
	elif mode == "B":
		cam.look_at_from_position(Vector3(1.4, 1.0, 0.7), Vector3(0.0, 1.0, 0.7), Vector3.UP)
	else:
		cam.look_at_from_position(Vector3(1.4, 1.0, 0.2), Vector3(0, 1.0, 0.2), Vector3.UP)
	cam.fov = 28

func shot(name: String) -> void:
	var img := root.get_viewport().get_texture().get_image()
	img.save_png("/tmp/sbk/%s%s.png" % [mode, name])

func _process(_delta: float) -> bool:
	frame += 1
	if frame == 6:
		print("built ", rig.is_built(), " regions ", rig.get_regions().size(), " particles ", region.get_particle_count(), " tets ", region.lattice.tets.size() / 4)
		shot("rest")
	if frame == 8:
		if mode == "A":
			region.add_impulse(Vector3(2.2, 1.0, 0.0), Vector3(3.0, 0, 0), 0.3)
		elif mode == "B":
			region.add_impulse(Vector3(0.0, 1.0, 0.7), Vector3(0, 0, 3.0), 0.3)
		else:
			region.add_impulse(Vector3(0, 1.0, 0.2), Vector3(0, 0, 3.0), 0.3)
	if frame in [10, 14, 20]:
		shot("push_%d" % frame)
		print("frame ", frame, " peak offset mm ", snappedf(region.get_peak_offset() * 1000.0, 0.1), " job us ", rig.get_simulation_usec())
	if frame == 24:
		quit()
	return false
