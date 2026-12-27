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
#   --phases=move_turn,zoom,resize  phases of mode motion to run (default all)
#   --normal-bias=<n> --bias=<n>  sun shadow bias values (default: engine defaults)
#   --depths=a,b,c                world depths of the edge probes in mode motion (default 12 depths, 4 to 90 m)
#   --strip=<m>                   mode motion, phase move_turn: save a picture (--out) of the floor around the shadow edge at that depth, one row per second frame
#   --hard                        hard shadow filter (no filter noise in the measurements)
#   --blend                       turn split blending on for the manual mode
#   --out=<file.png>              save a screenshot
#   --frames=<n>                  frames to wait (default 20)
#
# mode splits: draws the cascades in colors (viewport debug draw) on a floor in the shade of a roof and prints where
#   the colors change along the view direction: "SPLITS <mode> ... ends: <distance>..." in meters of view depth
#   (the last cascade ends at the shadow distance and is not printed).
# mode view:   a grid of posts on the floor seen from a raised camera; for comparing how sharp the shadows are near and far
#   with --split=manual and --split=auto (look at the --out screenshots side by side).
# mode seam:   a long wall casts a shadow stripe along the view direction. The position of the stripe's far edge is
#   measured at many depths; a jump between neighboring depths is a visible seam between cascades. Prints
#   "SEAM <mode> ... biggest jumps (pixels): ..." (a jump above 1 pixel is visible; --blend turns split blending on for the manual mode, automatic always blends).
# mode motion: moves and turns the camera slowly, sweeps the field of view and changes the window size, 60 frames each.
#   --measure=edges (default): the same wall shadow edge is measured at 12 fixed world depths in every frame; prints how
#     far its position wanders per phase, "MOTION edges <phase> wander cm: ...  (pixels: ...)".
#   --measure=ends: the cascade colors are read in every frame (as in mode splits); prints how far every cascade end
#     moves during the phase, "MOTION ends <phase> end1 min..max ...".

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
var _measure := "edges"
var _blend := false
var _hard := false
var _depths := [4.0, 6.0, 9.0, 13.0, 18.0, 25.0, 34.0, 45.0, 58.0, 70.0, 80.0, 90.0]
var _strip_depth := 0.0
var _normal_bias := -1.0
var _bias := -1.0
var _phases := "move_turn,zoom,resize"
var _vp: SubViewport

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
		elif a.begins_with("--measure="):
			_measure = a.substr(10)
		elif a.begins_with("--phases="):
			_phases = a.substr(9)
		elif a.begins_with("--normal-bias="):
			_normal_bias = float(a.substr(14))
		elif a.begins_with("--bias="):
			_bias = float(a.substr(7))
		elif a.begins_with("--depths="):
			_depths = []
			for d in a.substr(9).split(","):
				_depths.append(float(d))
		elif a.begins_with("--strip="):
			_strip_depth = float(a.substr(8))
		elif a == "--hard":
			_hard = true
		elif a == "--blend":
			_blend = true
		elif a == "--project-auto":
			_project_auto = true

	if _hard:
		# Hard shadows have no filter noise, so the measurements show the shadow map grid only.
		RenderingServer.directional_soft_shadow_filter_set_quality(RenderingServer.SHADOW_QUALITY_HARD)
	if _project_auto:
		ProjectSettings.set_setting("rendering/lights_and_shadows/directional_shadow/automatic_splits", true)

	# Everything is rendered in a SubViewport so that its size can be changed freely.
	_vp = SubViewport.new()
	_vp.size = Vector2i(1280, 720)
	_vp.own_world_3d = true
	_vp.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(_vp)

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.4, 0.5, 0.7)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 0.15
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	_vp.add_child(we)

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
	sun.directional_shadow_blend_splits = _blend
	if _normal_bias >= 0.0:
		sun.shadow_normal_bias = _normal_bias
	if _bias >= 0.0:
		sun.shadow_bias = _bias
	sun.rotation_degrees = Vector3(-35.0, -90.0, 0.0) # shines along +x, a bit down
	_vp.add_child(sun)

	var floor_mesh := PlaneMesh.new()
	floor_mesh.size = Vector2(400, 400)
	var floor_mat := StandardMaterial3D.new()
	floor_mat.albedo_color = Color(0.8, 0.8, 0.8)
	floor_mat.roughness = 1.0
	var floor_instance := MeshInstance3D.new()
	floor_instance.mesh = floor_mesh
	floor_instance.material_override = floor_mat
	_vp.add_child(floor_instance)

	var cam := Camera3D.new()
	cam.position = Vector3(0.0, 1.7, 0.0)
	cam.rotation_degrees = Vector3(-4.0, 0.0, 0.0) # looks along -z
	cam.fov = _fov
	cam.near = _near
	cam.far = _far
	_vp.add_child(cam)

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
				_vp.add_child(post)
	var needs_roof := _mode == "splits" or (_mode == "motion" and _measure == "ends")
	if needs_roof:
		# The debug colors only show where the floor is in shadow, so cover the floor to the left of the view
		# center with a roof made of 60 m tiles (a single huge tile does not shade the near cascades).
		var tile := BoxMesh.new()
		tile.size = Vector3(60.0, 0.2, 60.0)
		for k in 7:
			for j in 3:
				var roof := MeshInstance3D.new()
				roof.mesh = tile
				roof.position = Vector3(-20.0 - 60.0 * j, 6.0, 30.0 - 60.0 * k)
				_vp.add_child(roof)
		_vp.debug_draw = Viewport.DEBUG_DRAW_PSSM_SPLITS

	var needs_wall := _mode == "seam" or (_mode == "motion" and _measure == "edges")
	if needs_wall:
		# A long wall: its shadow is a stripe along the view direction from x = 0 to about x = 4.3.
		var wall := MeshInstance3D.new()
		var wall_mesh := BoxMesh.new()
		wall_mesh.size = Vector3(0.2, 3.0, 400.0)
		wall.mesh = wall_mesh
		wall.position = Vector3(0.0, 1.5, -190.0)
		_vp.add_child(wall)
		cam.position = Vector3(8.0, 1.7, 0.0)

	for i in _frames:
		await get_tree().process_frame

	var label := _split
	if _split == "default":
		label += "(project " + ("auto" if _project_auto else "manual") + ")"
	if _mode == "motion":
		await _run_motion(cam, label)
		get_tree().quit()
		return

	var img := await _grab()
	if _out != "":
		img.save_png(_out)
	match _mode:
		"splits": print(_report_ends(img, cam, label))
		"seam": _report_seam(img, cam, label)
	get_tree().quit()

func _grab() -> Image:
	await RenderingServer.frame_post_draw
	return _vp.get_texture().get_image()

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

# Cascade ends (view depth in m) found on the floor along a screen column, from the debug colors.
func _find_ends(img: Image, cam: Camera3D) -> Array:
	var ends := []
	var to_cam := cam.global_transform.affine_inverse()
	var col := int(img.get_width() * 0.45)
	var last := -2
	for y in range(img.get_height() - 1, 0, -1):
		var cls := _classify(img.get_pixel(col, y))
		if cls < 0:
			continue
		if last >= 0 and cls != last:
			var o := cam.project_ray_origin(Vector2(col + 0.5, y + 0.5))
			var n := cam.project_ray_normal(Vector2(col + 0.5, y + 0.5))
			if n.y < -0.0001:
				var hit := o + n * (-o.y / n.y)
				ends.append(-(to_cam * hit).z)
		last = cls
	return ends

func _report_ends(img: Image, cam: Camera3D, label: String) -> String:
	var ends := _find_ends(img, cam)
	var parts := PackedStringArray()
	for e in ends:
		parts.append("%.1f" % e)
	return "SPLITS %s near=%s max=%s count=%d ends: %s" % [label, str(_near), str(_max), _count, " ".join(parts)]

# World x of the floor under a screen position.
func _floor_x(cam: Camera3D, px: float, py: float) -> float:
	var o := cam.project_ray_origin(Vector2(px, py))
	var n := cam.project_ray_normal(Vector2(px, py))
	if n.y > -0.0001:
		return NAN
	return o.x + n.x * (-o.y / n.y)

func _lum(img: Image, x: int, y: int) -> float:
	var c := img.get_pixel(x, y)
	return (c.r + c.g + c.b) / 3.0

# Position of the shadow stripe's far edge at the floor row of world depth z (z < 0): [x position, pixel width in meters],
# or an empty array when it cannot be measured there.
func _wall_edge(img: Image, cam: Camera3D, z: float) -> Array:
	var sp := cam.unproject_position(Vector3(5.0, 0.0, z))
	var row := int(sp.y)
	if row < 1 or row >= img.get_height() - 1:
		return []
	# Pixels whose floor x is between 2.5 and 6.5 m.
	var xs := []
	var vals := []
	for px in img.get_width():
		var fx := _floor_x(cam, px + 0.5, row + 0.5)
		if is_nan(fx) or fx < 2.0 or fx > 7.0:
			continue
		xs.append(fx)
		vals.append(_lum(img, px, row))
	if xs.size() < 6:
		return []
	var lo := 1.0
	var hi := 0.0
	for v in vals:
		lo = minf(lo, v)
		hi = maxf(hi, v)
	if hi - lo < 0.08:
		return []
	var mid := (lo + hi) * 0.5
	# The shadow is on the small-x side: walk from the lit side (large x) to the first pixel below mid.
	var k := vals.size() - 1
	if xs[0] > xs[k]:
		vals.reverse()
		xs.reverse()
		k = vals.size() - 1
	while k > 0 and vals[k] > mid:
		k -= 1
	if k >= vals.size() - 1 or k < 1:
		return []
	var t: float = (mid - vals[k]) / maxf(vals[k + 1] - vals[k], 0.0001)
	var pos: float = xs[k] + (xs[k + 1] - xs[k]) * t
	return [pos, absf(xs[k + 1] - xs[k])]

func _report_seam(img: Image, cam: Camera3D, label: String) -> void:
	var prev_pos := NAN
	var prev_z := 0.0
	var jumps := []
	var d := 3.0
	while d < _max * 0.97:
		var e := _wall_edge(img, cam, -d)
		if e.size() == 2:
			if not is_nan(prev_pos):
				jumps.append([absf(e[0] - prev_pos) / e[1], d, prev_z])
			prev_pos = e[0]
			prev_z = d
		d *= 1.004
	jumps.sort_custom(func(a, b): return a[0] > b[0])
	var out := PackedStringArray()
	for i in mini(4, jumps.size()):
		out.append("%.2f at %.1f m" % [jumps[i][0], jumps[i][1]])
	print("SEAM ", label, " blend=", _blend, " near=", _near, " max=", _max, " count=", _count, " biggest jumps (pixels): ", ", ".join(out))

func _run_motion(cam: Camera3D, label: String) -> void:
	var base_pos := cam.position
	var phases := _phases.split(",")
	var depths := _depths
	var strip := []
	for phase in phases:
		var series := {} # depth index (or end index) -> Array of values
		var jumps_frame := 0.0
		var prev := {}
		for f in 60:
			var t := float(f) / 59.0
			match phase:
				"move_turn":
					cam.position = base_pos + Vector3(0.0, 0.0, -3.0 * t)
					cam.rotation_degrees.y = 3.0 * t
				"zoom":
					cam.position = base_pos
					cam.rotation_degrees.y = 0.0
					cam.fov = 70.0 + 40.0 * sin(t * TAU) if t < 0.5 else 70.0 - 30.0 * sin((t - 0.5) * TAU)
				"resize":
					cam.fov = _fov
					var w := int(1280.0 - 480.0 * sin(t * PI) + 320.0 * sin(t * TAU))
					var h := int(720.0 - 120.0 * sin(t * PI * 2.0))
					_vp.size = Vector2i(w, h)
			await get_tree().process_frame
			await get_tree().process_frame
			var img := await _grab()
			if _strip_depth > 0.0 and phase == "move_turn" and f >= 20 and f < 48 and f % 2 == 0:
				# A crop of the floor around the shadow edge at world depth _strip_depth, enlarged, one row per frame.
				var sp := cam.unproject_position(Vector3(4.3, 0.0, -_strip_depth))
				var cx := clampi(int(sp.x) - 60, 0, img.get_width() - 120)
				var cy := clampi(int(sp.y) - 5, 0, img.get_height() - 10)
				var crop := img.get_region(Rect2i(cx, cy, 120, 10))
				crop.resize(480, 40, Image.INTERPOLATE_NEAREST)
				strip.append(crop)
			if _measure == "ends":
				var ends := _find_ends(img, cam)
				for i in ends.size():
					if not series.has(i):
						series[i] = []
					series[i].append(ends[i])
			else:
				for i in depths.size():
					var e := _wall_edge(img, cam, -depths[i])
					if e.size() == 2:
						if not series.has(i):
							series[i] = []
						series[i].append([e[0], e[1]])
		cam.fov = _fov
		cam.position = base_pos
		cam.rotation_degrees = Vector3(-4.0, 0.0, 0.0)
		_vp.size = Vector2i(1280, 720)
		if strip.size() > 0 and _out != "":
			var sheet := Image.create(480, 44 * strip.size(), false, Image.FORMAT_RGB8)
			for k in strip.size():
				sheet.blit_rect(strip[k], Rect2i(0, 0, 480, 40), Vector2i(0, 44 * k))
			sheet.save_png(_out)
		var parts := PackedStringArray()
		if _measure == "ends":
			for i in series.keys():
				var arr: Array = series[i]
				parts.append("end%d %.1f..%.1f (%d frames)" % [i + 1, arr.min(), arr.max(), arr.size()])
			print("MOTION ends ", label, " ", phase, " ", " ".join(parts))
		else:
			var worst_cm := 0.0
			var worst_px := 0.0
			var path_cm := 0.0
			for i in series.keys():
				var arr: Array = series[i]
				var lo := 1e9
				var hi := -1e9
				var px_sum := 0.0
				var path := 0.0
				for k in arr.size():
					lo = minf(lo, arr[k][0])
					hi = maxf(hi, arr[k][0])
					px_sum += arr[k][1]
					if k > 0:
						path += absf(arr[k][0] - arr[k - 1][0])
				var wander := (hi - lo) * 100.0
				var px := (hi - lo) / (px_sum / arr.size())
				worst_cm = maxf(worst_cm, wander)
				worst_px = maxf(worst_px, px)
				path_cm += path * 100.0
				parts.append("%d m: %.1f cm (%.1f px)" % [int(depths[i]), wander, px])
			if "--verbose" in OS.get_cmdline_user_args():
				for i in series.keys():
					var line := PackedStringArray()
					for v in series[i]:
						line.append("%.2f" % v[0])
					print("SERIES ", int(depths[i]), " m: ", " ".join(line))
			print("MOTION edges ", label, " ", phase, " worst %.1f cm (%.1f px), summed frame-to-frame movement %.0f cm; " % [worst_cm, worst_px, path_cm], " ".join(parts))
