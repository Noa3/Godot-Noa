# Leaf check for path tracing (GodotN): a big horizontal "leaf" (green, backlight on, double sided) 2 m above a white
# ground under a bright flat sky, no sun. Prints the mean linear brightness of the ground below the leaf and of an open
# patch next to it, and the ratio. Without diffuse transmission the ground under the leaf only sees the sky around the
# leaf's edge; with it, sky light passes through the leaf and tints the ground green.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_leaf_check.gd -- [--dt=0|1] [--bounces=N] [--max_bounces=N]
#
# --dt sets rendering/pathtracing/diffuse_transmission, --bounces sets rendering/pathtracing/max_diffuse_bounces. Both are read
# from the project settings, so run the script once per setting. Prints "under", "open", "under/open" and the green/red ratio
# below the leaf (above 1 = tinted green by the leaf).
extends SceneTree

var _frames := 0
var _ready_streak := 0
var _since_ready := 0
var _wait_start_msec := 0
var _last_wait_report := 0

func _arg(name: String, fallback: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--%s=" % name):
			return a.substr(name.length() + 3)
	return fallback

func _initialize() -> void:
	ProjectSettings.set_setting("rendering/pathtracing/diffuse_transmission", _arg("dt", "0") == "1")
	ProjectSettings.set_setting("rendering/pathtracing/max_diffuse_bounces", int(_arg("bounces", "2")))
	var cam := Camera3D.new()
	cam.fov = 60
	root.add_child(cam)
	var ground := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(40, 40)
	ground.mesh = pm
	var gm := StandardMaterial3D.new()
	gm.albedo_color = Color(0.8, 0.8, 0.8)
	ground.material_override = gm
	root.add_child(ground)
	# The leaf is between the camera and the ground, so the camera sees its top; the ground below it is not visible. Look from the side instead.
	# look_at() needs the node in the tree; this sets position and orientation in one step.
	cam.look_at_from_position(Vector3(0, 1.0, 14.0), Vector3(0, 0.0, 0.0))
	var leaf := MeshInstance3D.new()
	var lm := PlaneMesh.new()
	lm.size = Vector2(8, 8)
	leaf.mesh = lm
	leaf.position = Vector3(-6, 2.0, 0)
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(0.2, 0.7, 0.1)
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	m.backlight_enabled = true
	m.backlight = Color(0.6, 0.6, 0.6)
	leaf.material_override = m
	root.add_child(leaf)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(1, 1, 1)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 1.0
	env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	we.environment = env
	root.add_child(we)

func _region(img: Image, c: Vector2, r: int) -> Color:
	var sum := Color(0, 0, 0)
	var n := 0
	for y in range(int(c.y) - r, int(c.y) + r + 1):
		for x in range(int(c.x) - r, int(c.x) + r + 1):
			sum += img.get_pixel(x, y).srgb_to_linear()
			n += 1
	return sum / float(n)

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
	if _since_ready < 100:
		return false
	var img := root.get_texture().get_image()
	var size := Vector2(img.get_width(), img.get_height())
	var cam := root.get_camera_3d()
	var under := _region(img, cam.unproject_position(Vector3(-6, 0, 0)), 12)
	var open := _region(img, cam.unproject_position(Vector3(6, 0, 0)), 12)
	var lu := under.r * 0.2126 + under.g * 0.7152 + under.b * 0.0722
	var lo := open.r * 0.2126 + open.g * 0.7152 + open.b * 0.0722
	print("dt=%s bounces=%s  under=%.4f open=%.4f under/open=%.3f green/red under=%.3f" % [_arg("dt", "0"), _arg("bounces", "2"), lu, lo, lu / maxf(lo, 1e-5), under.g / maxf(under.r, 1e-5)])
	quit()
	return false
