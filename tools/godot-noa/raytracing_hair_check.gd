# Strand hair check for path tracing (Godot-Noa): the strand hair shader (render_mode rt_strand_hair) rendered by the
# rasterizer (mode 0) and the path tracer (mode 2) on ribbons, lit by one directional light and no ambient light, so only
# the strand lobes and the shadow handling are compared. Prints the mean luminance of the centre patch for both and the
# PT/raster ratio per row. Rows:
#   band_front / band_back / band_side   one wide ribbon, light from the camera side, from behind (transmission lobe), from the side
#   band_tilted                          the same ribbon turned around its axis (azimuth terms)
#   cov_100 .. cov_10                    one strand of coverage 1, 0.5, 0.25, 0.1 (pt/raster should stay 1 for all)
#   thin_1 .. thin_128                   N much thinner than a pixel strands at random positions over the patch (min_width_pixels widens them and makes
#                                        them see-through by the same ratio): the expected coverage must agree
#   leak                                 a ribbon behind a blocker with shadow_leak 0.5 (the leak must let half the light through)
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_hair_check.gd -- --shader=res://strand_hair.gdshader
#
# --denoiser=none|builtin|dlss (default none) picks the path tracer denoiser; rows are the mean of 48 frames at 4 spp.
#
# --shader=<path> is the StrandHairMaterial shader (tests/hair_strands/strand_hair.gdshader in the hair strand branch); it must
# contain render_mode rt_strand_hair for PT to use the lobe. Each row waits until get_rendering_not_ready_reasons() is 0.
extends SceneTree

const ROWS := ["band_front", "band_back", "band_side", "band_tilted", "thin_1", "thin_8", "thin_32", "thin_128", "cov_100", "cov_50", "cov_25", "cov_10", "leak"]

var _shader: Shader
var _step := 0
var _phase_frames := 0
var _root3d: Node3D
var _light: DirectionalLight3D
var _results := {}
var _frame_sum := 0.0
var _frame_count := 0
const AVERAGE_FRAMES := 48

func _initialize() -> void:
	var path := "res://strand_hair.gdshader"
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--shader="):
			path = a.substr(9)
	_shader = load(path) as Shader
	if _shader == null:
		push_error("raytracing_hair_check: cannot load shader " + path)
		quit(1)
		return
	_root3d = Node3D.new()
	root.add_child(_root3d)
	var c := Camera3D.new()
	c.position = Vector3(0, 0, 3)
	root.add_child(c)
	_light = DirectionalLight3D.new()
	_light.light_energy = 2.0
	_light.shadow_enabled = true
	root.add_child(_light)
	var we := WorldEnvironment.new()
	we.environment = Environment.new()
	we.environment.background_mode = Environment.BG_COLOR
	we.environment.background_color = Color(0, 0, 0)
	# Stochastic strand coverage is sparse noise on thin strands: measure it without a denoiser by default (the denoiser can
	# remove sub-pixel lines), over several frames. --denoiser=builtin|dlss shows what a denoiser does to them.
	we.environment.pathtracing_samples_per_pixel = 4
	we.environment.pathtracing_denoiser = 0
	for a in OS.get_cmdline_user_args():
		if a == "--denoiser=builtin":
			we.environment.pathtracing_denoiser = 2
		elif a == "--denoiser=dlss":
			we.environment.pathtracing_denoiser = 1
	we.environment.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	root.add_child(we)

func _ribbon(width: float, z: float, mat: ShaderMaterial, roll_degrees: float = 0.0) -> MeshInstance3D:
	var h := 1.6
	var verts := PackedVector3Array([Vector3(-width / 2, -h / 2, 0), Vector3(width / 2, -h / 2, 0), Vector3(-width / 2, h / 2, 0), Vector3(width / 2, h / 2, 0)])
	var uvs := PackedVector2Array([Vector2(0, 0), Vector2(1, 0), Vector2(0, 1), Vector2(1, 1)])
	var uv2s := PackedVector2Array([Vector2(-1, 0), Vector2(1, 0), Vector2(-1, 0), Vector2(1, 0)])
	var normals := PackedVector3Array([Vector3(0, 0, 1), Vector3(0, 0, 1), Vector3(0, 0, 1), Vector3(0, 0, 1)])
	var tangents := PackedFloat32Array([0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TANGENT] = tangents
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_TEX_UV2] = uv2s
	arrays[Mesh.ARRAY_INDEX] = PackedInt32Array([0, 1, 2, 2, 1, 3])
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	var mi := MeshInstance3D.new()
	mi.mesh = m
	mi.material_override = mat
	mi.position = Vector3(0, 0, z)
	mi.rotation_degrees = Vector3(0, 0, 0)
	mi.rotate_y(deg_to_rad(roll_degrees))
	return mi

func _material(min_px: float, width: float, leak: float) -> ShaderMaterial:
	var mat := ShaderMaterial.new()
	mat.shader = _shader
	mat.set_shader_parameter("hair_color", Color(0.55, 0.4, 0.28))
	mat.set_shader_parameter("use_vertex_color", false)
	mat.set_shader_parameter("strand_width", width)
	mat.set_shader_parameter("tip_width_scale", 1.0)
	mat.set_shader_parameter("min_width_pixels", min_px)
	mat.set_shader_parameter("shadow_leak", leak)
	return mat

func _apply(v: String) -> void:
	for c in _root3d.get_children():
		c.queue_free()
		_root3d.remove_child(c)
	var light_pitch := -20.0
	var light_yaw := 20.0
	if v == "band_back":
		light_yaw = 180.0 + 20.0
	elif v == "band_side":
		light_yaw = 90.0
	_light.rotation_degrees = Vector3(light_pitch, light_yaw, 0)
	if v.begins_with("band"):
		_root3d.add_child(_ribbon(0.9, 0.0, _material(0.0, 0.9, 0.0), 35.0 if v == "band_tilted" else 0.0))
	elif v.begins_with("thin_"):
		var n := int(v.substr(5))
		var mat := _material(1.2, 0.0006, 0.0)
		# Spread over the measured patch at random (fixed seed): the expected coverage is then the same for a widened,
		# see-through ribbon (raster) and for the real width (path tracer); strands exactly behind each other are not.
		var rng := RandomNumberGenerator.new()
		rng.seed = 7
		for i in n:
			var ribbon := _ribbon(0.0006, 0.0, mat)
			ribbon.position.x = rng.randf_range(-0.9, 0.9)
			_root3d.add_child(ribbon)
	elif v.begins_with("cov_"):
		# One strand whose ribbon is widened to min_width_pixels with coverage alpha = real width / widened width. If the
		# path tracer counts the coverage twice (widened BLAS and alpha, or alpha twice), pt/raster follows alpha, not 1.
		var alpha := float(v.substr(4)) / 100.0
		var cam: Camera3D = root.get_camera_3d()
		var world_per_pixel := 2.0 * 3.0 * tan(deg_to_rad(cam.fov * 0.5)) / float(root.get_visible_rect().size.y)
		# The widened ribbon must cover a pixel centre (raster has no coverage antialiasing), so it is always 1.2 pixels wide
		# and the real width is alpha times that.
		var real_width := alpha * 1.2 * world_per_pixel
		_root3d.add_child(_ribbon(real_width, 0.0, _material(1.2, real_width, 0.0)))
	elif v == "leak":
		_root3d.add_child(_ribbon(0.9, 0.0, _material(0.0, 0.9, 0.5)))
		var blocker := MeshInstance3D.new()
		var box := BoxMesh.new()
		box.size = Vector3(2.0, 2.0, 0.05)
		blocker.mesh = box
		blocker.position = Vector3(0, 0, 0.5)
		_root3d.add_child(blocker)

func _process(_d: float) -> bool:
	var idx := _step
	if idx >= ROWS.size() * 2:
		_report()
		quit()
		return false
	var v: String = ROWS[idx / 2]
	var mode := 0 if idx % 2 == 0 else 2
	if _phase_frames == 0:
		_apply(v)
		RenderingServer.set_raytracing_mode(mode)
	_phase_frames += 1
	if _phase_frames < 6 or RenderingServer.get_rendering_not_ready_reasons() != 0 and _phase_frames < 3000:
		return false
	if _phase_frames < 30:
		return false
	# Mean of AVERAGE_FRAMES frames: the path tracer's strand coverage is random per frame.
	var img := root.get_texture().get_image()
	var w := img.get_width()
	var h := img.get_height()
	var sum := 0.0
	var n := 0
	for y in range(h * 3 / 10, h * 7 / 10):
		for x in range(w * 3 / 10, w * 7 / 10):
			var col := img.get_pixel(x, y).srgb_to_linear()
			sum += col.r * 0.2126 + col.g * 0.7152 + col.b * 0.0722
			n += 1
	_frame_sum += sum / n
	_frame_count += 1
	if _frame_count < AVERAGE_FRAMES:
		return false
	_results["%s/%d" % [v, mode]] = _frame_sum / _frame_count
	_frame_sum = 0.0
	_frame_count = 0
	_step += 1
	_phase_frames = 0
	return false

func _report() -> void:
	for v in ROWS:
		var r: float = _results["%s/0" % v]
		var p: float = _results["%s/2" % v]
		var ratio := p / maxf(r, 0.00001)
		# Every row must agree with the rasterizer within 10 %; thin_N rows stack N overlapping sub-pixel strands (coverage is
		# stochastic in the path tracer, so they need no peel layers).
		print("%-12s raster %.5f | pt %.5f | pt/raster %.2f %s" % [v, r, p, ratio, "OK" if absf(ratio - 1.0) <= 0.1 else "DIFFERS"])
