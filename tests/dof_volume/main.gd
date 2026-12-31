extends Node3D

# Depth of field volume test. Three horizontal bands, each a black/white edge on a wall at another distance (near, focus, far).
# The width of the edge in the picture says how blurred the band is.
# Prints "DOF <case> key=value ..." lines and "RESULT PASS" or "RESULT FAIL". Any engine or script error logged while the case
# runs ends the run at once with "RESULT FAIL" and exit code 1.
#
# User arguments (after "--"):
#   --case=<name>   off          no volume: all three edges sharp
#                   physical     lens at the middle distance: the far (and near) band blur, the middle one stays sharp
#                   range        range mode with a far blur only
#                   near         range mode with a near blur only
#                   intensity    physical at intensity 0.5 blurs less than at 1.0
#                   box          a box volume the camera is outside of: no blur; then inside: blur
#                   switch       PostProcess.enabled = false takes the blur away again
#                   exposure     the camera's own (physical) exposure is kept: the sharp band is as bright as without a volume
#                   attributes   the volume changes the depth of field of a camera with its own attributes without changing them
#   edge_far     (layered) sharp square in front of a striped wall far behind it: the square keeps its edge, the wall blurs
#   edge_near    (layered) the focus on the striped wall, a square close to the camera blurs and spreads over the wall
#   highlights   (layered) a small bright sphere far behind the focus becomes an even disc of the size the blur gives, with its light
#   blades       (layered) the disc of a highlight has the shape of a 6-blade opening (corners further out than the sides), rotates, and is round again without blades
#   blades_gather (layered) blades and no highlight discs: the blur of a plain scene still works
#   --msaa          4x MSAA (the layered method is skipped with a warning in the mobile renderer then: no resolved depth)
#   --layered       use the layered method (PostProcessDepthOfField.METHOD_LAYERED) in every case
#   --out=<file>    save the last picture (png)

const WIDTH := 640
const HEIGHT := 360
const FOV := 60.0
const NEAR_DISTANCE := 2.0
const FOCUS_DISTANCE := 6.0
const FAR_DISTANCE := 30.0

var case_name := "physical"
var out_path := ""
var failed := false
var layered := false

var cam: Camera3D
var env: Environment
var walls := {} # Key: band * 2 + side.

# Catches every logged error (not warnings), so that a failing script cannot end in "RESULT PASS".
class ErrorCatcher extends Logger:
	var on_error: Callable

	func _log_error(function: String, file: String, line: int, code: String, rationale: String, _editor_notify: bool, error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		if error_type == ERROR_TYPE_WARNING:
			return # Warnings are expected in some cases (an effect that cannot run says so).
		on_error.call_deferred("%s:%d %s %s" % [file, line, code, rationale])

var _error_catcher := ErrorCatcher.new()
var _errored := false

func _on_logged_error(message: String) -> void:
	if _errored:
		return
	_errored = true
	print("RESULT FAIL script error: ", message)
	get_tree().quit(1)

func _ready() -> void:
	_error_catcher.on_error = _on_logged_error
	OS.add_logger(_error_catcher)
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--case="):
			case_name = arg.substr(7)
		elif arg == "--layered":
			layered = true
		elif arg == "--msaa":
			get_viewport().msaa_3d = Viewport.MSAA_4X
		elif arg.begins_with("--out="):
			out_path = arg.substr(6)
	get_viewport().size = Vector2i(WIDTH, HEIGHT)
	call_deferred("_run")

func _check(label: String, ok: bool, detail: String) -> void:
	print("DOF %s %s %s %s" % [case_name, label, "ok" if ok else "FAIL", detail])
	if not ok:
		failed = true

func _unshaded(color: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.albedo_color = color
	return m

# A band of the picture (0 top, 1 middle, 2 bottom) filled by a wall at the distance, black left of the centre and white right of it.
func _add_band(index: int, distance: float) -> void:
	var half_height := distance * tan(deg_to_rad(FOV * 0.5))
	var band_height := 2.0 * half_height / 3.0
	for side in 2:
		var quad := QuadMesh.new()
		quad.size = Vector2(200, band_height)
		var wall := MeshInstance3D.new()
		wall.mesh = quad
		wall.material_override = _unshaded(Color.WHITE if side == 1 else Color.BLACK)
		wall.position = Vector3(100 if side == 1 else -100, (1 - index) * band_height, -distance)
		add_child(wall)
		walls[index * 2 + side] = wall

# A wall with vertical black and white stripes of half a meter, and optionally a black square in front of it.
func _add_stripe_wall(distance: float) -> void:
	var stripes := Image.create_empty(2, 1, false, Image.FORMAT_RGB8)
	stripes.set_pixel(0, 0, Color.WHITE)
	stripes.set_pixel(1, 0, Color.BLACK)
	var quad := QuadMesh.new()
	quad.size = Vector2(200, 100)
	var wall := MeshInstance3D.new()
	wall.mesh = quad
	var m := _unshaded(Color.WHITE)
	m.albedo_texture = ImageTexture.create_from_image(stripes)
	m.texture_filter = BaseMaterial3D.TEXTURE_FILTER_NEAREST
	m.uv1_scale = Vector3(200, 1, 1)
	wall.material_override = m
	wall.position = Vector3(0, 0, -distance)
	add_child(wall)

func _add_square(distance: float, size: float) -> void:
	var quad := QuadMesh.new()
	quad.size = Vector2(size, size)
	var square := MeshInstance3D.new()
	square.mesh = quad
	square.material_override = _unshaded(Color.BLACK)
	square.position = Vector3(0, 0, -distance)
	add_child(square)

# A small bright sphere (emissive, so it is a highlight above 1) far behind the focus, on black.
func _add_highlight(distance: float, radius: float, energy: float) -> void:
	var sphere := SphereMesh.new()
	sphere.radius = radius
	sphere.height = radius * 2.0
	var m := StandardMaterial3D.new()
	m.albedo_color = Color.BLACK
	m.emission_enabled = true
	m.emission = Color.WHITE
	m.emission_energy_multiplier = energy
	var mesh := MeshInstance3D.new()
	mesh.mesh = sphere
	mesh.material_override = m
	mesh.position = Vector3(0, 0, -distance)
	add_child(mesh)

# How far from the center the disc reaches in a direction and its opposite (degrees, counter clockwise from the right, averaged so
# that a disc a pixel off the middle does not matter): the last step where the value is more than a fifth of p_plateau.
func _extent(img: Image, angle_degrees: float, p_plateau: float) -> float:
	return 0.5 * (_extent_one_way(img, angle_degrees, p_plateau) + _extent_one_way(img, angle_degrees + 180.0, p_plateau))

func _extent_one_way(img: Image, angle_degrees: float, p_plateau: float) -> float:
	var cx := WIDTH * 0.5
	var cy := HEIGHT * 0.5
	var last := 0.0
	var t := 0.0
	while t < 60.0:
		var x := int(round(cx + cos(deg_to_rad(angle_degrees)) * t))
		var y := int(round(cy - sin(deg_to_rad(angle_degrees)) * t))
		if x >= 0 and x < WIDTH and y >= 0 and y < HEIGHT and _luma(img, x, y) > 0.2 * p_plateau:
			last = t
		t += 0.5
	return last

func _plateau(img: Image) -> float:
	var sum := 0.0
	var count := 0
	for y in range(HEIGHT / 2 - 6, HEIGHT / 2 + 7):
		for x in range(WIDTH / 2 - 6, WIDTH / 2 + 7):
			sum += _luma(img, x, y)
			count += 1
	return sum / float(count)

func _highlight_override() -> PostProcessDepthOfField:
	# A far blur of about 17 pixels from 15 m on (0.8 of the 64 pixels of a 1920 pixel wide image, at this width).
	var o := _make_override(PostProcessDepthOfField.MODE_RANGE)
	o.far_enabled = true
	o.far_distance = 10.0
	o.far_transition = 5.0
	o.blur_amount = 0.8
	o.max_blur_radius = 0.05
	o.quality = PostProcessDepthOfField.QUALITY_ULTRA
	if _is_mobile():
		# The mobile renderer keeps the colour in a buffer that holds up to about 1 (2 at most): the sphere is cut off there, so
		# its light is a fraction of what the other renderer has. Make it up with the factor on the discs.
		o.highlight_intensity = 16.0
	return o

func _is_mobile() -> bool:
	return RenderingServer.get_current_rendering_method() == "mobile"

# Average value in a row between two columns.
func _mean(img: Image, row: int, from_x: int, to_x: int) -> float:
	var sum := 0.0
	for x in range(from_x, to_x):
		sum += _luma(img, x, row)
	return sum / float(to_x - from_x)

# Brightest minus darkest value in a row between two columns.
func _contrast(img: Image, row: int, from_x: int, to_x: int) -> float:
	var lo := 1.0
	var hi := 0.0
	for x in range(from_x, to_x):
		var v := _luma(img, x, row)
		lo = minf(lo, v)
		hi = maxf(hi, v)
	return hi - lo

func _setup_scene() -> void:
	env = Environment.new()
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	cam = Camera3D.new()
	cam.fov = FOV
	cam.current = true
	add_child(cam)
	if case_name.begins_with("edge_") or case_name == "highlights" or case_name == "blades":
		return
	_add_band(0, NEAR_DISTANCE)
	_add_band(1, FOCUS_DISTANCE)
	_add_band(2, FAR_DISTANCE)

func _make_override(mode: int) -> PostProcessDepthOfField:
	var o := PostProcessDepthOfField.new()
	o.mode = mode
	if layered:
		o.method = PostProcessDepthOfField.METHOD_LAYERED
	return o

func _add_volume(o: PostProcessDepthOfField, global := true) -> PostProcessVolume3D:
	var profile := PostProcessProfile.new()
	profile.add_override(o)
	var volume := PostProcessVolume3D.new()
	volume.global = global
	volume.profile = profile
	add_child(volume)
	return volume

func _frames(count: int) -> void:
	for i in count:
		await get_tree().process_frame

func _grab() -> Image:
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()

func _luma(img: Image, x: int, y: int) -> float:
	return img.get_pixel(x, y).srgb_to_linear().r

# Width in pixels of the edge in the middle of a band (pixels between black and white).
func _edge_width(img: Image, index: int) -> int:
	var row := int(HEIGHT * (index + 0.5) / 3.0)
	var count := 0
	for x in range(8, WIDTH - 8):
		var v := _luma(img, x, row)
		if v > 0.03 and v < 0.97:
			count += 1
	return count

func _widths(img: Image) -> Array[int]:
	return [_edge_width(img, 0), _edge_width(img, 1), _edge_width(img, 2)]

func _physical_override() -> PostProcessDepthOfField:
	var o := _make_override(PostProcessDepthOfField.MODE_PHYSICAL)
	o.focus_distance = FOCUS_DISTANCE
	o.focal_length = 85.0
	o.aperture = 1.4
	return o

func _run() -> void:
	_setup_scene()
	var out := {}
	match case_name:
		"off":
			await _frames(5)
			var img := await _grab()
			var w := _widths(img)
			_check("sharp", w[0] <= 2 and w[1] <= 2 and w[2] <= 2, "widths=%s" % [w])
			_save(img)
		"physical":
			_add_volume(_physical_override())
			await _frames(5)
			var img := await _grab()
			var w := _widths(img)
			if layered and RenderingServer.get_current_rendering_method() == "mobile" and get_viewport().msaa_3d != Viewport.MSAA_DISABLED:
				_check("skipped_without_depth", w[0] <= 2 and w[1] <= 2 and w[2] <= 2, "widths=%s (no resolved depth with MSAA in the mobile renderer)" % [w])
			else:
				_check("far_blurred", w[2] >= 6, "far=%d" % w[2])
				_check("near_blurred", w[0] >= 6, "near=%d" % w[0])
				_check("focus_sharp", w[1] <= 2, "focus=%d" % w[1])
			_save(img)
		"range":
			var o := _make_override(PostProcessDepthOfField.MODE_RANGE)
			o.far_enabled = true
			o.far_distance = 10.0
			o.far_transition = 10.0
			o.blur_amount = 0.2
			_add_volume(o)
			await _frames(5)
			var img := await _grab()
			var w := _widths(img)
			_check("far_blurred", w[2] >= 6, "far=%d" % w[2])
			_check("others_sharp", w[0] <= 2 and w[1] <= 2, "near=%d focus=%d" % [w[0], w[1]])
			_save(img)
		"near":
			var o := _make_override(PostProcessDepthOfField.MODE_RANGE)
			o.far_enabled = false
			o.near_enabled = true
			o.near_distance = 4.0
			o.near_transition = 2.0
			o.blur_amount = 0.2
			_add_volume(o)
			await _frames(5)
			var img := await _grab()
			var w := _widths(img)
			_check("near_blurred", w[0] >= 6, "near=%d" % w[0])
			_check("others_sharp", w[1] <= 2 and w[2] <= 2, "focus=%d far=%d" % [w[1], w[2]])
			_save(img)
		"intensity":
			var o := _physical_override()
			_add_volume(o)
			await _frames(5)
			var full := _widths(await _grab())[2]
			o.intensity = 0.5
			await _frames(5)
			var half := _widths(await _grab())[2]
			o.intensity = 0.0
			await _frames(5)
			var none := _widths(await _grab())[2]
			_check("scales", full > half and half > none and none <= 2, "full=%d half=%d none=%d" % [full, half, none])
		"box":
			var volume := _add_volume(_physical_override(), false)
			volume.size = Vector3(4, 4, 4)
			volume.blend_distance = 0.0
			volume.position = Vector3(100, 0, 0)
			await _frames(5)
			var outside := _widths(await _grab())[2]
			volume.position = Vector3.ZERO # The camera is inside now.
			await _frames(5)
			var inside := _widths(await _grab())[2]
			_check("box", outside <= 2 and inside >= 6, "outside=%d inside=%d" % [outside, inside])
		"switch":
			_add_volume(_physical_override())
			await _frames(5)
			var on := _widths(await _grab())[2]
			PostProcess.enabled = false
			await _frames(5)
			var off := _widths(await _grab())[2]
			PostProcess.enabled = true
			await _frames(5)
			var again := _widths(await _grab())[2]
			_check("switch", on >= 6 and off <= 2 and again >= 6, "on=%d off=%d again=%d" % [on, off, again])
		"exposure":
			var attributes := CameraAttributesPractical.new()
			attributes.exposure_multiplier = 0.3
			cam.attributes = attributes
			# The exposure scales light and emission, not unshaded surfaces: the white side of the middle band glows instead.
			var glow := StandardMaterial3D.new()
			glow.albedo_color = Color.BLACK
			glow.emission_enabled = true
			glow.emission = Color.WHITE
			glow.emission_energy_multiplier = 1.0
			walls[3].material_override = glow
			await _frames(5)
			var before := await _grab()
			var white_before := _luma(before, WIDTH - 20, int(HEIGHT * 1.5 / 3.0))
			_add_volume(_physical_override())
			await _frames(5)
			var after := await _grab()
			var white_after := _luma(after, WIDTH - 20, int(HEIGHT * 1.5 / 3.0))
			_check("exposure", white_before < 0.9 and absf(white_before - white_after) < 0.005 and _edge_width(after, 2) >= 6, "before=%.3f after=%.3f far=%d" % [white_before, white_after, _edge_width(after, 2)])
		"attributes":
			var attributes := CameraAttributesPractical.new()
			attributes.dof_blur_far_enabled = false
			cam.attributes = attributes
			var volume := _add_volume(_physical_override())
			await _frames(5)
			var with_volume := _widths(await _grab())[2]
			volume.queue_free()
			await _frames(5)
			var removed := _widths(await _grab())[2]
			_check("attributes", with_volume >= 6 and removed <= 2 and not attributes.dof_blur_far_enabled and cam.attributes == attributes, "with=%d removed=%d" % [with_volume, removed])
		"edge_far":
			# The square is in focus (6 m, 2.5 m wide = about 160 px), the wall is 30 m away and blurs.
			_add_stripe_wall(FAR_DISTANCE)
			_add_square(FOCUS_DISTANCE, 2.5)
			_add_volume(_physical_override())
			await _frames(5)
			var img := await _grab()
			var half_px := 0.5 * 2.5 / (FOCUS_DISTANCE * tan(deg_to_rad(FOV * 0.5))) * (HEIGHT * 0.5)
			var inside := _luma(img, WIDTH / 2 + int(half_px) - 3, HEIGHT / 2)
			var wall_contrast := _contrast(img, HEIGHT / 2, int(WIDTH * 0.5 + half_px + 20), WIDTH - 8)
			_check("square_sharp", inside < 0.02 and _luma(img, WIDTH / 2 + int(half_px) + 2, HEIGHT / 2) > 0.0, "inside=%.3f half=%.1f" % [inside, half_px])
			_check("wall_blurred", wall_contrast < 0.5, "contrast=%.3f (sharp is 1.0)" % wall_contrast)
			_save(img)
		"edge_near":
			# The focus is on the wall (30 m), the square at 3 m blurs and spreads over the wall around it.
			_add_stripe_wall(FAR_DISTANCE)
			_add_square(3.0, 1.2)
			var o := _physical_override()
			o.focus_distance = FAR_DISTANCE
			_add_volume(o)
			await _frames(5)
			var img := await _grab()
			var half_px := 0.5 * 1.2 / (3.0 * tan(deg_to_rad(FOV * 0.5))) * (HEIGHT * 0.5)
			var center := _luma(img, WIDTH / 2, HEIGHT / 2)
			var far_contrast := _contrast(img, HEIGHT / 2, int(WIDTH * 0.5 + half_px + 90), WIDTH - 8)
			# The wall averages 0.5 (half white, half black); the blurred square takes some of it away right next to its border.
			var near_mean := _mean(img, HEIGHT / 2, int(WIDTH * 0.5 + half_px + 2), int(WIDTH * 0.5 + half_px + 11))
			var far_mean := _mean(img, HEIGHT / 2, int(WIDTH * 0.5 + half_px + 90), int(WIDTH * 0.5 + half_px + 99))
			_check("square_dark", center < 0.02, "center=%.3f" % center)
			_check("wall_sharp_far_away", far_contrast > 0.9, "contrast=%.3f" % far_contrast)
			_check("spreads_over_wall", near_mean < far_mean - 0.05, "next_to_square=%.3f far_away=%.3f half=%.1f" % [near_mean, far_mean, half_px])
			_save(img)
		"highlights":
			_add_highlight(FAR_DISTANCE, 0.1, 30.0)
			_add_volume(_highlight_override())
			await _frames(5)
			var img := await _grab()
			var plateau := _plateau(img)
			var radius := _extent(img, 0.0, plateau)
			var radius_up := _extent(img, 90.0, plateau)
			# Inside the disc the light is even, outside there is none.
			var lowest := 1.0
			for a in 12:
				var e := 0.6 * radius
				lowest = minf(lowest, _luma(img, int(WIDTH * 0.5 + cos(a * TAU / 12.0) * e), int(HEIGHT * 0.5 - sin(a * TAU / 12.0) * e)))
			var outside := _luma(img, int(WIDTH * 0.5 + radius * 1.4), HEIGHT / 2)
			var total := 0.0
			for y in HEIGHT:
				for x in WIDTH:
					total += _luma(img, x, y)
			_check("disc_size", radius > 13.0 and radius < 22.0 and absf(radius - radius_up) < 2.5, "radius=%.1f up=%.1f (17 expected)" % [radius, radius_up])
			_check("disc_even", plateau > 0.02 and lowest > 0.6 * plateau, "plateau=%.3f lowest=%.3f" % [plateau, lowest])
			_check("disc_edge", outside < 0.1 * plateau, "outside=%.4f" % outside)
			# The light of the sphere (30 x about 3 pixels) is spread, not lost or made up.
			if not _is_mobile():
				_check("disc_light", total > 40.0 and total < 200.0, "total=%.1f (about 90 expected)" % total)
			_save(img)
		"blades":
			_add_highlight(FAR_DISTANCE, 0.1, 30.0)
			var o := _highlight_override()
			o.blade_count = 6
			_add_volume(o)
			await _frames(5)
			var img := await _grab()
			var plateau := _plateau(img)
			# The corners of a hexagon are at 0 degrees (and every 60), the middle of its sides at 30.
			var corner := _extent(img, 0.0, plateau)
			var side := _extent(img, 30.0, plateau)
			_check("hexagon", corner / side > 1.06 and corner / side < 1.25, "corner=%.1f side=%.1f ratio=%.2f (1.15 expected)" % [corner, side, corner / side])
			_save(img)
			o.blade_rotation = 30.0
			await _frames(5)
			var turned := await _grab()
			var plateau2 := _plateau(turned)
			var corner2 := _extent(turned, 0.0, plateau2)
			var side2 := _extent(turned, 30.0, plateau2)
			_check("rotated", side2 / corner2 > 1.06 and side2 / corner2 < 1.25, "corner=%.1f side=%.1f ratio=%.2f" % [side2, corner2, side2 / corner2])
			o.blade_rotation = 0.0
			o.blade_count = 0
			await _frames(5)
			var round_img := await _grab()
			var plateau3 := _plateau(round_img)
			var r0 := _extent(round_img, 0.0, plateau3)
			var r30 := _extent(round_img, 30.0, plateau3)
			_check("round_again", absf(r0 - r30) < 1.6, "r0=%.1f r30=%.1f" % [r0, r30])
			# The same light in the same area: the hexagon is not brighter or dimmer than the circle.
			_check("same_light", absf(plateau - plateau3) < 0.3 * plateau3, "hexagon=%.3f circle=%.3f" % [plateau, plateau3])
		"blades_gather":
			var o := _physical_override()
			o.blade_count = 8
			o.blade_curvature = 0.3
			o.highlight_discs = false
			o.quality = PostProcessDepthOfField.QUALITY_ULTRA
			_add_volume(o)
			await _frames(5)
			var img := await _grab()
			var w := _widths(img)
			_check("far_blurred", w[2] >= 6, "far=%d" % w[2])
			_check("near_blurred", w[0] >= 6, "near=%d" % w[0])
			_check("focus_sharp", w[1] <= 2, "focus=%d" % w[1])
			_save(img)
		_:
			_check("case", false, "unknown case")

	print("RESULT %s" % ("FAIL" if failed else "PASS"))
	get_tree().quit(1 if failed else 0)

func _save(img: Image) -> void:
	if out_path != "":
		img.save_png(out_path)
