# How fast light that is switched off fades from the built-in path tracing denoiser (GodotN). Same room as
# raytracing_denoise_dark_check.gd at 1 sample per pixel: after the picture has settled the sun is turned off and the
# brightness of the far wall patch is followed. PASS if it is below 10 % of the lit level within 24 frames (the setting
# rendering/pathtracing/denoiser_stable_history in the project decides which history is used).
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_denoise_fade_check.gd
extends SceneTree

const CASES_UNUSED := [
	{ "name": "reference", "denoiser": 0, "spp": 16, "settle": 4, "measure": 40 },
	{ "name": "1 spp", "denoiser": 2, "spp": 1, "settle": 60, "measure": 20 },
	{ "name": "4 spp", "denoiser": 2, "spp": 4, "settle": 60, "measure": 20 },
	{ "name": "16 spp", "denoiser": 2, "spp": 16, "settle": 60, "measure": 20 },
]

var _env: Environment
var _cam: Camera3D
var _case := 0
var _sun: DirectionalLight3D
var _frame := 0
var _sum := 0.0
var _count := 0
var _means: Array[float] = []
var _ratio_min := 0.8

func _slab(pos: Vector3, size: Vector3) -> void:
	var mi := MeshInstance3D.new()
	var b := BoxMesh.new()
	b.size = size
	mi.mesh = b
	mi.position = pos
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(0.7, 0.7, 0.7)
	m.roughness = 1.0
	mi.material_override = m
	root.add_child(mi)

func _initialize() -> void:
	var w := 256
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--sizeX="):
			w = int(a.substr(8))
		elif a.begins_with("--ratio-min="):
			_ratio_min = float(a.substr(12))
	root.size = Vector2i(w, w * 9 / 16)
	# Room 6 x 3 x 6 (x, y, z), floor at y = 0, ceiling at y = 3 with a 0.5 m hole at the middle.
	_slab(Vector3(0, -0.1, 0), Vector3(6, 0.2, 6))
	_slab(Vector3(0, 3.1, -1.5), Vector3(6, 0.2, 3.0 - 0.5))
	_slab(Vector3(0, 3.1, 1.5), Vector3(6, 0.2, 3.0 - 0.5))
	_slab(Vector3(-1.5, 3.1, 0), Vector3(3.0 - 0.5, 0.2, 1.0))
	_slab(Vector3(1.5, 3.1, 0), Vector3(3.0 - 0.5, 0.2, 1.0))
	_slab(Vector3(-3.1, 1.5, 0), Vector3(0.2, 3.2, 6))
	_slab(Vector3(3.1, 1.5, 0), Vector3(0.2, 3.2, 6))
	_slab(Vector3(0, 1.5, -3.1), Vector3(6, 3.2, 0.2))
	_slab(Vector3(0, 1.5, 3.1), Vector3(6, 3.2, 0.2))
	var sun := DirectionalLight3D.new()
	_sun = sun
	sun.rotation_degrees = Vector3(-90, 0, 0)
	sun.light_energy = 8.0
	sun.shadow_enabled = true
	root.add_child(sun)
	_env = Environment.new()
	_env.background_mode = Environment.BG_COLOR
	_env.background_color = Color(0, 0, 0)
	_env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	var we := WorldEnvironment.new()
	we.environment = _env
	root.add_child(we)
	_cam = Camera3D.new()
	_cam.fov = 70.0
	root.add_child(_cam)
	# _initialize runs before the root is in the tree, so look_at() would log "Node not inside tree".
	_cam.look_at_from_position(Vector3(0, 1.5, 2.8), Vector3(0, 1.5, -3.0))
	_apply_case()
	RenderingServer.set_raytracing_mode(2)

func _apply_case() -> void:
	_ready_frames = 0
	_env.pathtracing_denoiser = 2
	_env.pathtracing_samples_per_pixel = 1
	_sun.light_energy = 8.0

func _lin(c: Color) -> float:
	var l := c.srgb_to_linear()
	return 0.2126 * l.r + 0.7152 * l.g + 0.0722 * l.b

func _patch_mean(img: Image) -> float:
	var s := img.get_size()
	var total := 0.0
	var n := 0
	for y in range(int(s.y * 0.35), int(s.y * 0.65)):
		for x in range(int(s.x * 0.35), int(s.x * 0.65)):
			total += _lin(img.get_pixel(x, y))
			n += 1
	return total / float(n)

var _on_level := 0.0
var _off_frame := -1
var _t10 := -1
var _t1 := -1

# True while shaders are still compiling or the raster fallback is shown instead of the path traced picture. Every case
# (a new denoiser or sample count builds a new shader variant) starts counting only when this is false for 10 frames.
var _ready_frames := 0

func _is_ready() -> bool:
	if RenderingServer.get_rendering_not_ready_reasons() != 0 or RenderingServer.get_raytracing_pending_shader_count() != 0:
		_ready_frames = 0
	else:
		_ready_frames += 1
	return _ready_frames >= 10

func _process(_d: float) -> bool:
	if not _is_ready():
		_frame = 0
		_sum = 0.0
		_count = 0
		return false
	_frame += 1
	var m := _patch_mean(root.get_texture().get_image())
	if _frame < 80:
		if _frame >= 60:
			_on_level += m / 20.0
		return false
	if _off_frame < 0:
		_off_frame = _frame
		_sun.light_energy = 0.0
		print("lit level %.5f" % _on_level)
		return false
	var k := _frame - _off_frame
	if _t10 < 0 and m < 0.10 * _on_level:
		_t10 = k
	if _t1 < 0 and m < 0.01 * _on_level:
		_t1 = k
	if k <= 30 and k % 3 == 0:
		print("frames after switching off %d: %.2f %% of the lit level" % [k, 100.0 * m / maxf(_on_level, 1e-9)])
	if k >= 60 or _t1 >= 0:
		print("Fade: below 10 %% after %d frames, below 1 %% after %d frames (-1 = not reached)" % [_t10, _t1])
		quit(0 if _t10 >= 0 and _t10 <= 24 else 1)
	return false
