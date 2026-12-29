# CUSTOM0..CUSTOM3 vertex stream check for path tracing (GodotN, note 25). Four quads, each with a different stream
# format (RGBA float, RGBA8 unorm, RG half, RGB float). A custom shader copies CUSTOMn to COLOR in vertex() and writes COLOR to
# ALBEDO, so the picture shows what the ray hit shader read. Every pixel in the middle of a quad must have the colour stored
# in its stream. Old behaviour: CUSTOMn is always zero for rays, so all quads are black. Also checks that a mesh without the
# stream reads zero. Prints PASS or FAIL per quad and a summary.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_custom_attrib_check.gd
extends SceneTree

const SHADER_TEMPLATE := """shader_type spatial;
render_mode unshaded;
void vertex() { COLOR = CUSTOM%d; }
void fragment() { ALBEDO = COLOR.rgb; }
"""

# [custom index, format, colour that is stored]
const CASES := [
	[0, Mesh.ARRAY_CUSTOM_RGBA_FLOAT, Color(1.0, 0.25, 0.0, 1.0)],
	[1, Mesh.ARRAY_CUSTOM_RGBA8_UNORM, Color(0.0, 0.5, 1.0, 1.0)],
	[2, Mesh.ARRAY_CUSTOM_RG_HALF, Color(0.75, 0.25, 0.0, 0.0)],
	[3, Mesh.ARRAY_CUSTOM_RGB_FLOAT, Color(0.0, 1.0, 0.5, 0.0)],
]

var _frames := 0
var _ready_streak := 0
var _since_ready := 0
var _wait_start_msec := 0
var _last_wait_report := 0
var _cam: Camera3D

func _x(i: int) -> float:
	return -4.5 + float(i) * 3.0

func _make_mesh(idx: int, fmt: int, c: Color) -> ArrayMesh:
	var verts := PackedVector3Array([Vector3(-1, -1, 0), Vector3(1, -1, 0), Vector3(1, 1, 0), Vector3(-1, 1, 0)])
	var indices := PackedInt32Array([0, 2, 1, 0, 3, 2])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_INDEX] = indices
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
		Mesh.ARRAY_CUSTOM_RGBA8_UNORM:
			data = PackedByteArray()
			for i in 4:
				data.append_array([int(c.r * 255.0), int(c.g * 255.0), int(c.b * 255.0), int(c.a * 255.0)])
		_: # RG_HALF
			data = PackedByteArray()
			for i in 4:
				data.append_array(_half_pair(c.r, c.g))
	arrays[Mesh.ARRAY_CUSTOM0 + idx] = data
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays, [], {}, fmt << (Mesh.ARRAY_FORMAT_CUSTOM0_SHIFT + idx * Mesh.ARRAY_FORMAT_CUSTOM_BITS))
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
		_add_quad(_x(i), _make_mesh(CASES[i][0], CASES[i][1], CASES[i][2]), CASES[i][0])
	# A quad whose mesh has no CUSTOM0 stream but whose shader reads CUSTOM0: must read zero (black).
	var plain := QuadMesh.new()
	plain.size = Vector2(2, 2)
	_add_quad(_x(CASES.size()), plain, 0)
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
	for i in CASES.size() + 1:
		var p := _cam.unproject_position(Vector3(_x(i), 0, 0))
		var got := img.get_pixelv(Vector2i(p))
		var want: Color = Color(0, 0, 0) if i == CASES.size() else CASES[i][2]
		# The shader output is linear albedo, so compare in linear space.
		var ok := _near(got, want)
		if not ok:
			failed += 1
		print("quad %d (%s): %s (read %s, expected %s)" % [i, "no stream" if i == CASES.size() else "CUSTOM%d" % CASES[i][0], "PASS" if ok else "FAIL", got.srgb_to_linear(), want])
	print("%s: %d of %d quads read the right CUSTOM stream" % ["PASS" if failed == 0 else "FAIL", CASES.size() + 1 - failed, CASES.size() + 1])
	quit()
	return false
