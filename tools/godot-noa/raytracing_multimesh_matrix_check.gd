# MODEL_MATRIX of MultiMesh instances under path tracing (GodotN, note 11). A MultiMesh with three instances and a mesh
# with two surfaces: surface 0 uses a custom shader that reads MODEL_MATRIX in vertex() (red = 0.5 + 0.05 * instance x), surface 1 is
# a plain unshaded material showing the instance colour. A second MultiMesh uses only a plain material with instance
# colours (its record layout must stay as it was). Reads the pixel in the middle of every quad. Old behaviour: the
# merged MultiMesh gives the node matrix as MODEL_MATRIX, so all three surface 0 quads are the same red (0.5).
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_multimesh_matrix_check.gd
# Optional: -- --raster  (raster reference, expected PASS everywhere)
extends SceneTree

const SHADER_CODE := "shader_type spatial; render_mode unshaded; varying float inst_x; void vertex() { inst_x = MODEL_MATRIX[3].x; } void fragment() { ALBEDO = vec3(clamp(0.5 + 0.05 * inst_x, 0.0, 1.0), 0.0, 0.0); }"

const XS := [-6.0, 0.0, 6.0]
const COLORS := [Color(0, 1, 0), Color(1, 0, 1), Color(0, 0, 1)]
const PLAIN_XS := [-3.0, 3.0]
const PLAIN_COLORS := [Color(1, 1, 0), Color(0, 1, 1)]
const PLAIN_Y := 3.5
const OFFSET := 1.4 # Quad centre x inside the mesh: surface 0 at -OFFSET, surface 1 at +OFFSET.

var _frames := 0
var _ready_streak := 0
var _wait_start_msec := 0
var _last_wait_report := 0
var _since_ready := 0
var _cam: Camera3D
var _raster := false

func _quad_arrays(cx: float) -> Array:
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3(cx - 0.6, -0.6, 0), Vector3(cx + 0.6, -0.6, 0), Vector3(cx + 0.6, 0.6, 0), Vector3(cx - 0.6, 0.6, 0)])
	arrays[Mesh.ARRAY_INDEX] = PackedInt32Array([0, 2, 1, 0, 3, 2]) # Clockwise seen from +z.
	return arrays

func _plain_material() -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.vertex_color_use_as_albedo = true
	return m

func _make_multimesh(mesh: Mesh, xs: Array, colors: Array, y: float) -> void:
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_colors = true
	mm.mesh = mesh
	mm.instance_count = xs.size()
	for i in xs.size():
		mm.set_instance_transform(i, Transform3D(Basis(), Vector3(xs[i], y, 0)))
		mm.set_instance_color(i, colors[i])
	var node := MultiMeshInstance3D.new()
	node.multimesh = mm
	root.add_child(node)

func _initialize() -> void:
	_raster = "--raster" in OS.get_cmdline_user_args()
	_cam = Camera3D.new()
	_cam.position = Vector3(0, 1.5, 14)
	root.add_child(_cam)
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, _quad_arrays(-OFFSET))
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, _quad_arrays(OFFSET))
	var sh := Shader.new()
	sh.code = SHADER_CODE
	var sm := ShaderMaterial.new()
	sm.shader = sh
	mesh.surface_set_material(0, sm)
	mesh.surface_set_material(1, _plain_material())
	_make_multimesh(mesh, XS, COLORS, 0.0)
	var plain_mesh := ArrayMesh.new()
	plain_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, _quad_arrays(0.0))
	plain_mesh.surface_set_material(0, _plain_material())
	_make_multimesh(plain_mesh, PLAIN_XS, PLAIN_COLORS, PLAIN_Y)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.2, 0.2)
	we.environment = env
	root.add_child(we)

func _near(c: Color, want: Color) -> bool:
	c = c.srgb_to_linear()
	return absf(c.r - want.r) < 0.06 and absf(c.g - want.g) < 0.06 and absf(c.b - want.b) < 0.06

func _check(img: Image, label: String, pos: Vector3, want: Color) -> bool:
	var got := img.get_pixelv(Vector2i(_cam.unproject_position(pos)))
	var ok := _near(got, want)
	print("%s: %s (read %s, expected %s)" % [label, "PASS" if ok else "FAIL", got.srgb_to_linear(), want])
	return ok

func _process(_d: float) -> bool:
	if _frames == 0 and not _raster:
		RenderingServer.set_raytracing_mode(2)
	_frames += 1
	# Wait until rendering has been ready for 20 frames in a row (cold shader cache: seconds), then count from there.
	if RenderingServer.get_rendering_not_ready_reasons() != 0 or RenderingServer.get_raytracing_pending_shader_count() != 0:
		_ready_streak = 0
		# A cold shader cache can take minutes: wait by time (frames are fast while compiling).
		if _wait_start_msec == 0:
			_wait_start_msec = Time.get_ticks_msec()
		var waited_s := (Time.get_ticks_msec() - _wait_start_msec) / 1000
		if waited_s > 900:
			print("FAIL: ray tracing shaders were still compiling after 900 s")
			quit(1)
			return false
		if waited_s / 15 > _last_wait_report:
			_last_wait_report = waited_s / 15
			print("waiting for ray tracing shaders to compile (%d s) ..." % waited_s)
		return false
	_ready_streak += 1
	if _ready_streak < 20:
		return false
	_since_ready += 1
	if _since_ready < 60:
		return false
	var img := root.get_texture().get_image()
	var failed := 0
	for i in XS.size():
		var red := clampf(0.5 + 0.05 * XS[i], 0.0, 1.0)
		if not _check(img, "instance %d surface 0 (MODEL_MATRIX)" % i, Vector3(XS[i] - OFFSET, 0, 0), Color(red, 0, 0)):
			failed += 1
		if not _check(img, "instance %d surface 1 (instance colour)" % i, Vector3(XS[i] + OFFSET, 0, 0), COLORS[i]):
			failed += 1
	for i in PLAIN_XS.size():
		if not _check(img, "plain multimesh %d (instance colour)" % i, Vector3(PLAIN_XS[i], PLAIN_Y, 0), PLAIN_COLORS[i]):
			failed += 1
	var total := XS.size() * 2 + PLAIN_XS.size()
	print("%s: %d of %d checks" % ["PASS" if failed == 0 else "FAIL", total - failed, total])
	quit()
	return false
