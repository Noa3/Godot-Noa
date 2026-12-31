# Hybrid ray-traced shadows (RenderingServer.RAYTRACING_MODE_HYBRID) against the shadow maps of plain rasterization.
# A matte white floor and a box above it. One light casts the shadow of the box on the floor. The check measures the
# floor in the middle of the shadow and in a lit patch next to it, in both modes, and prints the ratio shadow / lit.
#   --light=sun (default)   directional light, 0.5 degrees angular size
#   --light=omni            omni light with a 0.3 m radius
# PASS if the shadow is clearly dark in hybrid mode (ratio < --max-ratio, default 0.5), the lit patch has the same
# brightness as in mode Off (within 15 %), the shadow is not lighter than 0.25 above the shadow map's ratio, and the
# picture differs from the shadow map picture (soft edge): a picture identical to mode Off means the pass did not run.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_hybrid_shadow_check.gd -- --light=omni
extends SceneTree

const CASES := [
	{ "name": "off", "mode": 0 },
	{ "name": "hybrid", "mode": 3 },
]
const SETTLE := 40
const MEASURE := 10

var _cam: Camera3D
var _case := 0
var _frame := 0
var _ready_frames := 0
var _shadow_sum := 0.0
var _lit_sum := 0.0
var _count := 0
var _shadow: Array[float] = []
var _lit: Array[float] = []
var _max_ratio := 0.5
var _light := "sun"
var _shadow_point := Vector3.ZERO
var _lit_point := Vector3(-4, 0, -6)
var _off_image: Image
var _hybrid_diff := 0

func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--max-ratio="):
			_max_ratio = float(a.substr(12))
		elif a.begins_with("--light="):
			_light = a.substr(8)
	root.size = Vector2i(320, 180)
	var floor_mi := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(40, 40)
	floor_mi.mesh = plane
	var fm := StandardMaterial3D.new()
	fm.albedo_color = Color(0.8, 0.8, 0.8)
	fm.roughness = 1.0
	floor_mi.material_override = fm
	root.add_child(floor_mi)
	var box := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = Vector3(1.5, 1.5, 1.5)
	box.mesh = bm
	var box_pos := Vector3(0, 1.5, -6)
	box.position = box_pos
	root.add_child(box)
	if _light == "omni":
		var omni := OmniLight3D.new()
		omni.position = Vector3(3, 5, -4)
		omni.omni_range = 30.0
		omni.light_energy = 12.0
		omni.light_size = 0.3
		omni.shadow_enabled = true
		root.add_child(omni)
		var to_floor := box_pos - omni.position
		_shadow_point = box_pos + to_floor * (box_pos.y / -to_floor.y)
	else:
		var sun := DirectionalLight3D.new()
		sun.rotation_degrees = Vector3(-55, 30, 0)
		sun.light_angular_distance = 0.5
		sun.light_energy = 1.0
		sun.shadow_enabled = true
		root.add_child(sun)
		var l := sun.global_transform.basis * Vector3(0, 0, 1) if sun.is_inside_tree() else Basis.from_euler(sun.rotation) * Vector3(0, 0, 1)
		_shadow_point = box_pos - l * (box_pos.y / l.y)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.1, 0.1, 0.12)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.15, 0.15, 0.15)
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	_cam = Camera3D.new()
	_cam.fov = 70.0
	root.add_child(_cam)
	_cam.look_at_from_position(Vector3(0, 4.0, 2), Vector3(0, 0, -6))
	RenderingServer.set_raytracing_mode(CASES[0]["mode"])
	print("light=%s shadow point %s" % [_light, _shadow_point])

func _patch(img: Image, point: Vector3) -> float:
	var p := _cam.unproject_position(point)
	var total := 0.0
	var n := 0
	for y in range(int(p.y) - 3, int(p.y) + 4):
		for x in range(int(p.x) - 3, int(p.x) + 4):
			if x >= 0 and y >= 0 and x < img.get_width() and y < img.get_height():
				total += img.get_pixel(x, y).srgb_to_linear().r
				n += 1
	return total / float(maxi(n, 1))

func _process(_d: float) -> bool:
	var ready := RenderingServer.get_rendering_not_ready_reasons() == 0 and RenderingServer.get_raytracing_pending_shader_count() == 0
	_ready_frames = _ready_frames + 1 if ready else 0
	if _ready_frames < 10:
		_frame = 0
		return false
	_frame += 1
	if _frame > SETTLE:
		var img := root.get_texture().get_image()
		_shadow_sum += _patch(img, _shadow_point)
		_lit_sum += _patch(img, _lit_point)
		_count += 1
		if _count >= MEASURE:
			_shadow.append(_shadow_sum / float(_count))
			_lit.append(_lit_sum / float(_count))
			print("%-8s shadow %.4f lit %.4f ratio %.3f" % [CASES[_case]["name"], _shadow[_case], _lit[_case], _shadow[_case] / maxf(_lit[_case], 1e-4)])
			img.save_png("/tmp/hybrid_shadow_%s_%s.png" % [_light, CASES[_case]["name"]])
			if _case == 0:
				_off_image = img
			else:
				for y in range(0, img.get_height(), 2):
					for x in range(0, img.get_width(), 2):
						if absf(img.get_pixel(x, y).r - _off_image.get_pixel(x, y).r) > 0.004:
							_hybrid_diff += 1
			_case += 1
			if _case >= CASES.size():
				var r_off: float = _shadow[0] / maxf(_lit[0], 1e-4)
				var r_on: float = _shadow[1] / maxf(_lit[1], 1e-4)
				var lit_ok: bool = absf(_lit[1] - _lit[0]) <= 0.15 * _lit[0]
				if r_on < _max_ratio and lit_ok and r_on <= r_off + 0.25 and _hybrid_diff > 20:
					print("PASS: hybrid shadow ratio %.3f (shadow map %.3f), lit patch %.4f vs %.4f, %d pixels differ from the shadow map picture" % [r_on, r_off, _lit[1], _lit[0], _hybrid_diff])
					quit()
				else:
					print("FAIL: hybrid ratio %.3f (want < %.2f), shadow map %.3f, lit %.4f vs %.4f, %d pixels differ (want > 20: identical means the ray-traced path did not run)" % [r_on, _max_ratio, r_off, _lit[1], _lit[0], _hybrid_diff])
					quit(1)
				return false
			RenderingServer.set_raytracing_mode(CASES[_case]["mode"])
			_frame = 0
			_shadow_sum = 0.0
			_lit_sum = 0.0
			_count = 0
			_ready_frames = 0
	return false
