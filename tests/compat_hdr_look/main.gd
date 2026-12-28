extends SceneTree

# Measures the two things rendering/gl_compatibility/hdr_look changes in the Compatibility renderer:
#  1. sky light above 1.0: a rough mirror sphere under a sky of energy 4 must come out brighter than one
#     under a sky of energy 1 (with the old 10 bit radiance cube both clip at 1.0).
#  2. glow reach: a small bright dot must glow far beyond its own size (seven levels), not only next to it.
# Prints "METRIC name value" lines and "RESULT: PASS|FAIL" for the mode given as user argument: old or hdr.

var _mode := "old"
var _env: Environment
var _sky_mat: ProceduralSkyMaterial
var _sphere: MeshInstance3D
var _dot: MeshInstance3D
var _sky_low := 0.0
var _sky_high := 0.0

func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		_mode = a
	_env = Environment.new()
	_env.background_mode = Environment.BG_COLOR
	_env.background_color = Color.BLACK
	var sky := Sky.new()
	var sky_mat := ProceduralSkyMaterial.new()
	sky_mat.sky_top_color = Color.WHITE
	sky_mat.sky_horizon_color = Color.WHITE
	sky_mat.ground_bottom_color = Color.WHITE
	sky_mat.ground_horizon_color = Color.WHITE
	sky.sky_material = sky_mat
	sky.process_mode = Sky.PROCESS_MODE_REALTIME
	_sky_mat = sky_mat
	_env.sky = sky
	_env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	_env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	_env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = _env
	root.add_child(we)
	var cam := Camera3D.new()
	root.add_child(cam)
	cam.position = Vector3(0, 0, 4)
	_sphere = MeshInstance3D.new()
	var sm := SphereMesh.new()
	_sphere.mesh = sm
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.2, 0.2, 0.2)
	mat.metallic = 1.0
	mat.roughness = 0.5
	_sphere.material_override = mat
	root.add_child(_sphere)
	_dot = MeshInstance3D.new()
	var qm := QuadMesh.new()
	qm.size = Vector2(0.12, 0.12)
	_dot.mesh = qm
	var dm := StandardMaterial3D.new()
	dm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	dm.albedo_color = Color(30, 30, 30)
	_dot.material_override = dm
	_dot.visible = false
	root.add_child(_dot)
	_run()

func _frames(n: int) -> void:
	for i in n:
		await RenderingServer.frame_post_draw

func _run() -> void:
	await _frames(5)
	_sky_low = _mean_centre()
	_sky_mat.sky_energy_multiplier = 4.0
	await _frames(5)
	_sky_high = _mean_centre()
	_sphere.visible = false
	_dot.visible = true
	_env.sky = null
	_env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	_env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	_env.ambient_light_color = Color.BLACK
	_env.glow_enabled = true
	_env.glow_intensity = 1.0
	_env.glow_bloom = 0.0
	_env.glow_hdr_threshold = 1.0
	_env.glow_blend_mode = Environment.GLOW_BLEND_MODE_ADDITIVE
	for i in 7:
		_env.set_glow_level(i, 1.0)
	await _frames(8)
	var img := root.get_texture().get_image()
	img = img.get_region(Rect2i((img.get_width() - 256) / 2, (img.get_height() - 256) / 2, 256, 256))
	if OS.has_environment("HDR_TEST_PNG"):
		img.save_png(OS.get_environment("HDR_TEST_PNG"))
	# Brightness 30 pixels away from the dot (its own size is about 15 pixels).
	var ratio := img.get_pixel(128 + 30, 128).get_luminance()
	var tail := img.get_pixel(128 + 100, 128).get_luminance()
	print("METRIC glow_at_50px ", img.get_pixel(128 + 50, 128).get_luminance(), " glow_at_20px ", img.get_pixel(128 + 20, 128).get_luminance())
	print("METRIC sky_energy1 ", _sky_low)
	print("METRIC sky_energy4 ", _sky_high)
	print("METRIC glow_at_30px ", ratio)
	print("METRIC glow_at_100px ", tail)
	var sky_ok := _sky_high > _sky_low * 1.4
	# The glow is built from linear brightness: the widest levels still contribute at 100 px (Forward+ gives about 0.22 here).
	var glow_ok := ratio > 0.02 and tail > 0.05
	if _mode == "old":
		sky_ok = not sky_ok
		glow_ok = not (ratio > 0.02)
	print("RESULT: ", "PASS" if sky_ok and glow_ok else "FAIL")
	quit(0 if sky_ok and glow_ok else 1)

func _mean_centre() -> float:
	var img := root.get_texture().get_image()
	img = img.get_region(Rect2i((img.get_width() - 256) / 2, (img.get_height() - 256) / 2, 256, 256))
	var sum := 0.0
	for y in range(110, 146, 4):
		for x in range(110, 146, 4):
			sum += img.get_pixel(x, y).get_luminance()
	return sum / 81.0
