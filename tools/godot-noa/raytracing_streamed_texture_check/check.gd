# Streamed textures with ray tracing on (GodotN, note 24, the real case): six quads, each with its own streamed texture
# (StreamedTexture2D, .stex file, streaming/enabled=true, textures start at a low mip). With rays on, the script
#   1. reads the colour of every quad,
#   2. forces all textures to full resolution (flush_texture_streaming) and reads the colors again,
#   3. adds a seventh quad with a new streamed texture and sends the textures back to a low mip, and reads again.
# Every quad must show its own colour each time, and every step must have reloaded textures. Prints PASS or FAIL.
# run.sh also looks in the log for "is not a valid texture" and "Failed to create bindless uniform set".
extends SceneTree

const COLORS := [Color(1, 0, 0), Color(0, 1, 0), Color(0, 0, 1), Color(1, 1, 0), Color(0, 1, 1), Color(1, 0, 1)]
const QUADS := 6

var _frames := 0
var _ready_streak := 0
var _step := 0
var _wait := 0
var _cam: Camera3D
var _failed := 0
var _flush_done := false

func _quad(x: float, tex: Texture2D) -> void:
	var mi := MeshInstance3D.new()
	var q := QuadMesh.new()
	q.size = Vector2(1.6, 1.6)
	mi.mesh = q
	mi.position = Vector3(x, 0, 0)
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.albedo_texture = tex
	m.texture_filter = BaseMaterial3D.TEXTURE_FILTER_NEAREST
	mi.material_override = m
	root.add_child(mi)

func _x(i: int) -> float:
	return -6.0 + float(i) * 2.0

func _initialize() -> void:
	_cam = Camera3D.new()
	_cam.position = Vector3(0, 0, 9)
	root.add_child(_cam)
	for i in QUADS:
		_quad(_x(i), load("res://tex/c%d.png" % i))
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.1, 0.1, 0.1)
	we.environment = env
	root.add_child(we)

func _near(c: Color, want: Color) -> bool:
	c = c.srgb_to_linear()
	want = want.srgb_to_linear()
	return absf(c.r - want.r) < 0.15 and absf(c.g - want.g) < 0.15 and absf(c.b - want.b) < 0.15

func _read(label: String, count: int) -> void:
	var img := root.get_texture().get_image()
	for i in count:
		var p := _cam.unproject_position(Vector3(_x(i), 0, 0))
		var got := img.get_pixelv(Vector2i(p))
		var want: Color = COLORS[i % QUADS]
		var ok := _near(got, want)
		if not ok:
			_failed += 1
		print("%s quad %d: %s (read %s, expected %s)" % [label, i, "PASS" if ok else "FAIL", got, want])

func _flush(max_lod: int) -> void:
	TextureStreaming.min_lod_override = 0
	TextureStreaming.max_lod_override = max_lod
	TextureStreaming.reset_load_stats()
	_flush_done = false
	TextureStreaming.flush_completed.connect(func(): _flush_done = true, CONNECT_ONE_SHOT)
	TextureStreaming.flush_texture_streaming()

func _reloads() -> int:
	return int(TextureStreaming.get_load_stats().get("reloads", 0))

func _process(_d: float) -> bool:
	if _frames == 0:
		RenderingServer.set_raytracing_mode(2)
	_frames += 1
	# Wait until rendering has been ready for 20 frames in a row (cold shader cache: seconds). Without ray tracing
	# support the wait ends after 1200 frames and the script checks the normal picture, which must pass as well.
	if RenderingServer.get_rendering_not_ready_reasons() != 0 and _frames < 1200:
		_ready_streak = 0
		return false
	_ready_streak += 1
	if _ready_streak < 20:
		return false
	_wait += 1
	match _step:
		0:
			if _wait == 30:
				_read("start", QUADS)
				_flush(0) # all the way up
				_step = 1
				_wait = 0
		1:
			if _flush_done:
				print("reloads going up: ", _reloads())
				if _reloads() == 0:
					_failed += 1
					print("FAIL: no texture was reloaded")
				_step = 2
				_wait = 0
		2:
			if _wait == 40:
				_read("full", QUADS)
				var extra := load("res://tex/c0.png") # a new user of a texture, takes no new slot; plus a new quad
				_quad(_x(QUADS), extra)
				_flush(3) # and down again
				_step = 3
				_wait = 0
		3:
			if _flush_done:
				print("reloads going down: ", _reloads())
				_step = 4
				_wait = 0
		4:
			if _wait == 40:
				_read("low", QUADS)
				print("%s: %d quads with a wrong colour" % ["PASS" if _failed == 0 else "FAIL", _failed])
				quit()
	return false
