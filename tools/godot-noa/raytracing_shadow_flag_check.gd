# Shadow check for rendering/pathtracing/shadow_rays_hardware_opaque (GodotN).
#
# A white floor under a sun with four casters 3 m above it: a solid box, a cut-out quad (the left half of its texture is opaque,
# the right half is empty), a blended red quad (alpha 0.5, a tinted shadow) and a box that only casts shadows (not drawn).
# The script prints the mean linear brightness of the shadow patch under each caster and of a lit patch, and can save the picture.
# Run it twice, with --hw=0 and --hw=1: the numbers and the picture must match (up to noise in the blended shadow).
#
#   godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_shadow_flag_check.gd -- [--hw=0|1] [--simple=0|1] [--png=<file>] [--solid=N]
#
# --solid=N adds N x N small solid boxes far from the casters (more solid geometry for the rays to pass; the bench uses the same
# option). Output: one "SHADOWFLAG hw=<..> lit=<..> solid=<..> cutout_opaque=<..> cutout_gap=<..> blended=<r,g,b> shadow_only=<..>" line.
extends SceneTree

var _frames := 0
var _ready_streak := 0
var _since_ready := 0
var _wait_start_msec := 0
var _last_wait_report := 0
var _cam: Camera3D

const CASTER_Y := 3.0
const SHADOW_DZ := -2.52 # 3 m / tan(50 degrees), toward -z

func _arg(name: String, fallback: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--%s=" % name):
			return a.substr(name.length() + 3)
	return fallback

func _cutout_texture() -> ImageTexture:
	var img := Image.create_empty(64, 64, false, Image.FORMAT_RGBA8)
	img.fill(Color(0.2, 0.6, 0.2, 0.0))
	for y in 64:
		for x in 32:
			img.set_pixel(x, y, Color(0.2, 0.6, 0.2, 1.0))
	return ImageTexture.create_from_image(img)

func _initialize() -> void:
	ProjectSettings.set_setting("rendering/pathtracing/shadow_rays_hardware_opaque", _arg("hw", "0") == "1")
	# --simple=1: the ray query shadows (rendering/pathtracing/use_simple_shadows) instead of the shadow ray pipeline.
	ProjectSettings.set_setting("rendering/pathtracing/use_simple_shadows", _arg("simple", "0") == "1")
	_cam = Camera3D.new()
	_cam.fov = 50
	root.add_child(_cam)
	_cam.look_at_from_position(Vector3(0, 30, 6), Vector3(0, 0, -2))

	var ground := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(60, 60)
	ground.mesh = pm
	var gm := StandardMaterial3D.new()
	gm.albedo_color = Color(0.9, 0.9, 0.9)
	ground.material_override = gm
	root.add_child(ground)

	# Solid box.
	var box := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = Vector3(1.6, 0.4, 1.6)
	box.mesh = bm
	box.position = Vector3(-6, CASTER_Y, 0)
	root.add_child(box)

	# Cut-out quad, horizontal: the left half (x < center) casts a shadow, the right half does not.
	var cut := MeshInstance3D.new()
	var cq := PlaneMesh.new()
	cq.size = Vector2(3.2, 1.6)
	cut.mesh = cq
	cut.position = Vector3(-1.5, CASTER_Y, 0)
	var cm := StandardMaterial3D.new()
	cm.albedo_texture = _cutout_texture()
	cm.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR
	cm.alpha_scissor_threshold = 0.5
	cm.cull_mode = BaseMaterial3D.CULL_DISABLED
	cut.material_override = cm
	root.add_child(cut)

	# Blended red quad: half of the light passes with a red tint.
	var bl := MeshInstance3D.new()
	var bq := PlaneMesh.new()
	bq.size = Vector2(1.6, 1.6)
	bl.mesh = bq
	bl.position = Vector3(3, CASTER_Y, 0)
	var blm := StandardMaterial3D.new()
	blm.albedo_color = Color(1.0, 0.1, 0.1, 0.5)
	blm.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	blm.cull_mode = BaseMaterial3D.CULL_DISABLED
	bl.material_override = blm
	root.add_child(bl)

	# Shadow-only box (not drawn, casts a shadow).
	var so := MeshInstance3D.new()
	so.mesh = bm
	so.position = Vector3(7, CASTER_Y, 0)
	so.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_SHADOWS_ONLY
	root.add_child(so)

	var n := int(_arg("solid", "0"))
	if n > 0:
		var small := BoxMesh.new()
		small.size = Vector3(0.5, 0.5, 0.5)
		var mat := StandardMaterial3D.new()
		mat.albedo_color = Color(0.5, 0.5, 0.6)
		for i in n:
			for j in n:
				var m := MeshInstance3D.new()
				m.mesh = small
				m.material_override = mat
				m.position = Vector3(-12.0 + 24.0 * float(i) / float(maxi(n - 1, 1)), 0.25, -14.0 - 10.0 * float(j) / float(maxi(n - 1, 1)))
				root.add_child(m)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 0, 0)
	sun.light_energy = 1.2
	sun.shadow_enabled = true
	root.add_child(sun)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.02, 0.02, 0.03)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.2, 0.2, 0.25)
	env.ambient_light_energy = 0.3
	we.environment = env
	root.add_child(we)

func _patch(img: Image, world: Vector3, r: int) -> Color:
	var c := _cam.unproject_position(world)
	var sum := Color(0, 0, 0)
	var n := 0
	for y in range(int(c.y) - r, int(c.y) + r + 1):
		for x in range(int(c.x) - r, int(c.x) + r + 1):
			if x < 0 or y < 0 or x >= img.get_width() or y >= img.get_height():
				continue
			sum += img.get_pixel(x, y).srgb_to_linear()
			n += 1
	return sum / float(maxi(n, 1))

func _lum(c: Color) -> float:
	return c.r * 0.2126 + c.g * 0.7152 + c.b * 0.0722

func _process(_d: float) -> bool:
	if _frames == 0:
		RenderingServer.set_raytracing_mode(2)
	_frames += 1
	# Wait until rendering has been ready for 20 frames in a row, with no hit shader pending (a cold shader cache can take minutes).
	if RenderingServer.get_rendering_not_ready_reasons() != 0 or RenderingServer.get_raytracing_pending_shader_count() != 0:
		_ready_streak = 0
		if _wait_start_msec == 0:
			_wait_start_msec = Time.get_ticks_msec()
		var waited_s := (Time.get_ticks_msec() - _wait_start_msec) / 1000
		if waited_s > 1200:
			print("FAIL: ray tracing shaders were still compiling after 1200 s")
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
	var png := _arg("png", "")
	if png != "":
		img.save_png(png)
	var r := 6
	var lit := _patch(img, Vector3(-10, 0, -2), r)
	var solid := _patch(img, Vector3(-6, 0, SHADOW_DZ), r)
	var cut_opaque := _patch(img, Vector3(-2.3, 0, SHADOW_DZ), r)
	var cut_gap := _patch(img, Vector3(-0.7, 0, SHADOW_DZ), r)
	var blended := _patch(img, Vector3(3, 0, SHADOW_DZ), r)
	var shadow_only := _patch(img, Vector3(7, 0, SHADOW_DZ), r)
	print("SHADOWFLAG hw=%s simple=%s lit=%.4f solid=%.4f cutout_opaque=%.4f cutout_gap=%.4f blended=%.4f,%.4f,%.4f shadow_only=%.4f" % [_arg("hw", "0"), _arg("simple", "0"), _lum(lit), _lum(solid), _lum(cut_opaque), _lum(cut_gap), blended.r, blended.g, blended.b, _lum(shadow_only)])
	quit()
	return false
