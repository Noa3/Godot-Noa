extends Node3D

# SheenMaterial in all renderers: a sphere with black albedo (so that only the sheen term and the diffuse of the base show) lit by one
# directional light from the front-left. Prints the mean linear colour of the whole disc and of three patches (middle, 60 and 80
# degrees from the view axis, on the side where the sheen lies), and the colour of the sheen for a gray and a colored sheen_color. The values must agree in Forward+,
# Mobile and Compatibility ("SHEEN gray=... patch=..."), and a gray sheen must render gray.
# User arguments (after "--"): --frames=N

var _last_r := 0.0
var _last_b := 0.0

func _frames(n: int) -> void:
	for i in n:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw

func _lin(img: Image, x: int, y: int, r := 3) -> Color:
	var c := Vector3()
	var n := 0
	for dy in range(-r, r + 1):
		for dx in range(-r, r + 1):
			var p := img.get_pixel(x + dx, y + dy).srgb_to_linear()
			c += Vector3(p.r, p.g, p.b)
			n += 1
	c /= n
	return Color(c.x, c.y, c.z)

func _ready() -> void:
	var frames := 20
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--frames="):
			frames = int(a.substr(9))
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 6)
	cam.fov = 20
	add_child(cam)
	var light := DirectionalLight3D.new()
	light.shadow_enabled = false
	light.light_energy = 1.0
	light.look_at_from_position(Vector3(-3, 1, 4), Vector3.ZERO)
	add_child(light)
	var mi := MeshInstance3D.new()
	var sm := SphereMesh.new()
	sm.radius = 1.0
	sm.height = 2.0
	sm.radial_segments = 96
	sm.rings = 48
	mi.mesh = sm
	var mat = ClassDB.instantiate("SheenMaterial")
	mat.set_shader_parameter("albedo", Color(0, 0, 0))
	mat.set_shader_parameter("sheen_strength", 1.0)
	mat.set_shader_parameter("sheen_roughness", 0.35)
	mi.material_override = mat
	add_child(mi)
	var grey_ok := false
	var cases := {"gray": Color(0.5, 0.5, 0.5), "red": Color(0.9, 0.2, 0.1)}
	for k in cases:
		mat.set_shader_parameter("sheen_color", cases[k])
		await _frames(frames)
		var img := get_viewport().get_texture().get_image()
		var c := Vector2(img.get_width() / 2.0, img.get_height() / 2.0)
		# pixels per radius: the sphere (radius 1 at 6 m, fov 20) fills about 0.5 / tan(10 deg)... measure from the picture instead
		var r := 0
		for x in range(int(c.x), img.get_width()):
			if _lin(img, x, int(c.y), 0).get_luminance() > 0.0005 or x == int(c.x):
				r = x - int(c.x)
		var out := "SHEEN %s sheen_color=(%.2f, %.2f, %.2f)" % [k, cases[k].r, cases[k].g, cases[k].b]
		for deg in [45, 65, 72, 80]:
			# the sheen peaks where the surface turns away from the half vector, on the right side for this light
			var px := int(c.x + sin(deg_to_rad(deg)) * r)
			var col := _lin(img, px, int(c.y), 2)
			_last_r = col.r
			_last_b = col.b
			out += " patch%d=(%.4f, %.4f, %.4f)" % [deg, col.r, col.g, col.b]
		print(out)
		if k == "gray":
			grey_ok = absf(_last_r - _last_b) < 0.0005
	print("SHEEN result grey_is_grey=%s" % grey_ok)
	get_tree().quit()
