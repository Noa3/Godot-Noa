# Hybrid ray-traced reflections (RenderingServer.RAYTRACING_MODE_HYBRID) against plain rasterization.
# A mirror floor (metallic, roughness 0.02 by default) and a red sphere that is ABOVE the camera's view: the sphere itself is not
# in the picture, so screen space reflections cannot show it, but its image in the floor is. The check measures how red
# the patch of floor around the mirrored sphere is:
#   mode Off (screen space reflections on)   no red expected
#   mode Hybrid                              clearly red
# Optional: --roughness= (floor roughness, default 0.02), --min-red=.
# PASS if hybrid is red (excess >= --min-red, default 0.03 linear) and Off is not (excess < 0.01).
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_hybrid_reflection_check.gd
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
var _sum := 0.0
var _count := 0
var _results: Array[float] = []
var _min_red := 0.03
var _roughness := 0.02
var _mirror_point := Vector3(0, -4, -6)

func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--min-red="):
			_min_red = float(a.substr(10))
		elif a.begins_with("--roughness="):
			_roughness = float(a.substr(12))
	root.size = Vector2i(320, 180)
	var floor_mi := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(40, 40)
	floor_mi.mesh = plane
	var fm := StandardMaterial3D.new()
	fm.albedo_color = Color(0.9, 0.9, 0.9)
	fm.metallic = 1.0
	fm.roughness = _roughness
	floor_mi.material_override = fm
	root.add_child(floor_mi)
	var sphere := MeshInstance3D.new()
	var sm := SphereMesh.new()
	sm.radius = 1.0
	sm.height = 2.0
	sphere.mesh = sm
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(1.0, 0.05, 0.05)
	m.emission_enabled = true
	m.emission = Color(1.0, 0.05, 0.05)
	m.emission_energy_multiplier = 1.0
	sphere.material_override = m
	sphere.position = Vector3(0, 4, -6)
	root.add_child(sphere)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	sun.light_energy = 1.0
	root.add_child(sun)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.08, 0.08, 0.1)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.3, 0.3, 0.35)
	env.ssr_enabled = true
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	_cam = Camera3D.new()
	_cam.fov = 70.0
	root.add_child(_cam)
	# _initialize runs before the root is in the tree, so look_at() would log "Node not inside tree".
	_cam.look_at_from_position(Vector3(0, 1.5, 0), Vector3(0, 0, -3))
	RenderingServer.set_raytracing_mode(CASES[0]["mode"])

func _lin(c: Color) -> float:
	return c.srgb_to_linear().r - 0.5 * (c.srgb_to_linear().g + c.srgb_to_linear().b)

func _patch(img: Image) -> float:
	var p := _cam.unproject_position(_mirror_point)
	var total := 0.0
	var n := 0
	for y in range(int(p.y) - 6, int(p.y) + 7):
		for x in range(int(p.x) - 6, int(p.x) + 7):
			if x >= 0 and y >= 0 and x < img.get_width() and y < img.get_height():
				total += _lin(img.get_pixel(x, y))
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
		_sum += _patch(root.get_texture().get_image())
		_count += 1
		if _count >= MEASURE:
			var v := _sum / float(_count)
			_results.append(v)
			print("%-8s red excess at the mirrored sphere %.4f" % [CASES[_case]["name"], v])
			if _case == 0:
				root.get_texture().get_image().save_png("/tmp/hybrid_off.png")
			_case += 1
			if _case >= CASES.size():
				root.get_texture().get_image().save_png("/tmp/hybrid_on.png")
				if _results[1] >= _min_red and _results[0] < 0.01:
					print("PASS: hybrid shows the off-screen sphere (%.4f), plain raster does not (%.4f)" % [_results[1], _results[0]])
					quit()
				else:
					print("FAIL: off %.4f (want < 0.01), hybrid %.4f (want >= %.3f)" % [_results[0], _results[1], _min_red])
					quit(1)
				return false
			RenderingServer.set_raytracing_mode(CASES[_case]["mode"])
			_frame = 0
			_sum = 0.0
			_count = 0
			_ready_frames = 0
	return false
