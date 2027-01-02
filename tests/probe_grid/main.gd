extends Node3D

# Per pixel light of moving objects. A long dynamic box is lit only by the probes of a lightmap (no lights, black environment).
# The probes are made by hand (one big tetrahedron whose corners carry red, blue and black light), so the light changes along
# the box: red on the left, blue on the right. A dynamic object normally gets ONE value from the probes for its whole body (taken
# at its center), so both ends look the same. With the setting rendering/lightmapping/lightmap_gi/per_pixel_probes each pixel
# reads the probes at its own place and the ends differ.
# User arguments (after "--"):
#   --cell=<m>   cell size of the probe grid in meters (default: the project setting)
#   --out        save /tmp/probe_grid_<phase>.png
# After the "on" phase it sets the graphics level to Low (expect the values of "off" and the setting false) and back to Custom (expect
# the values of "on" and the setting true again).
# Prints "PROBEGRID phase=<name> LEFT=(r g b) RIGHT=(r g b) CENTER=(r g b)" for the setting off, on, off again (and the time of the
# first frame with the grid, which builds it) and "PROBEGRID done". The picture is sRGB encoded: values are linear.

var cam: Camera3D
var box: MeshInstance3D
var lightmap: RID
var lightmap_instance: RID

func _px(img: Image, x: float) -> Color:
	var p := cam.unproject_position(Vector3(x, 0, 0.5))
	return img.get_pixel(int(p.x), int(p.y)).srgb_to_linear()

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	for a in args:
		if a.begins_with("--cell="):
			ProjectSettings.set_setting("rendering/lightmapping/lightmap_gi/probe_grid_cell_size", float(a.substr(7)))
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0, 0, 0)
	env.ambient_light_energy = 0.0
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	# One tetrahedron, red at the left corner, blue at the right corner, black at the other two.
	var points := PackedVector3Array([Vector3(-30, -30, -30), Vector3(30, -30, -30), Vector3(0, 30, -30), Vector3(0, 0, 30)])
	var colors := [Color(2, 0, 0), Color(0, 0, 2), Color(0, 0, 0), Color(0, 0, 0)]
	var sh := PackedColorArray()
	for p in 4:
		for j in 9:
			sh.append(colors[p] if j == 0 else Color(0, 0, 0, 0))
	var tetrahedra := PackedInt32Array([0, 1, 2, 3])
	var bsp_bytes := PackedByteArray()
	bsp_bytes.resize(24)
	bsp_bytes.encode_float(0, 0.0)
	bsp_bytes.encode_float(4, 1.0)
	bsp_bytes.encode_float(8, 0.0)
	bsp_bytes.encode_float(12, -1000.0)
	bsp_bytes.encode_s32(16, -1) # over: tetrahedron 0
	bsp_bytes.encode_s32(20, -1) # under: tetrahedron 0
	lightmap = RenderingServer.lightmap_create()
	RenderingServer.lightmap_set_probe_bounds(lightmap, AABB(Vector3(-20, -20, -20), Vector3(40, 40, 40)))
	RenderingServer.lightmap_set_probe_interior(lightmap, false)
	RenderingServer.lightmap_set_probe_capture_data(lightmap, points, sh, tetrahedra, bsp_bytes.to_int32_array())
	lightmap_instance = RenderingServer.instance_create2(lightmap, get_world_3d().scenario)
	RenderingServer.instance_set_transform(lightmap_instance, Transform3D.IDENTITY)

	box = MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = Vector3(10, 1, 1)
	box.mesh = bm
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(1, 1, 1)
	box.material_override = mat
	box.gi_mode = GeometryInstance3D.GI_MODE_DYNAMIC
	add_child(box)
	cam = Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 14.0
	cam.position = Vector3(0, 0, 20)
	add_child(cam)

	ProjectSettings.set_setting("rendering/lightmapping/lightmap_gi/per_pixel_probes", false)
	await _measure(args, "off")
	ProjectSettings.set_setting("rendering/lightmapping/lightmap_gi/per_pixel_probes", true)
	var t0 := Time.get_ticks_usec()
	await get_tree().process_frame
	await get_tree().process_frame
	print("PROBEGRID first_frames_with_grid_ms=%.1f" % ((Time.get_ticks_usec() - t0) / 1000.0))
	await _measure(args, "on")
	ProjectSettings.set_setting("rendering/lightmapping/lightmap_gi/per_pixel_probes", true)
	if Engine.has_singleton("RenderQuality"):
		# The graphics level Low switches the per pixel light off at runtime, a higher level or Custom gives the setting back.
		var quality = Engine.get_singleton("RenderQuality")
		quality.level = 1 # LEVEL_LOW
		await get_tree().process_frame
		await get_tree().process_frame
		await _measure(args, "level_low")
		print("PROBEGRID level_low setting=", ProjectSettings.get_setting("rendering/lightmapping/lightmap_gi/per_pixel_probes"))
		quality.level = 0 # LEVEL_CUSTOM
		await get_tree().process_frame
		await get_tree().process_frame
		await _measure(args, "level_custom")
		print("PROBEGRID level_custom setting=", ProjectSettings.get_setting("rendering/lightmapping/lightmap_gi/per_pixel_probes"))
	ProjectSettings.set_setting("rendering/lightmapping/lightmap_gi/per_pixel_probes", false)
	await _measure(args, "off_again")
	print("PROBEGRID done")
	RenderingServer.free_rid(lightmap_instance)
	RenderingServer.free_rid(lightmap)
	await get_tree().process_frame
	get_tree().quit()

func _measure(args: PackedStringArray, phase: String) -> void:
	for i in 20:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	if "--out" in args:
		img.save_png("/tmp/probe_grid_%s.png" % phase)
	var l := _px(img, -4.0)
	var r := _px(img, 4.0)
	var c := _px(img, 0.0)
	print("PROBEGRID phase=%s LEFT=(%.3f %.3f %.3f) RIGHT=(%.3f %.3f %.3f) CENTER=(%.3f %.3f %.3f)" % [phase, l.r, l.g, l.b, r.r, r.g, r.b, c.r, c.g, c.b])
