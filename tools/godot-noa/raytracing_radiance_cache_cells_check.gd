# Radiance cache stage 2: how many cells of the floor are empty in the debug_radiance view.
# Needs rendering/pathtracing/radiance_cache/enabled and debug_radiance on. The debug view shows the cell average of the last
# frame, dark magenta (0.2, 0, 0.2) where the cell holds nothing. The script renders a matte floor in path tracing, then
# counts the floor pixels that are magenta (nothing was written for the cell) or cyan (all probed slots belong to other
# cells), over several frames, per band of distance (near, middle, far third of the floor in the picture),
# and prints the share per band. Args: --frames= (default 8), --cam=x,z (camera position on the floor, default 0.13,0.21).
# Expected: after the first frames no band has more than a few percent of magenta pixels (cells at the very edge of the
# picture can stay empty). A checkerboard shows as 25 to 50 percent.
#
# godot --rendering-driver vulkan --path <project with the two settings> -s raytracing_radiance_cache_cells_check.gd
extends SceneTree

var _cam: Camera3D
var _frame := 0
var _ready_frames := 0
var _frames := 8
var _bands := [0, 0, 0]
var _lost := [0, 0, 0]
var _totals := [0, 0, 0]

func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--frames="):
			_frames = int(a.substr(9))
	root.size = Vector2i(320, 180)
	var floor_mi := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(60, 60)
	floor_mi.mesh = plane
	var fm := StandardMaterial3D.new()
	fm.albedo_color = Color(0.7, 0.7, 0.7)
	fm.roughness = 1.0
	floor_mi.material_override = fm
	root.add_child(floor_mi)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-55, 30, 0)
	root.add_child(sun)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.1, 0.1, 0.12)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.3, 0.3, 0.3)
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	_cam = Camera3D.new()
	_cam.fov = 70.0
	root.add_child(_cam)
	var pos := Vector3(0.13, 1.5, 0.21)
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--cam="):
			pos = Vector3(float(a.substr(6).split(",")[0]), 1.5, float(a.substr(6).split(",")[1]))
	_cam.look_at_from_position(pos, pos + Vector3(0.17, -1.5, -6.2))
	RenderingServer.set_raytracing_mode(2)

func _process(_d: float) -> bool:
	var ready := RenderingServer.get_rendering_not_ready_reasons() == 0 and RenderingServer.get_raytracing_pending_shader_count() == 0
	_ready_frames = _ready_frames + 1 if ready else 0
	if _ready_frames < 10:
		return false
	_frame += 1
	if _frame < 10:
		return false
	var img := root.get_texture().get_image()
	var h := img.get_height()
	var w := img.get_width()
	# The floor fills the lower part of the picture, below the horizon.
	var top := int(h * 0.5) + 4
	var band_h := (h - top) / 3
	for y in range(top, h):
		var band := mini((y - top) / maxi(band_h, 1), 2)
		for x in range(w):
			var c := img.get_pixel(x, y)
			_totals[2 - band] += 1
			# Dark magenta (0.2, 0, 0.2) after the tone mapper: r and b about equal and well above g. Grey floor has g about r.
			if c.r > 0.3 and c.b > 0.3 and c.g < 0.6 * c.r and absf(c.r - c.b) < 0.15:
				_bands[2 - band] += 1
			# Dark cyan (0, 0.2, 0.2): the cell lost its slot to other cells (hash collisions), not "nothing written".
			elif c.g > 0.3 and c.b > 0.3 and c.r < 0.6 * c.g and absf(c.g - c.b) < 0.15:
				_lost[2 - band] += 1
	if _frame >= 10 + _frames:
		var names := ["near", "middle", "far"]
		var worst := 0.0
		for i in 3:
			var share := float(_bands[i]) / float(maxi(_totals[i], 1))
			worst = maxf(worst, share)
			var lost_share := float(_lost[i]) / float(maxi(_totals[i], 1))
			worst = maxf(worst, lost_share)
			print("%-6s magenta (nothing written) %.4f (%d of %d floor pixels), cyan (slots taken by other cells) %.4f" % [names[i], share, _bands[i], _totals[i], lost_share])
		img.save_png("/tmp/rc_cells.png")
		print("PASS" if worst < 0.05 else "FAIL: more than 5 percent of the floor shows empty cells")
		quit(0 if worst < 0.05 else 1)
	return false
