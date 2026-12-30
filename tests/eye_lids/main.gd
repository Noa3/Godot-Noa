extends Node3D

# EyeMaterial eyelid shading on a sphere. Prints "EYE <case> ..." lines.
#
# Cases (--case=<name>, default all):
#   lids:    luminance profile of the sclera from the lower to the upper lid with lid_shadow_strength 0 and 1 (ratio = the lid shade).
#   gaze:    the same with the eye turned up by 20 degrees: with gaze_degrees = (0, 20) the ratio profile must stay where it was
#            (the lids belong to the head), with gaze_degrees = 0 it moves with the eye.
#   shade:   sclera_shade_texture: a flat 0.6 texture must give 0.6 of the light (strength 1) and 0.8 (strength 0.5), and no texture
#            changes nothing; a texture that is 0.5 on the left half and 1 on the right half gives the left/right ratio 0.5.
#            "EYE shade ... ok=true" in every renderer (the Compatibility factor).
#   refract: the iris shift for the eye seen from 40 degrees to the side, with cornea_refraction_index 1.0 and 1.336.
# Options: --frames=N --out=<prefix> (saves pictures)

var args := {}

func arg(name: String, default: Variant) -> Variant:
	return args.get(name, default)

func _render(frames: int) -> Image:
	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()

func _lum(c: Color) -> float:
	return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b

# Eye sphere whose iris faces the camera: SphereMesh has u = 0.5 at -Z, so it is turned by 180 degrees about Y; model space forward = -Z.
func _eye(shade: float, tilt_deg: float, gaze_pitch: float, extra := {}) -> MeshInstance3D:
	var m: ShaderMaterial = ClassDB.instantiate("EyeMaterial")
	m.set_shader_parameter("iris_radius", 0.01)   # no visible iris: the profile is measured on sclera only
	m.set_shader_parameter("sclera_color", Color(0.9, 0.9, 0.9))
	m.set_shader_parameter("eye_forward", Vector3(0, 0, -1))
	m.set_shader_parameter("lid_shadow_strength", shade)
	m.set_shader_parameter("gaze_degrees", Vector2(0, gaze_pitch))
	for k in extra:
		m.set_shader_parameter(k, extra[k])
	var mi := MeshInstance3D.new()
	var sm := SphereMesh.new()
	sm.radius = 1.0
	sm.height = 2.0
	sm.radial_segments = 96
	sm.rings = 48
	mi.mesh = sm
	mi.material_override = m
	mi.position = Vector3(0, 0, -8)
	# Y by 180 degrees turns the iris to the camera; then the eye is turned up by tilt_deg about X (positive = looks up).
	mi.basis = Basis(Vector3.RIGHT, deg_to_rad(-tilt_deg)) * Basis(Vector3.UP, PI)
	add_child(mi)
	return mi

func _setup() -> Camera3D:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 0.3
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.fov = 20.0
	add_child(cam)
	cam.current = true
	var l := DirectionalLight3D.new()
	l.rotation_degrees = Vector3(-35, 0, 0)   # from above and in front
	l.light_energy = 1.2
	add_child(l)
	return cam

# Luminance on a vertical line 0.45 radii right of the middle (next to the pupil, on sclera) at screen elevations e (degrees).
func _profile(im: Image, cam: Camera3D, elevs: Array) -> Array:
	var c := cam.unproject_position(Vector3(0, 0, -8))
	var rad := cam.unproject_position(Vector3(1, 0, -8)).x - c.x
	var out := []
	for e in elevs:
		var y := c.y - sin(deg_to_rad(e)) * rad
		out.append(_lum(im.get_pixel(int(c.x + 0.45 * rad), int(y)).srgb_to_linear()))
	return out

func _profile_ratio(frames: int, cam: Camera3D, tilt: float, gaze: float, elevs: Array) -> Array:
	var eye := _eye(0.0, tilt, gaze)
	var a := _profile(await _render(frames), cam, elevs)
	eye.queue_free()
	await get_tree().process_frame
	eye = _eye(1.0, tilt, gaze)
	var b := _profile(await _render(frames), cam, elevs)
	eye.queue_free()
	await get_tree().process_frame
	var r := []
	for i in elevs.size():
		r.append(b[i] / maxf(a[i], 1e-6))
	return r

func _fmt(a: Array) -> String:
	var s := ""
	for v in a:
		s += " %.3f" % v
	return s

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv: PackedStringArray = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	var frames := int(arg("frames", 6))
	var cam := _setup()
	var which: String = arg("case", "all")
	var elevs := [-50, -35, -25, -10, 0, 10, 25, 35, 50]
	if args.has("shot"):
		_eye(float(arg("shot", 1)), 0.0, 0.0)
		(await _render(frames)).save_png(str(arg("out", "/tmp/eye")) + "_shot.png")
		get_tree().quit()
		return
	if which in ["all", "lids"]:
		print("EYE lids elev=" + _fmt(elevs) + "\nEYE lids shade_ratio=" + _fmt(await _profile_ratio(frames, cam, 0.0, 0.0, elevs)))
	if which in ["all", "gaze"]:
		print("EYE gaze up20 gaze_degrees=20 ratio=" + _fmt(await _profile_ratio(frames, cam, 20.0, 20.0, elevs)))
		print("EYE gaze up20 gaze_degrees=0  ratio=" + _fmt(await _profile_ratio(frames, cam, 20.0, 0.0, elevs)))
	if which in ["all", "shade"]:
		var c := cam.unproject_position(Vector3(0, 0, -8))
		var rad := cam.unproject_position(Vector3(1, 0, -8)).x - c.x
		var flat := Image.create(4, 4, false, Image.FORMAT_RGB8)
		flat.fill(Color(0.6, 0.6, 0.6))
		var split := Image.create(8, 4, false, Image.FORMAT_RGB8)
		for y in 4:
			for x in 8:
				split.set_pixel(x, y, Color(0.5, 0.5, 0.5) if x < 4 else Color(1, 1, 1))
		var results := {}
		var cases := {
			"none": {},
			"flat_1": {"sclera_shade_texture": ImageTexture.create_from_image(flat)},
			"flat_half": {"sclera_shade_texture": ImageTexture.create_from_image(flat), "sclera_shade_strength": 0.5},
			"split": {"sclera_shade_texture": ImageTexture.create_from_image(split)},
		}
		for k in cases:
			var eye := _eye(0.0, 0.0, 0.0, cases[k])
			var im := await _render(frames)
			var lum_r := _lum(im.get_pixel(int(c.x + 0.45 * rad), int(c.y)).srgb_to_linear())
			var lum_l := _lum(im.get_pixel(int(c.x - 0.45 * rad), int(c.y)).srgb_to_linear())
			results[k] = [lum_l, lum_r]
			eye.queue_free()
			await get_tree().process_frame
		var base: float = results["none"][1]
		var f1: float = results["flat_1"][1] / base
		var fh: float = results["flat_half"][1] / base
		var lr: float = results["split"][0] / results["split"][1]
		var base_lr: float = results["none"][0] / results["none"][1]
		var ok: bool = absf(f1 - 0.6) < 0.02 and absf(fh - 0.8) < 0.02 and absf(lr / base_lr - 0.5) < 0.03
		print("EYE shade flat_1=%.3f (0.6) flat_half=%.3f (0.8) split_left_over_right=%.3f (base %.3f) ok=%s" % [f1, fh, lr, base_lr, str(ok)])
	if which in ["all", "refract"]:
		for n in [1.0, 1.336]:
			var eye := _eye(0.0, 0.0, 0.0, {"iris_radius": 0.2, "iris_depth": 0.06, "cornea_refraction_index": n, "pupil_size": 0.5, "limbal_ring": 0.0, "iris_color_inner": Color(0.55, 0.45, 0.35), "iris_color_outer": Color(0.45, 0.55, 0.45)})
			eye.basis = Basis(Vector3.UP, deg_to_rad(180.0 + 40.0))
			var im := await _render(frames)
			if args.has("out"):
				im.save_png("%s_refract_%s.png" % [arg("out", "/tmp/eye"), str(n)])
			# Center of the dark pupil (the only dark pixels: the iris colors are light and the limbal ring is off, so that darker iris shades in one renderer
			# are not counted as pupil) relative to the center of the iris disc.
			var c := cam.unproject_position(Vector3(0, 0, -8))
			var best := Vector2()
			var dark := 1e9
			var sum := Vector2()
			var cnt := 0.0
			for y in range(int(c.y) - 90, int(c.y) + 90):
				for x in range(int(c.x) - 90, int(c.x) + 90):
					var l := _lum(im.get_pixel(x, y).srgb_to_linear())
					if l < 0.01:
						sum += Vector2(x, y)
						cnt += 1.0
			var pup := sum / maxf(cnt, 1.0)
			print("EYE refract index=%.3f pupil_offset_px=%.2f dark_pixels=%d" % [n, pup.x - c.x, int(cnt)])
			eye.queue_free()
			await get_tree().process_frame
	get_tree().quit()
