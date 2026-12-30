# CUSTOM0..CUSTOM3 vertex stream check for path tracing (GodotN, note 25). Eight quads, one for each of the eight stream
# formats, spread over the four slots, plus two quads that share one mesh with two streams (CUSTOM1 and CUSTOM3 together, which
# checks the offsets). A custom shader copies the CUSTOM stream to COLOR in vertex() and writes COLOR to
# ALBEDO, so the picture shows what the ray hit shader read. Every pixel in the middle of a quad must have the colour stored
# in its stream. Old behavior: the CUSTOM value is always zero for rays, so all quads are black. Also checks that a mesh without the
# stream reads zero. Prints PASS or FAIL per quad and a summary.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_custom_attrib_check.gd
extends SceneTree

const SHADER_TEMPLATE := """shader_type spatial;
render_mode unshaded;
void vertex() { COLOR = CUSTOM%d; }
void fragment() { ALBEDO = COLOR.rgb; }
"""

# [custom index, format, colour that is stored]. The colour is what the shader must read: formats with fewer channels
# store only those, the other channels read as 0.
const CASES := [
	[0, Mesh.ARRAY_CUSTOM_RGBA_FLOAT, Color(1.0, 0.25, 0.0, 1.0)],
	[1, Mesh.ARRAY_CUSTOM_RGBA8_UNORM, Color(0.0, 0.5, 1.0, 1.0)],
	[2, Mesh.ARRAY_CUSTOM_RG_HALF, Color(0.75, 0.25, 0.0, 0.0)],
	[3, Mesh.ARRAY_CUSTOM_RGB_FLOAT, Color(0.0, 1.0, 0.5, 0.0)],
	[0, Mesh.ARRAY_CUSTOM_RGBA8_SNORM, Color(0.5, 1.0, 0.25, 1.0)],
	[1, Mesh.ARRAY_CUSTOM_RGBA_HALF, Color(1.0, 0.5, 0.75, 1.0)],
	[2, Mesh.ARRAY_CUSTOM_R_FLOAT, Color(0.75, 0.0, 0.0, 0.0)],
	[3, Mesh.ARRAY_CUSTOM_RG_FLOAT, Color(0.25, 0.75, 0.0, 0.0)],
]
# One mesh with two streams: CUSTOM1 = R_FLOAT, CUSTOM3 = RGBA_HALF. Two quads use it, one reads each stream.
const PAIR_STREAMS := [
	[1, Mesh.ARRAY_CUSTOM_R_FLOAT, Color(0.5, 0.0, 0.0, 0.0)],
	[3, Mesh.ARRAY_CUSTOM_RGBA_HALF, Color(0.0, 0.75, 0.25, 1.0)],
]

var _frames := 0
var _ready_streak := 0
var _since_ready := 0
var _wait_start_msec := 0
var _last_wait_report := 0
var _cam: Camera3D

func _x(i: int) -> float:
	return -10.5 + float(i) * 2.1

func _stream_data(fmt: int, c: Color):
	var data
	match fmt:
		Mesh.ARRAY_CUSTOM_RGBA_FLOAT:
			data = PackedFloat32Array()
			for i in 4:
				data.append_array([c.r, c.g, c.b, c.a])
		Mesh.ARRAY_CUSTOM_RGB_FLOAT:
			data = PackedFloat32Array()
			for i in 4:
				data.append_array([c.r, c.g, c.b])
		Mesh.ARRAY_CUSTOM_RG_FLOAT:
			data = PackedFloat32Array()
			for i in 4:
				data.append_array([c.r, c.g])
		Mesh.ARRAY_CUSTOM_R_FLOAT:
			data = PackedFloat32Array()
			for i in 4:
				data.append(c.r)
		Mesh.ARRAY_CUSTOM_RGBA8_UNORM:
			data = PackedByteArray()
			for i in 4:
				data.append_array([int(c.r * 255.0), int(c.g * 255.0), int(c.b * 255.0), int(c.a * 255.0)])
		Mesh.ARRAY_CUSTOM_RGBA8_SNORM:
			data = PackedByteArray()
			for i in 4:
				data.append_array([int(c.r * 127.0), int(c.g * 127.0), int(c.b * 127.0), int(c.a * 127.0)])
		Mesh.ARRAY_CUSTOM_RGBA_HALF:
			data = PackedByteArray()
			for i in 4:
				data.append_array(_half_pair(c.r, c.g))
				data.append_array(_half_pair(c.b, c.a))
		_: # RG_HALF
			data = PackedByteArray()
			for i in 4:
				data.append_array(_half_pair(c.r, c.g))
	return data

func _make_mesh(streams: Array) -> ArrayMesh:
	var verts := PackedVector3Array([Vector3(-1, -1, 0), Vector3(1, -1, 0), Vector3(1, 1, 0), Vector3(-1, 1, 0)])
	var indices := PackedInt32Array([0, 2, 1, 0, 3, 2])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_INDEX] = indices
	var flags := 0
	for st in streams:
		arrays[Mesh.ARRAY_CUSTOM0 + st[0]] = _stream_data(st[1], st[2])
		flags |= st[1] << (Mesh.ARRAY_FORMAT_CUSTOM0_SHIFT + st[0] * Mesh.ARRAY_FORMAT_CUSTOM_BITS)
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays, [], {}, flags)
	return mesh

func _half_pair(a: float, b: float) -> PackedByteArray:
	var p := PackedByteArray()
	p.resize(4)
	p.encode_half(0, a)
	p.encode_half(2, b)
	return p

func _add_quad(x: float, mesh: Mesh, idx: int) -> void:
	var mi := MeshInstance3D.new()
	mi.mesh = mesh
	mi.position = Vector3(x, 0, 0)
	var sh := Shader.new()
	sh.code = SHADER_TEMPLATE % idx
	var m := ShaderMaterial.new()
	m.shader = sh
	mi.material_override = m
	root.add_child(mi)

func _initialize() -> void:
	_cam = Camera3D.new()
	_cam.position = Vector3(0, 0, 9)
	root.add_child(_cam)
	for i in CASES.size():
		_add_quad(_x(i), _make_mesh([CASES[i]]), CASES[i][0])
	var pair := _make_mesh(PAIR_STREAMS)
	for k in PAIR_STREAMS.size():
		_add_quad(_x(CASES.size() + k), pair, PAIR_STREAMS[k][0])
	# A quad whose mesh has no CUSTOM0 stream but whose shader reads CUSTOM0: must read zero (black).
	var plain := QuadMesh.new()
	plain.size = Vector2(2, 2)
	_add_quad(_x(CASES.size() + PAIR_STREAMS.size()), plain, 0)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.2, 0.2)
	we.environment = env
	root.add_child(we)

func _near(c: Color, want: Color) -> bool:
	c = c.srgb_to_linear()
	return absf(c.r - want.r) < 0.05 and absf(c.g - want.g) < 0.05 and absf(c.b - want.b) < 0.05

func _process(_d: float) -> bool:
	if _frames == 0:
		RenderingServer.set_raytracing_mode(2)
	_frames += 1
	# Wait until rendering has been ready for 20 frames in a row, with no hit shader pending. A cold shader cache can take
	# minutes: wait by time (frames are fast while compiling) and count everything below from the ready point.
	if RenderingServer.get_rendering_not_ready_reasons() != 0 or RenderingServer.get_raytracing_pending_shader_count() != 0:
		_ready_streak = 0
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
	var expected: Array = []
	for c in CASES:
		expected.append(["CUSTOM%d format %d" % [c[0], c[1]], c[2]])
	for st in PAIR_STREAMS:
		expected.append(["pair mesh CUSTOM%d format %d" % [st[0], st[1]], st[2]])
	expected.append(["no stream", Color(0, 0, 0)])
	for i in expected.size():
		var p := _cam.unproject_position(Vector3(_x(i), 0, 0))
		var got := img.get_pixelv(Vector2i(p))
		var want: Color = expected[i][1]
		# The shader output is linear albedo, so compare in linear space (the alpha is not shown).
		var ok := _near(got, want)
		if not ok:
			failed += 1
		print("quad %d (%s): %s (read %s, expected %s)" % [i, expected[i][0], "PASS" if ok else "FAIL", got.srgb_to_linear(), want])
	print("%s: %d of %d quads read the right CUSTOM stream" % ["PASS" if failed == 0 else "FAIL", expected.size() - failed, expected.size()])
	quit()
	return false
