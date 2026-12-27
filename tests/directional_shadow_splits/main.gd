extends Node3D

# Checks the split distances of a directional light's shadow cascades.
#
# User arguments (after "--"):
#   --split=manual|auto|default   split mode of the light (default: manual)
#   --project-auto                set rendering/lights_and_shadows/directional_shadow/automatic_splits to true first
#   --mode=splits|view            what to do (default: splits)
#   --near=<m>  --far=<m>         camera clip planes (default 0.05 / 200)
#   --max=<m>                     directional_shadow_max_distance (default 100)
#   --count=1|2|4                 number of shadow splits (default 4)
#   --fov=<deg>                   camera field of view (default 70)
#   --out=<file.png>              save a screenshot
#   --frames=<n>                  frames to wait (default 20)
#
# mode splits: draws the cascades in colors (viewport debug draw) on a floor in the shade of a roof and prints where
#   the colors change along the view direction: "SPLITS <mode> ... ends: <distance>..." in meters of view depth
#   (the last cascade ends at the shadow distance and is not printed).
# mode view:   a grid of posts on the floor seen from a raised camera; for comparing how sharp the shadows are near and far
#   with --split=manual and --split=auto (look at the --out screenshots side by side).

var _mode := "splits"
var _split := "manual"
var _out := ""
var _frames := 20
var _near := 0.05
var _far := 200.0
var _max := 100.0
var _count := 4
var _fov := 70.0
var _project_auto := false

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			_out = a.substr(6)
		elif a.begins_with("--frames="):
			_frames = int(a.substr(9))
		elif a.begins_with("--mode="):
			_mode = a.substr(7)
		elif a.begins_with("--split="):
			_split = a.substr(8)
		elif a.begins_with("--near="):
			_near = float(a.substr(7))
		elif a.begins_with("--far="):
			_far = float(a.substr(6))
		elif a.begins_with("--max="):
			_max = float(a.substr(6))
		elif a.begins_with("--count="):
			_count = int(a.substr(8))
		elif a.begins_with("--fov="):
			_fov = float(a.substr(6))
		elif a == "--project-auto":
			_project_auto = true

	if _project_auto:
		ProjectSettings.set_setting("rendering/lights_and_shadows/directional_shadow/automatic_splits", true)

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.4, 0.5, 0.7)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 0.15
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	sun.light_energy = 1.0
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = _max
	sun.directional_shadow_fade_start = 1.0
	match _count:
		1: sun.directional_shadow_mode = DirectionalLight3D.SHADOW_ORTHOGONAL
		2: sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
		_: sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	match _split:
		"auto": sun.directional_shadow_split_mode = DirectionalLight3D.SPLIT_MODE_AUTOMATIC
		"default": sun.directional_shadow_split_mode = DirectionalLight3D.SPLIT_MODE_PROJECT_DEFAULT
		_: sun.directional_shadow_split_mode = DirectionalLight3D.SPLIT_MODE_MANUAL
	sun.rotation_degrees = Vector3(-35.0, -90.0, 0.0) # shines along +x, a bit down
	add_child(sun)

	var floor_mesh := PlaneMesh.new()
	floor_mesh.size = Vector2(400, 400)
	var floor_mat := StandardMaterial3D.new()
	floor_mat.albedo_color = Color(0.8, 0.8, 0.8)
	floor_mat.roughness = 1.0
	var floor_instance := MeshInstance3D.new()
	floor_instance.mesh = floor_mesh
	floor_instance.material_override = floor_mat
	add_child(floor_instance)

	var cam := Camera3D.new()
	cam.position = Vector3(0.0, 1.7, 0.0)
	cam.rotation_degrees = Vector3(-4.0, 0.0, 0.0) # looks along -z
	cam.fov = _fov
	cam.near = _near
	cam.far = _far
	add_child(cam)

	if _mode == "view":
		cam.position = Vector3(0.0, 6.0, 8.0)
		cam.rotation_degrees = Vector3(-14.0, 0.0, 0.0)
		var box := BoxMesh.new()
		box.size = Vector3(0.4, 2.0, 0.4)
		for d in [2.0, 4.0, 7.0, 11.0, 16.0, 24.0, 34.0, 48.0, 66.0, 90.0]:
			for x in [-9.0, -4.5, 0.0, 4.5, 9.0]:
				var post := MeshInstance3D.new()
				post.mesh = box
				post.position = Vector3(x * (1.0 + d / 12.0), 1.0, -d)
				add_child(post)
	if _mode == "splits":
		# The debug colors only show where the floor is in shadow, so cover the floor to the left of the view
		# center with a roof made of 60 m tiles (a single huge tile does not shade the near cascades).
		var tile := BoxMesh.new()
		tile.size = Vector3(60.0, 0.2, 60.0)
		for k in 7:
			var roof := MeshInstance3D.new()
			roof.mesh = tile
			roof.position = Vector3(-20.0, 6.0, 30.0 - 60.0 * k)
			add_child(roof)
		get_viewport().debug_draw = Viewport.DEBUG_DRAW_PSSM_SPLITS

	for i in _frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	if _out != "":
		img.save_png(_out)

	var label := _split
	if _split == "default":
		label += "(project " + ("auto" if _project_auto else "manual") + ")"
	match _mode:
		"splits": _report_splits(img, cam, label)
	get_tree().quit()

# Screen position of the floor point straight ahead at the given depth.
func _floor_pixel(cam: Camera3D, depth: float, x := 0.0) -> Vector2i:
	var p := cam.unproject_position(Vector3(x, 0.0, -depth))
	return Vector2i(int(p.x), int(p.y))

func _classify(c: Color) -> int:
	# Debug colors: red, green, blue, yellow (mixed with white where the floor is lit by the sun).
	var mx := maxf(c.r, maxf(c.g, c.b))
	if mx < 0.02:
		return -1
	var r := c.r / mx
	var g := c.g / mx
	var b := c.b / mx
	if r > 0.9 and g > 0.9 and b < 0.7:
		return 3
	if r > 0.9 and g < 0.7 and b < 0.7:
		return 0
	if g > 0.9 and r < 0.7 and b < 0.7:
		return 1
	if b > 0.9 and r < 0.7 and g < 0.7:
		return 2
	return -1

func _report_splits(img: Image, cam: Camera3D, label: String) -> void:
	var last := -2
	var ends := PackedStringArray()
	var to_cam := cam.global_transform.affine_inverse()
	var d := 0.5
	while d < _max * 1.15:
		var point := Vector3(-3.0, 0.0, -d)
		var sp := cam.unproject_position(point)
		if sp.y >= 0 and sp.y < img.get_height() and sp.x >= 0 and sp.x < img.get_width():
			var cls := _classify(img.get_pixel(int(sp.x), int(sp.y)))
			if cls >= 0:
				if last >= 0 and cls != last:
					ends.append("%.1f" % -(to_cam * point).z)
				last = cls
		d *= 1.004
	print("SPLITS ", label, " near=", _near, " max=", _max, " count=", _count, " ends: ", " ".join(ends))
