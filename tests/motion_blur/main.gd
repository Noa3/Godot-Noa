extends Node3D

# Motion blur test. Everything is unshaded black and white, so the blur can be measured on the picture.
# Prints "MB <case> key=value ..." lines and "RESULT PASS" or "RESULT FAIL". Any engine or script error logged while the case runs
# (a GDScript error aborts the case) ends the run at once with "RESULT FAIL" and exit code 1.
#
# User arguments (after "--"):
#   --case=<name>   static    no movement: the picture must not change (width 0)
#                   off       moving camera with PostProcess.motion_blur_enabled = false: no blur
#                   pan       camera moves sideways past a black/white edge: blur as long as the shutter says
#                   sky       camera turns in front of a striped panorama sky: the sky blurs too
#                   object    a small square moves diagonally with a still camera: streak in the direction of the movement
#                   skinned   the same with a skinned mesh whose bone moves
#                   cut       the camera jumps to another place: the first image after the jump is not blurred
#                   cutapi    the same jump announced with PostProcess.reset_motion_blur()
#                   edge      a still object in front of a moving background keeps a sharp edge
#                   camonly   object_motion = false: the moving square is not blurred, the camera's movement is
#   --taa           turn temporal anti-aliasing on (blur is then added after it)
#   --samples=<n>   quality: 1 low ... 4 ultra (default 2)
#   --shutter=<deg> shutter angle (default 180)
#   --msaa          4x MSAA
#   --fsr2          FSR 2 upscaling from half size (blur must be applied to the upscaled image)
#   --bilinear      bilinear 3D scaling from half size
#   --noblur        PostProcess.motion_blur_enabled = false (to look at a scene without the effect)
#   --out=<file>    save the last picture (png)

const WIDTH := 640
const HEIGHT := 360
const FOV := 60.0
const WALL_DISTANCE := 6.0
const PIXELS_PER_METER := (HEIGHT * 0.5) / tan(deg_to_rad(FOV * 0.5)) / WALL_DISTANCE # At the wall.

var case_name := "pan"
var shutter := 180.0
var quality := 2
var use_taa := false
var out_path := ""
var failed := false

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

var cam: Camera3D
var env: Environment
var profile_override: PostProcessMotionBlur
var mover: Node3D
var skeleton: Skeleton3D

func _ready() -> void:
	_error_catcher.on_error = _on_logged_error
	OS.add_logger(_error_catcher)
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--case="):
			case_name = arg.substr(7)
		elif arg == "--taa":
			use_taa = true
		elif arg.begins_with("--samples="):
			quality = int(arg.substr(10))
		elif arg.begins_with("--shutter="):
			shutter = float(arg.substr(10))
		elif arg.begins_with("--out="):
			out_path = arg.substr(6)
		elif arg == "--msaa":
			get_viewport().msaa_3d = Viewport.MSAA_4X
		elif arg == "--fsr2":
			get_viewport().scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR2
			get_viewport().scaling_3d_scale = 0.5
		elif arg == "--bilinear":
			get_viewport().scaling_3d_mode = Viewport.SCALING_3D_MODE_BILINEAR
			get_viewport().scaling_3d_scale = 0.5
		elif arg == "--noblur":
			PostProcess.motion_blur_enabled = false
	get_viewport().size = Vector2i(WIDTH, HEIGHT)
	get_viewport().use_taa = use_taa
	call_deferred("_run")

func _check(label: String, ok: bool, detail: String) -> void:
	print("MB %s %s %s %s" % [case_name, label, "ok" if ok else "FAIL", detail])
	if not ok:
		failed = true

func _unshaded(color: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.albedo_color = color
	return m

# A wall (facing the camera) that is black left of x = edge_x and white right of it.
func _add_edge_wall(edge_x: float, distance: float = WALL_DISTANCE) -> void:
	for side in 2:
		var quad := QuadMesh.new()
		quad.size = Vector2(60, 30)
		var wall := MeshInstance3D.new()
		wall.mesh = quad
		wall.material_override = _unshaded(Color.WHITE if side == 1 else Color.BLACK)
		wall.position = Vector3(edge_x + (30 if side == 1 else -30), 0, -distance)
		add_child(wall)

func _setup_environment(sky: bool) -> void:
	env = Environment.new()
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	if sky:
		var stripes := Image.create_empty(64, 8, false, Image.FORMAT_RGB8)
		for x in 64:
			for y in 8:
				stripes.set_pixel(x, y, Color.WHITE if (x / 4) % 2 == 0 else Color.BLACK)
		var panorama := PanoramaSkyMaterial.new()
		panorama.panorama = ImageTexture.create_from_image(stripes)
		var sky_res := Sky.new()
		sky_res.sky_material = panorama
		env.background_mode = Environment.BG_SKY
		env.sky = sky_res
	else:
		env.background_mode = Environment.BG_COLOR
		env.background_color = Color(0, 0, 0)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

func _add_blur_volume(camera_motion := true, object_motion := true) -> void:
	profile_override = PostProcessMotionBlur.new()
	profile_override.shutter_angle = shutter
	profile_override.quality = quality
	profile_override.camera_motion = camera_motion
	profile_override.object_motion = object_motion
	var profile := PostProcessProfile.new()
	profile.add_override(profile_override)
	var volume := PostProcessVolume3D.new()
	volume.global = true
	volume.profile = profile
	add_child(volume)

func _frame() -> void:
	await get_tree().process_frame

func _grab() -> Image:
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()

func _luma(img: Image, x: int, y: int) -> float:
	return img.get_pixel(x, y).srgb_to_linear().r

# Number of pixels in a row whose brightness is between the two ends (the width of a blurred edge).
func _edge_width(img: Image, row: int) -> int:
	var count := 0
	for x in range(8, WIDTH - 8):
		var v := _luma(img, x, row)
		if v > 0.03 and v < 0.97:
			count += 1
	return count

func _max_difference(a: Image, b: Image) -> float:
	var worst := 0.0
	for y in range(0, HEIGHT, 3):
		for x in range(0, WIDTH, 3):
			worst = maxf(worst, absf(_luma(a, x, y) - _luma(b, x, y)))
	return worst

# Orientation (degrees, -90..90, y pointing down like the picture) and size of a bright blob from its second moments.
func _blob_shape(img: Image) -> Dictionary:
	var sum := 0.0
	var mx := 0.0
	var my := 0.0
	for y in HEIGHT:
		for x in WIDTH:
			var v := _luma(img, x, y)
			sum += v
			mx += v * x
			my += v * y
	mx /= maxf(sum, 0.0001)
	my /= maxf(sum, 0.0001)
	var cxx := 0.0
	var cyy := 0.0
	var cxy := 0.0
	for y in HEIGHT:
		for x in WIDTH:
			var v := _luma(img, x, y)
			cxx += v * (x - mx) * (x - mx)
			cyy += v * (y - my) * (y - my)
			cxy += v * (x - mx) * (y - my)
	cxx /= maxf(sum, 0.0001)
	cyy /= maxf(sum, 0.0001)
	cxy /= maxf(sum, 0.0001)
	return {"angle": rad_to_deg(0.5 * atan2(2.0 * cxy, cxx - cyy)), "sum": sum, "sx": sqrt(cxx), "sy": sqrt(cyy), "mx": mx, "my": my}

# Only Forward+ has motion vectors for objects; the mobile renderer blurs the camera's movement only.
# The mobile renderer cannot hand the depth buffer to an effect when MSAA is on: no blur at all, and no error.
func _depth_unavailable() -> bool:
	return RenderingServer.get_current_rendering_method() == "mobile" and get_viewport().msaa_3d != Viewport.MSAA_DISABLED

func _has_object_motion() -> bool:
	return RenderingServer.get_current_rendering_method() == "forward_plus"

func _run() -> void:
	cam = Camera3D.new()
	cam.fov = FOV
	cam.far = 200.0
	add_child(cam)
	cam.current = true
	var step := 0.4 # Meters per frame. At the wall that is about 21 pixels.
	var warmup := 20
	var expected := step * PIXELS_PER_METER * (shutter / 360.0)

	match case_name:
		"static":
			_setup_environment(false)
			_add_edge_wall(0.0)
			_add_blur_volume()
			for i in 12:
				await _frame()
			var img := await _grab()
			_check("width", _edge_width(img, HEIGHT / 2) <= 2, "width=%d" % _edge_width(img, HEIGHT / 2))
		"off", "pan":
			_setup_environment(false)
			_add_edge_wall(0.0)
			_add_blur_volume()
			if case_name == "off":
				PostProcess.motion_blur_enabled = false
			cam.position = Vector3(-step * warmup, 0, 0)
			for i in warmup:
				await _frame()
				cam.position.x += step
			var img := await _grab()
			var width := _edge_width(img, HEIGHT / 2)
			if out_path != "":
				img.save_png(out_path)
			if case_name == "off":
				_check("width", width <= 2, "width=%d" % width)
			elif _depth_unavailable():
				_check("skipped_without_depth", width <= 2, "width=%d (no resolved depth with MSAA in the mobile renderer)" % width)
			else:
				# The kernel reaches about the whole blur length; allow a wide margin for the tails and the 3 percent limits.
				_check("width", width >= expected * 0.6 and width <= expected * 1.25 + 2.0, "width=%d expected=%.1f" % [width, expected])
		"sky":
			_setup_environment(true)
			_add_blur_volume()
			var turn := deg_to_rad(2.0)
			for i in warmup:
				await _frame()
				cam.rotate_y(turn)
			var img := await _grab()
			if out_path != "":
				img.save_png(out_path)
			# The stripes of the sky have hard edges; blurred, every edge in the row gets a transition of a few pixels.
			var width := _edge_width(img, 40)
			_check("sky_width", width >= 8, "width=%d" % width)
		"object", "camonly":
			_setup_environment(false)
			_add_blur_volume(true, case_name == "object")
			mover = MeshInstance3D.new()
			var quad := QuadMesh.new()
			quad.size = Vector2(0.12, 0.12) # About 6 pixels.
			mover.mesh = quad
			mover.material_override = _unshaded(Color.WHITE)
			mover.position = Vector3(-2.4, -1.2, -WALL_DISTANCE)
			add_child(mover)
			var move := Vector3(24.0, 12.0, 0.0) / PIXELS_PER_METER # Pixels per frame: 24 right, 12 up.
			move.y = absf(move.y)
			for i in 10:
				await _frame()
				mover.position += move
			var img := await _grab()
			if out_path != "":
				img.save_png(out_path)
			var shape := _blob_shape(img)
			if case_name == "object" and not _has_object_motion():
				_check("object_sharp_without_vectors", shape.sx < 3.0 and shape.sy < 3.0, "sx=%.1f sy=%.1f" % [shape.sx, shape.sy])
			elif case_name == "object":
				# Right and up on the screen is a negative y slope: about -26.6 degrees. A blurred square is 6 + about 12 pixels wide.
				_check("angle", absf(shape.angle - (-26.6)) < 8.0, "angle=%.1f sx=%.1f sy=%.1f" % [shape.angle, shape.sx, shape.sy])
				_check("streak", shape.sx > 3.5, "sx=%.1f" % shape.sx)
			else:
				_check("camonly_sharp", shape.sx < 3.0 and shape.sy < 3.0, "sx=%.1f sy=%.1f" % [shape.sx, shape.sy])
		"skinned":
			_setup_environment(false)
			_add_blur_volume()
			skeleton = Skeleton3D.new()
			skeleton.add_bone("root")
			skeleton.add_bone("moving")
			skeleton.set_bone_parent(1, 0)
			skeleton.set_bone_rest(0, Transform3D.IDENTITY)
			skeleton.set_bone_rest(1, Transform3D.IDENTITY)
			add_child(skeleton)
			var st := SurfaceTool.new()
			st.begin(Mesh.PRIMITIVE_TRIANGLES)
			var corners := [Vector3(-0.06, -0.06, 0), Vector3(0.06, -0.06, 0), Vector3(0.06, 0.06, 0), Vector3(-0.06, 0.06, 0)]
			for tri in [[0, 1, 2], [0, 2, 3]]:
				for index in tri:
					st.set_bones(PackedInt32Array([1, 0, 0, 0]))
					st.set_weights(PackedFloat32Array([1, 0, 0, 0]))
					st.add_vertex(corners[index])
			var mesh_instance := MeshInstance3D.new()
			mesh_instance.mesh = st.commit()
			var skinned_material := _unshaded(Color.WHITE)
			skinned_material.cull_mode = BaseMaterial3D.CULL_DISABLED # Godot's front faces run clockwise; this quad does not.
			mesh_instance.material_override = skinned_material
			skeleton.add_child(mesh_instance)
			mesh_instance.skeleton = mesh_instance.get_path_to(skeleton)
			var skin := Skin.new()
			skin.add_bind(0, Transform3D.IDENTITY)
			skin.add_bind(1, Transform3D.IDENTITY)
			mesh_instance.skin = skin
			skeleton.position = Vector3(-2.4, -1.0, -WALL_DISTANCE)
			var bone_move := Vector3(24.0 / PIXELS_PER_METER, 0, 0)
			var offset := Vector3.ZERO
			for i in 10:
				await _frame()
				offset += bone_move
				skeleton.set_bone_pose_position(1, offset)
			var img := await _grab()
			if out_path != "":
				img.save_png(out_path)
			var shape := _blob_shape(img)
			if _has_object_motion():
				_check("skinned_streak", shape.sx > 3.5 and shape.sx > shape.sy * 1.5, "sx=%.1f sy=%.1f sum=%.0f" % [shape.sx, shape.sy, shape.sum])
			else:
				_check("skinned_sharp_without_vectors", shape.sx < 3.0, "sx=%.1f sy=%.1f" % [shape.sx, shape.sy])
		"cut", "cutapi":
			_setup_environment(false)
			_add_edge_wall(0.0)
			_add_edge_wall(200.0)
			_add_blur_volume()
			cam.position = Vector3(-step * warmup, 0, 0)
			for i in warmup:
				await _frame()
				cam.position.x += step
			# The jump: another camera becomes current, next to the second edge. The renderer's "previous frame" is then
			# the old camera's, which is seen without any call (cutapi: the same camera jumps and the game says so).
			if case_name == "cut":
				var cam2 := Camera3D.new()
				cam2.fov = FOV
				cam2.far = 200.0
				add_child(cam2)
				cam2.position = Vector3(200.0, 0, 0)
				cam2.current = true
				cam = cam2
			else:
				cam.position.x = 200.0
				PostProcess.reset_motion_blur()
			var img := await _grab()
			var width := _edge_width(img, HEIGHT / 2)
			_check("cut_width", width <= 3, "width=%d (a blur here would be %.1f)" % [width, expected])
			# And blur starts again after it.
			for i in 4:
				await _frame()
				cam.position.x += step
			var img2 := await _grab()
			var width2 := _edge_width(img2, HEIGHT / 2)
			_check("after_cut_width", width2 >= expected * 0.6, "width=%d expected=%.1f" % [width2, expected])
		"edge":
			_setup_environment(false)
			# A still camera sees a moving white wall (behind) and a still black square in front of it.
			var back := MeshInstance3D.new()
			var back_quad := QuadMesh.new()
			back_quad.size = Vector2(40, 20)
			back.mesh = back_quad
			var stripes := Image.create_empty(2, 1, false, Image.FORMAT_RGB8)
			stripes.set_pixel(0, 0, Color.WHITE)
			stripes.set_pixel(1, 0, Color(0.5, 0.5, 0.5))
			var tex := ImageTexture.create_from_image(stripes)
			var back_material := _unshaded(Color.WHITE)
			back_material.albedo_texture = tex
			back_material.uv1_scale = Vector3(133, 1, 1) # Stripes about 6 pixels wide.
			back_material.texture_filter = BaseMaterial3D.TEXTURE_FILTER_NEAREST
			back.material_override = back_material
			back.position = Vector3(0, 0, -WALL_DISTANCE - 2.0)
			add_child(back)
			var front := MeshInstance3D.new()
			var front_quad := QuadMesh.new()
			front_quad.size = Vector2(2.0, 2.0)
			front.mesh = front_quad
			front.material_override = _unshaded(Color.BLACK)
			front.position = Vector3(0, 0, -WALL_DISTANCE + 2.0)
			add_child(front)
			_add_blur_volume()
			for i in 20:
				await _frame()
				back.position.x += 0.5
			var img := await _grab()
			if out_path != "":
				img.save_png(out_path)
			# The black square must stay black right up to its border (no background colour inside), whatever the background does.
			var square_half_px := 2.0 * 0.5 / (WALL_DISTANCE - 2.0) * (HEIGHT * 0.5) / tan(deg_to_rad(FOV * 0.5))
			var inside := _luma(img, WIDTH / 2 + int(square_half_px) - 4, HEIGHT / 2)
			_check("sharp_edge", inside < 0.02, "inside=%.3f half=%.1f" % [inside, square_half_px])
			if not _has_object_motion():
				print("RESULT PASS")
				get_tree().quit(0)
				return
			# And the moving background next to it is blurred (stripes are no longer 1.0/0.5 apart).
			var lo := 1.0
			var hi := 0.0
			for x in range(int(WIDTH * 0.7), WIDTH - 8):
				var v := _luma(img, x, HEIGHT / 2)
				lo = minf(lo, v)
				hi = maxf(hi, v)
			_check("background_blurred", hi - lo < 0.4, "contrast=%.3f" % (hi - lo))
		_:
			_check("case", false, "unknown case")

	print("RESULT %s" % ("FAIL" if failed else "PASS"))
	get_tree().quit(1 if failed else 0)
