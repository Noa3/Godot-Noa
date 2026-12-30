extends Node3D

# 80 % of the picture is dark (0.02), the other 20 % is bright (1.0), both unshaded. With the old reduction the right
# strip of the picture is not measured at 1280x720 (the width is cut from 20 to 2 texels in the second step), so the
# automatic exposure sees only the dark part. With "rendering/camera/auto_exposure/measure_whole_picture" it sees the
# average 0.8 * 0.02 + 0.2 * 1.0 = 0.216 and the exposure is about 10.8 times lower.
# After FRAMES frames the linear value of a pixel in the dark part is printed:  AUTOEXP size=<w>x<h> dark=<value>
# run.sh runs it with the setting off and on and prints the ratio (expected about 1/10.8 = 0.093).
#
# User arguments (after "--"):  --dark=<value> (0.02)  --bright=<value> (1.0)  --flip (bright part on the left, which
# the old reduction measures; then off and on must agree)

const FRAMES := 150

var frame := 0
var probe_x := 0.3

func _quad(x0: float, x1: float, value: float) -> void:
	var q := QuadMesh.new()
	q.size = Vector2(x1 - x0, 2.0)
	var mi := MeshInstance3D.new()
	mi.mesh = q
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.albedo_color = Color(value, value, value).linear_to_srgb() # value is the linear brightness
	mi.material_override = m
	mi.position = Vector3((x0 + x1) * 0.5, 0.0, -1.0)
	add_child(mi)

func _ready() -> void:
	var dark := 0.02
	var bright := 1.0
	var flip := false
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--dark="):
			dark = float(arg.substr(7))
		elif arg.begins_with("--bright="):
			bright = float(arg.substr(9))
		elif arg == "--flip":
			flip = true
	var half_width := 16.0 / 9.0 # fov 90 at distance 1, keep height: the picture spans x in [-16/9, 16/9].
	var split := -half_width + 2.0 * half_width * 0.8
	if flip:
		split = -split
		_quad(-half_width, split, bright)
		_quad(split, half_width, dark)
		probe_x = 0.7
	else:
		_quad(-half_width, split, dark)
		_quad(split, half_width, bright)
	var cam := Camera3D.new()
	cam.fov = 90.0
	var attrs := CameraAttributesPractical.new()
	attrs.auto_exposure_enabled = true
	attrs.auto_exposure_speed = 100.0
	attrs.auto_exposure_min_sensitivity = 0.0
	attrs.auto_exposure_max_sensitivity = 100000.0
	attrs.auto_exposure_scale = 0.4
	cam.attributes = attrs
	add_child(cam)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

func _process(_delta: float) -> void:
	frame += 1
	if frame < FRAMES:
		return
	var img := get_viewport().get_texture().get_image()
	var size := img.get_size()
	var c := img.get_pixel(int(size.x * probe_x), int(size.y * 0.5)).srgb_to_linear()
	print("AUTOEXP size=%dx%d dark=%.6f" % [size.x, size.y, c.r])
	get_tree().quit()
