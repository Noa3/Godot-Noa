# Texture replace check for path tracing (GodotN, note 24). Six unshaded quads, each with its own 4x4 solid colour
# texture. At frame 60 every texture is replaced by an new image of a different colour (RenderingServer.texture_replace_compatible, which is what
# streamed textures use when a better mip arrives), and one new quad with a new texture is added in the same frame so that it takes a table slot freed by the swap.
# At frame 150 the pixel in the middle of every quad is read: it must have the NEW colour of its own texture. Prints PASS
# or FAIL per quad and a summary. Old behaviour: walls show the picture of another surface or stay white, and the log has
# "Texture (binding: 0, index N) is not a valid texture / Failed to create bindless uniform set".
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_texture_replace_check.gd
extends SceneTree

const QUADS := 6
const OLD := [Color(1, 0, 0), Color(0, 1, 0), Color(0, 0, 1), Color(1, 1, 0), Color(0, 1, 1), Color(1, 0, 1)]
const NEW := [Color(0, 0, 1), Color(1, 0, 1), Color(1, 1, 0), Color(0, 1, 1), Color(1, 0, 0), Color(0, 1, 0)]
const EXTRA := Color(1, 0.5, 0)

var _frames := 0
var _ready_streak := 0
var _since_ready := 0
var _wait_start_msec := 0
var _last_wait_report := 0
var _cam: Camera3D
var _textures: Array[ImageTexture] = []
var _extra_texture: ImageTexture

func _solid(c: Color, size: int) -> Image:
	var im := Image.create(size, size, false, Image.FORMAT_RGBA8)
	im.fill(c)
	return im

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
		var t := ImageTexture.create_from_image(_solid(OLD[i], 4))
		_textures.append(t)
		_quad(_x(i), t)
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
	if _since_ready == 10:
		for i in QUADS:
			# Same path as streamed textures: a new GPU texture takes over the RID of the old one.
			RenderingServer.texture_replace_compatible(_textures[i].get_rid(), RenderingServer.texture_2d_create(_solid(NEW[i], 4)))
		_extra_texture = ImageTexture.create_from_image(_solid(EXTRA, 4))
		_quad(_x(QUADS), _extra_texture)
		return false
	if _since_ready < 90:
		return false
	var img := root.get_texture().get_image()
	var failed := 0
	for i in QUADS + 1:
		var p := _cam.unproject_position(Vector3(_x(i), 0, 0))
		var got := img.get_pixelv(Vector2i(p))
		var want: Color = EXTRA if i == QUADS else NEW[i]
		var ok := _near(got, want)
		if not ok:
			failed += 1
		print("quad %d: %s (read %s, expected %s)" % [i, "PASS" if ok else "FAIL", got, want])
	print("%s: %d of %d quads show their own new texture" % ["PASS" if failed == 0 else "FAIL", QUADS + 1 - failed, QUADS + 1])
	quit()
	return false
