extends Node3D

# Does a reflection probe dim its reflection where a surface gets much less light than the surroundings had when the probe was captured?
# A room with a shaded floor and back wall (lit by ambient light only), a probe, and two rough metal spheres under a red unshaded
# ceiling panel. Sphere A is plain, sphere B has an ambient occlusion texture of 0.1 (a dark corner). The test prints the red of the
# pixel of each sphere that reflects the ceiling.
# Prints "PROBELIGHT ambient=<x> A=<r> B=<r> ratio=<B/A>" and "PROBELIGHT done".
# User arguments (after "--"): --ambient=<energy> (default 0.08), --rough=<r> (default 0.3), --ao=<value> (default 0.1),
# --always (update mode Always), --out (saves /tmp/probe_light.png), --sdfgi (SDFGI lights the scene), --voxelgi (a baked VoxelGI lights
# the scene), --toggle (runs three phases: GI off, GI on, GI off again, and prints one line for each; needs --sdfgi or --voxelgi).
# With a realtime GI on, the match is skipped, so B/A is what it is without the match setting.
# The setting is a line in project.godot under [rendering] (it needs a restart), see the doc.

var cam: Camera3D
var sphere_pos: Array[Vector3] = []
var env: Environment
var voxel_gi: VoxelGI

func _px(img: Image, i: int) -> Color:
	var p := cam.unproject_position(sphere_pos[i] + Vector3(0, 0.7 * 0.6, 0))
	return img.get_pixel(int(p.x), int(p.y))

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var ambient := 0.08
	var rough := 0.3
	var ao := 0.1
	for a in args:
		if a.begins_with("--ambient="):
			ambient = float(a.substr(10))
		elif a.begins_with("--rough="):
			rough = float(a.substr(8))
		elif a.begins_with("--ao="):
			ao = float(a.substr(5))
	env = Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.2, 0.2)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = ambient
	env.sdfgi_cascades = 6
	env.sdfgi_min_cell_size = 0.2 # the camera is 100 m away, the outer cascades must reach the room
	env.sdfgi_max_distance = 1000.0
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var shaded := StandardMaterial3D.new()
	shaded.albedo_color = Color(0.8, 0.8, 0.8)
	for box in [[Vector3(0, -1.9, 0), Vector3(6, 0.1, 6)], [Vector3(0, 0, -2.9), Vector3(6, 4, 0.1)], [Vector3(-2.9, 0, 0), Vector3(0.1, 4, 6)], [Vector3(2.9, 0, 0), Vector3(0.1, 4, 6)]]:
		var mi := MeshInstance3D.new()
		var bm := BoxMesh.new()
		bm.size = box[1]
		mi.mesh = bm
		mi.material_override = shaded
		mi.position = box[0]
		add_child(mi)
	var panel := MeshInstance3D.new()
	var pm := BoxMesh.new()
	pm.size = Vector3(5.6, 0.1, 5.6)
	panel.mesh = pm
	var panel_mat := StandardMaterial3D.new()
	panel_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	panel_mat.albedo_color = Color(1, 0, 0)
	panel.material_override = panel_mat
	panel.position = Vector3(0, 1.9, 0)
	add_child(panel)
	var img_ao := Image.create(4, 4, false, Image.FORMAT_RGB8)
	img_ao.fill(Color(ao, ao, ao))
	for i in 2:
		var mat := StandardMaterial3D.new()
		mat.metallic = 1.0
		mat.roughness = rough
		mat.albedo_color = Color(1, 1, 1)
		if i == 1:
			mat.ao_enabled = true
			mat.ao_texture = ImageTexture.create_from_image(img_ao)
			mat.ao_light_affect = 0.0
		var sphere := MeshInstance3D.new()
		var sm := SphereMesh.new()
		sm.radius = 0.6
		sm.height = 1.2
		sphere.mesh = sm
		sphere.material_override = mat
		sphere.position = Vector3(-1.2 + 2.4 * i, -1.0, 0)
		add_child(sphere)
		sphere_pos.append(sphere.position)
	var probe := ReflectionProbe.new()
	probe.size = Vector3(5.8, 3.9, 5.8)
	probe.position = Vector3(0, 0, 0)
	probe.update_mode = ReflectionProbe.UPDATE_ALWAYS if "--always" in args else ReflectionProbe.UPDATE_ONCE
	probe.ambient_mode = ReflectionProbe.AMBIENT_DISABLED
	probe.blend_distance = 0.0
	probe.interior = false
	add_child(probe)
	cam = Camera3D.new()
	cam.fov = rad_to_deg(2.0 * atan(3.0 / 100.0))
	cam.far = 500.0
	cam.position = Vector3(0, 0, 100)
	add_child(cam)
	if "--voxelgi" in args:
		voxel_gi = VoxelGI.new()
		voxel_gi.size = Vector3(6, 4, 6)
		voxel_gi.position = Vector3(0, 0, 0)
		add_child(voxel_gi)
		for i in 5:
			await get_tree().process_frame
		voxel_gi.bake()
		print("PROBELIGHT voxelgi baked=%s" % str(voxel_gi.data != null))
		voxel_gi.visible = not ("--toggle" in args)
	env.sdfgi_enabled = "--sdfgi" in args and not ("--toggle" in args)
	await _measure(args, ambient, rough, "gi_off" if "--toggle" in args else "run")
	if "--toggle" in args:
		env.sdfgi_enabled = "--sdfgi" in args
		if voxel_gi:
			voxel_gi.visible = true
		await _measure(args, ambient, rough, "gi_on")
		env.sdfgi_enabled = false
		if voxel_gi:
			voxel_gi.visible = false
		await _measure(args, ambient, rough, "gi_off_again")
	print("PROBELIGHT done")
	get_tree().quit()

func _measure(args: PackedStringArray, ambient: float, rough: float, phase: String) -> void:
	for i in 30:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	if "--out" in args:
		img.save_png("/tmp/probe_light_%s.png" % phase)
	var a := _px(img, 0).srgb_to_linear() # the picture is sRGB encoded, compare linear values
	var b := _px(img, 1).srgb_to_linear()
	print("PROBELIGHT phase=%s ambient=%.3f rough=%.2f A=(%.3f %.3f %.3f) B=(%.3f %.3f %.3f) ratio=%.3f" % [phase, ambient, rough, a.r, a.g, a.b, b.r, b.g, b.b, b.r / maxf(a.r, 0.0001)])
