extends Node3D
# Height map self-shadow test. A plane with ridges and grooves (a height map of vertical stripes, 8 periods over the
# plane), seen from straight above, lit by one sun from the +X side. With heightmap_self_shadow the part of every
# groove next to the foot of a ridge must be dark, the tops of the ridges must not change, and a material without
# the switch must render as before.
# Options: --elev=<sun elevation degrees, default 50>  --steps=<n>  --strength=<0..1>  --scale=<heightmap scale>  --sun=-1 (light from -X)
#   --allow=0|1 (BaseMaterial3D.set_heightmap_self_shadow_allowed before the run)  --psetting=0|1 (project setting rendering/textures/height_map/self_shadow_allowed)
#   --level=low|medium|high|ultra (RenderQuality level; low switches the effect off)  --toggle (after the on image: switch the global switch off, then on again at runtime, and compare)
#   --dist=<camera distance, default 20; larger = smaller grooves on the screen>  --tilt=<camera degrees from the normal, default 0>  --nosun (no directional light)  --out=<png prefix>  --point (a point light instead of the sun)  --energy=<sun energy, default 1.5>  --stripes-v (stripes along the sun, no shadow expected)  --bricks (brick wall look, for the eye)  --shadow (the sun casts shadows: in Compatibility that is a pass of its own)

const N := 512
const PERIODS := 8

var stripes_v := false

func _height() -> Image:
	var img := Image.create(N, N, true, Image.FORMAT_RGBA8)
	for y in N:
		for x in N:
			var f := fposmod(float(y if stripes_v else x) * PERIODS / N, 1.0)
			var h := 1.0 if f < 0.5 else 0.0
			img.set_pixel(x, y, Color(h, h, h, 1.0))
	img.generate_mipmaps()
	return img

# Bricks with mortar: returns [height image, albedo image]. Used with --bricks for a look at a realistic surface.
func _bricks() -> Array:
	var hi := Image.create(N, N, true, Image.FORMAT_RGBA8)
	var al := Image.create(N, N, true, Image.FORMAT_RGBA8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var rows := 8
	var cols := 4
	var levels := []
	var tints := []
	for i in rows * (cols + 1):
		levels.append(rng.randf_range(0.7, 1.0))
		tints.append(rng.randf_range(0.75, 1.1))
	for y in N:
		var r := int(y * rows / N)
		var ry := float(y * rows) / N - r
		for x in N:
			var xx := float(x * cols) / N + (0.5 if r % 2 == 1 else 0.0)
			var c := int(floor(xx))
			var rx := xx - c
			var brick := ry > 0.12 and rx > 0.06
			var h := 0.0
			var col := Color(0.35, 0.34, 0.32)
			if brick:
				var k: int = r * (cols + 1) + (c % (cols + 1))
				h = levels[k]
				var t: float = tints[k]
				col = Color(0.55 * t, 0.22 * t, 0.15 * t)
			hi.set_pixel(x, y, Color(h, h, h, 1.0))
			al.set_pixel(x, y, col)
	hi.generate_mipmaps()
	al.generate_mipmaps()
	return [hi, al]

func _profile(img: Image) -> PackedFloat32Array:
	# Mean luminance over the center rows, in the 16 bins of one stripe period, averaged over the periods of the plane.
	var bins := PackedFloat32Array()
	bins.resize(16)
	var cnt := PackedFloat32Array()
	cnt.resize(16)
	var w := img.get_width()
	var h := img.get_height()
	var left := 0
	var right := w - 1
	while left < w and img.get_pixel(left, h / 2).get_luminance() < 0.3:
		left += 1
	while right > 0 and img.get_pixel(right, h / 2).get_luminance() < 0.3:
		right -= 1
	var period_px := float(right - left + 1) / PERIODS
	for y in range(h / 2 - 100, h / 2 + 100):
		for x in range(left + 2, right - 1):
			var f := fposmod((x - left) / period_px, 1.0)
			var b := int(f * 16.0)
			bins[b] += img.get_pixel(x, y).get_luminance()
			cnt[b] += 1.0
	for i in 16:
		bins[i] /= maxf(cnt[i], 1.0)
	return bins

func _diff(a: Image, b: Image) -> float:
	var s := 0.0
	for y in 600:
		for x in 800:
			s += absf(a.get_pixel(x, y).get_luminance() - b.get_pixel(x, y).get_luminance())
	return s / 480000.0

func _ready() -> void:
	var elev := 50.0
	var steps := 8
	var strength := 1.0
	var hscale := 6.0
	var sun_side := 1.0
	var tilt := 0.0
	var use_sun := true
	var point := false
	var shadow := false
	var bricks := false
	var energy := 1.5
	var out := "/tmp/pss"
	var allow := -1
	var psetting := -1
	var level := ""
	var toggle := false
	var dist := 20.0
	var frames := 4
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--elev="):
			elev = float(a.substr(7))
		elif a.begins_with("--steps="):
			steps = int(a.substr(8))
		elif a.begins_with("--strength="):
			strength = float(a.substr(11))
		elif a.begins_with("--scale="):
			hscale = float(a.substr(8))
		elif a.begins_with("--sun="):
			sun_side = float(a.substr(6))
		elif a.begins_with("--tilt="):
			tilt = float(a.substr(7))
		elif a == "--nosun":
			use_sun = false
		elif a == "--point":
			point = true
		elif a.begins_with("--energy="):
			energy = float(a.substr(9))
		elif a == "--stripes-v":
			stripes_v = true
		elif a == "--bricks":
			bricks = true
		elif a == "--shadow":
			shadow = true
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--allow="):
			allow = int(a.substr(8))
		elif a.begins_with("--psetting="):
			psetting = int(a.substr(11))
		elif a.begins_with("--level="):
			level = a.substr(8)
		elif a == "--toggle":
			toggle = true
		elif a.begins_with("--dist="):
			dist = float(a.substr(7))
	var vp := SubViewport.new()
	vp.size = Vector2i(800, 600)
	vp.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(vp)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.1, 0.1, 0.1)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 0.15
	var cam := Camera3D.new()
	cam.environment = env
	cam.fov = 20.0
	vp.add_child(cam)
	var d := dist
	cam.position = Vector3(0, d * cos(deg_to_rad(tilt)), d * sin(deg_to_rad(tilt)))
	cam.look_at(Vector3.ZERO, Vector3(0, 0, -1))
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.8, 0.8, 0.8)
	mat.roughness = 1.0
	mat.heightmap_enabled = true
	if bricks:
		var bi := _bricks()
		mat.heightmap_texture = ImageTexture.create_from_image(bi[0])
		mat.albedo_texture = ImageTexture.create_from_image(bi[1])
		mat.albedo_color = Color(1, 1, 1)
		mat.uv1_scale = Vector3(3, 3, 1)
	else:
		mat.heightmap_texture = ImageTexture.create_from_image(_height())
	mat.heightmap_scale = hscale
	mat.heightmap_deep_parallax = true
	mat.heightmap_min_layers = 16
	mat.heightmap_max_layers = 32
	mat.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS
	var plane := PlaneMesh.new()
	plane.size = Vector2(4.0, 4.0)
	var mi := MeshInstance3D.new()
	mi.mesh = plane
	mi.material_override = mat
	vp.add_child(mi)
	# The plane must fill half of the image width: fov 20 at distance 20 sees 7.05 units across the height, 9.4 across the width
	# -> 4 units = 42 percent. Scale the plane to 50 percent.
	mi.scale = Vector3(1.1, 1, 1.1)
	if use_sun:
		var light: Light3D
		if point:
			var o := OmniLight3D.new()
			o.omni_range = 100.0
			o.light_energy = 400.0
			light = o
		else:
			light = DirectionalLight3D.new()
			light.light_energy = energy
			light.shadow_enabled = shadow
		vp.add_child(light)
		var ang := deg_to_rad(elev)
		var pos := Vector3(cos(ang) * sun_side, sin(ang), 0.0) * (10.0 if point else 1.0)
		light.look_at_from_position(pos, Vector3.ZERO)
	for i in frames:
		await get_tree().process_frame
	var off := vp.get_texture().get_image()
	off.save_png(out + "_off.png")
	if allow >= 0:
		BaseMaterial3D.set_heightmap_self_shadow_allowed(allow == 1)
	if psetting >= 0:
		ProjectSettings.set_setting("rendering/textures/height_map/self_shadow_allowed", psetting == 1)
	if level != "":
		var lv := {"low": RenderQuality.LEVEL_LOW, "medium": RenderQuality.LEVEL_MEDIUM, "high": RenderQuality.LEVEL_HIGH, "ultra": RenderQuality.LEVEL_ULTRA}
		RenderQuality.set_level(lv[level])
	mat.heightmap_self_shadow = true
	mat.heightmap_self_shadow_steps = steps
	mat.heightmap_self_shadow_strength = strength
	for i in frames:
		await get_tree().process_frame
	var on := vp.get_texture().get_image()
	on.save_png(out + "_on.png")
	var po := _profile(off)
	var pn := _profile(on)
	var s_off := ""
	var s_on := ""
	for i in 16:
		s_off += "%.3f " % po[i]
		s_on += "%.3f " % pn[i]
	print("PSS elev=%.0f steps=%d strength=%.2f scale=%.1f sun=%s" % [elev, steps, strength, hscale, str(use_sun)])
	print("PSS profile off: " + s_off)
	print("PSS profile on:  " + s_on)
	var dsum := 0.0
	for y in 600:
		for x in 800:
			dsum += absf(off.get_pixel(x, y).get_luminance() - on.get_pixel(x, y).get_luminance())
	print("PSS mean_abs_diff_off_on=%.5f" % (dsum / 480000.0))
	print("PSS allowed=%s" % str(BaseMaterial3D.is_heightmap_self_shadow_allowed()))
	if toggle:
		# Runtime switch: off must give the off picture, on again the on picture.
		BaseMaterial3D.set_heightmap_self_shadow_allowed(false)
		for i in frames:
			await get_tree().process_frame
		var sw_off := vp.get_texture().get_image()
		BaseMaterial3D.set_heightmap_self_shadow_allowed(true)
		for i in frames:
			await get_tree().process_frame
		var sw_on := vp.get_texture().get_image()
		ProjectSettings.set_setting("rendering/textures/height_map/self_shadow_allowed", false)
		for i in frames:
			await get_tree().process_frame
		var ps_off := vp.get_texture().get_image()
		ProjectSettings.set_setting("rendering/textures/height_map/self_shadow_allowed", true)
		for i in frames:
			await get_tree().process_frame
		var ps_on := vp.get_texture().get_image()
		print("PSS toggle: api off vs off=%.5f  api on vs on=%.5f  setting off vs off=%.5f  setting on vs on=%.5f" % [_diff(sw_off, off), _diff(sw_on, on), _diff(ps_off, off), _diff(ps_on, on)])
	get_tree().quit()
