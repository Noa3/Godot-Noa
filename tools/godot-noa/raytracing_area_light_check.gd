# Area light check for path tracing (Godot-Noa): an AreaLight3D facing a white diffuse wall 2 m away, rendered by the
# rasterizer (mode 0, LTC) and the path tracer (mode 2), plus the analytic value. Prints for each size:
#   lit       linear luminance of the wall straight in front of the light (mean of a small patch)
#   analytic  the same from the form factor of the rectangle: albedo * pi * energy / area * F, normalized energy
#   penumbra  width (10 % to 90 % of the lit value, in metres on the wall) of the shadow of a half plane that stops the
#             light halfway between light and wall; the penumbra of a light of size s is about 0.8 * s there
# Rows: size_0.5, size_1.5, size_3.0 (normalized energy: a bigger light sends the same power, so the wall gets dimmer
# because the light is no longer a point) and raw_1.5 (area_normalize_energy off: the radiance stays, the power grows with the area).
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_area_light_check.gd
extends SceneTree

# Row format: kind_size_distance_attenuation (kind size = normalized energy, raw = area_normalize_energy off).
# Attenuation "d" leaves attenuation and range at the AreaLight3D defaults (1 and 5, what every user has); keep that row first.
const ROWS := ["size_1.5_2_d", "size_0.5_2_1", "size_1.5_2_1", "size_3.0_2_1", "raw_1.5_2_1", "size_1.5_1_1", "size_1.5_4_1", "size_1.5_1_2", "size_1.5_2_2", "size_1.5_4_2"]
var _wall_z := -2.0
const ENERGY := 1.0

var _step := 0
var _phase_frames := 0
var _light: AreaLight3D
var _occluder: MeshInstance3D
var _results := {}
var _frame_sum := {}
var _frame_count := 0
const AVERAGE_FRAMES := 32
var _wall: MeshInstance3D

func _initialize() -> void:
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 1.0)
	cam.fov = 60.0
	root.add_child(cam)
	_light = AreaLight3D.new()
	_light.light_energy = ENERGY
	_light.shadow_enabled = true
	root.add_child(_light)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.pathtracing_samples_per_pixel = 4
	env.pathtracing_denoiser = 0
	we.environment = env
	root.add_child(we)
	var wall := MeshInstance3D.new()
	var quad := QuadMesh.new()
	quad.size = Vector2(12, 12)
	wall.mesh = quad
	var wm := StandardMaterial3D.new()
	wm.albedo_color = Color(1, 1, 1)
	wm.roughness = 1.0
	wm.metallic_specular = 0.0
	wall.material_override = wm
	_wall = wall
	root.add_child(wall)
	# Half plane: covers x > 0 halfway between light and wall.
	_occluder = MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = Vector3(60, 60, 0.02)
	_occluder.mesh = box
	_occluder.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_SHADOWS_ONLY # casts the shadow, is not drawn
	root.add_child(_occluder)

# Form factor of a rectangle (half sizes a, b) seen from the point at height h above its corner.
func _corner_ff(a: float, b: float, h: float) -> float:
	var sa := sqrt(a * a + h * h)
	var sb := sqrt(b * b + h * h)
	return (a / sa * atan(b / sa) + b / sb * atan(a / sb)) / (2.0 * PI)

func _analytic(size: float, normalized: bool, d: float) -> float:
	var ff := 4.0 * _corner_ff(size * 0.5, size * 0.5, d)
	var color := PI * ENERGY
	if normalized:
		color /= size * size
	return color * ff

func _apply(v: String) -> void:
	var parts := v.split("_")
	var size := float(parts[1])
	var d := float(parts[2])
	_wall_z = -d
	_wall.position = Vector3(0, 0, _wall_z)
	_occluder.position = Vector3(30.0, 0, _wall_z * 0.5)
	if parts[3] != "d":
		_light.set_param(Light3D.PARAM_RANGE, 50.0) # the window (1 - (d/range)^4)^2 stays 1 here
		_light.set_param(Light3D.PARAM_ATTENUATION, float(parts[3]))
	_light.area_size = Vector2(size, size)
	_light.area_normalize_energy = not v.begins_with("raw")
	_frame_sum.clear()
	_frame_count = 0

func _luma(c: Color) -> float:
	var l := c.srgb_to_linear()
	return l.r * 0.2126 + l.g * 0.7152 + l.b * 0.0722

# Each row is rendered four times: raster and PT, each without and with the half plane (the penumbra is measured as the
# occluded row divided by the free row, so the cosine falloff of the wall cancels).
func _process(_d: float) -> bool:
	if _step >= ROWS.size() * 4:
		_report()
		quit()
		return false
	var v: String = ROWS[_step / 4]
	var mode := 0 if (_step / 2) % 2 == 0 else 2
	var occluded := _step % 2 == 1
	if _phase_frames == 0:
		if not occluded:
			_apply(v)
		_occluder.visible = occluded
		_frame_sum.clear()
		_frame_count = 0
		RenderingServer.set_raytracing_mode(mode)
	_phase_frames += 1
	if _phase_frames < 30:
		return false
	var img := root.get_texture().get_image()
	var w := img.get_width()
	var h := img.get_height()
	var row: PackedFloat32Array = _frame_sum.get("row", PackedFloat32Array())
	if row.is_empty():
		row.resize(w)
	for x in w:
		row[x] += _luma(img.get_pixel(x, h / 2))
	_frame_sum["row"] = row
	_frame_count += 1
	if _frame_count < AVERAGE_FRAMES:
		return false
	for x in w:
		row[x] /= float(_frame_count)
	_results["%s/%d/%d" % [v, mode, 1 if occluded else 0]] = row
	_step += 1
	_phase_frames = 0
	return false

func _metres_per_pixel(d: float) -> float:
	var cam: Camera3D = root.get_camera_3d()
	return 2.0 * (1.0 + d) * tan(deg_to_rad(cam.fov * 0.5)) / float(root.get_texture().get_height())

# Width in metres of the 10 % to 90 % transition of occluded / free. The edge of the half plane lies on the picture's centre
# column, so the 90 % point is searched outwards to the left and the 10 % point to the right of it, on a ratio that is
# averaged over 7 neighbouring pixels (noise on the plateau must not move the 90 % point).
func _penumbra(free: PackedFloat32Array, occ: PackedFloat32Array, d: float) -> float:
	var n := free.size()
	var centre := n / 2
	var mpp := _metres_per_pixel(d)
	var ratio := PackedFloat32Array()
	ratio.resize(n)
	for x in n:
		var a := 0.0
		var b := 0.0
		for k in range(maxi(x - 3, 0), mini(x + 4, n)):
			a += occ[k]
			b += free[k]
		ratio[x] = a / maxf(b, 0.00001)
	var x90 := -1
	var x10 := -1
	var x := centre
	while x > 0:
		if ratio[x] >= 0.9:
			x90 = x
			break
		x -= 1
	x = centre
	while x < n - 1:
		if ratio[x] <= 0.1:
			x10 = x
			break
		x += 1
	return float(x10 - x90) * mpp if x90 >= 0 and x10 >= 0 else -1.0

func _report() -> void:
	print("row                lit raster  lit PT    analytic  analytic*d^(2-att)  PT/raster")
	for v in ROWS:
		var parts: PackedStringArray = v.split("_")
		var size := float(parts[1])
		var d := float(parts[2])
		var att := 1.0 if parts[3] == "d" else float(parts[3])
		var analytic := _analytic(size, not v.begins_with("raw"), d)
		var rfree: PackedFloat32Array = _results["%s/0/0" % v]
		var pfree: PackedFloat32Array = _results["%s/2/0" % v]
		var c := rfree.size() / 2
		var r := 0.0
		var p := 0.0
		for x in range(c - 6, c - 1):
			r += rfree[x] / 5.0
			p += pfree[x] / 5.0
		var ratio := p / maxf(r, 0.00001)
		print("%-18s %.4f      %.4f    %.4f    %.4f              %.2f %s" % [v, r, p, analytic, analytic * pow(d, 2.0 - att), ratio, "OK" if absf(ratio - 1.0) <= 0.1 else "DIFFERS"])
		var rw := _penumbra(rfree, _results["%s/0/1" % v], d)
		var pw := _penumbra(pfree, _results["%s/2/1" % v], d)
		# Profile of occluded / free along the wall (x in metres from the edge), to see where a wrong width comes from.
		var profile := ""
		var mpp := _metres_per_pixel(d)
		var roc: PackedFloat32Array = _results["%s/0/1" % v]
		var poc: PackedFloat32Array = _results["%s/2/1" % v]
		for k in range(-8, 9):
			var px := clampi(c + int(float(k) * 0.25 / mpp), 0, rfree.size() - 1)
			profile += " %+.2f:%.2f/%.2f" % [float(k) * 0.25, roc[px] / maxf(rfree[px], 0.00001), poc[px] / maxf(pfree[px], 0.00001)]
		print("%-18s ratio occluded/free raster/PT at x:%s" % [v, profile])
		print("%-18s penumbra raster %.3f m  PT %.3f m  (about 0.8 * size = %.2f m)  PT/raster %.2f" % [v, rw, pw, 0.8 * size, pw / rw if rw > 0.0 else -1.0])
