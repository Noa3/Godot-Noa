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

const ROWS := ["size_0.5", "size_1.5", "size_3.0", "raw_1.5"]
const WALL_Z := -2.0
const ENERGY := 1.0

var _step := 0
var _phase_frames := 0
var _light: AreaLight3D
var _occluder: MeshInstance3D
var _results := {}
var _frame_sum := {}
var _frame_count := 0
const AVERAGE_FRAMES := 32

func _initialize() -> void:
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 1.0)
	cam.fov = 60.0
	root.add_child(cam)
	_light = AreaLight3D.new()
	_light.light_energy = ENERGY
	_light.omni_range = 50.0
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
	wall.position = Vector3(0, 0, WALL_Z)
	root.add_child(wall)
	# Half plane: covers x > 0 halfway between light and wall.
	_occluder = MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = Vector3(6, 6, 0.02)
	_occluder.mesh = box
	_occluder.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_SHADOWS_ONLY # casts the shadow, is not drawn
	_occluder.position = Vector3(3.0, 0, WALL_Z * 0.5)
	root.add_child(_occluder)

# Form factor of a rectangle (half sizes a, b) seen from the point at height h above its corner.
func _corner_ff(a: float, b: float, h: float) -> float:
	var sa := sqrt(a * a + h * h)
	var sb := sqrt(b * b + h * h)
	return (a / sa * atan(b / sa) + b / sb * atan(a / sb)) / (2.0 * PI)

func _analytic(size: float, normalized: bool) -> float:
	var ff := 4.0 * _corner_ff(size * 0.5, size * 0.5, -WALL_Z)
	var color := PI * ENERGY
	if normalized:
		color /= size * size
	return color * ff

func _apply(v: String) -> void:
	var size := float(v.split("_")[1])
	_light.area_size = Vector2(size, size)
	_light.area_normalize_energy = not v.begins_with("raw")
	_frame_sum.clear()
	_frame_count = 0

func _luma(c: Color) -> float:
	var l := c.srgb_to_linear()
	return l.r * 0.2126 + l.g * 0.7152 + l.b * 0.0722

func _process(_d: float) -> bool:
	if _step >= ROWS.size() * 2:
		_report()
		quit()
		return false
	var v: String = ROWS[_step / 2]
	var mode := 0 if _step % 2 == 0 else 2
	if _phase_frames == 0:
		_apply(v)
		RenderingServer.set_raytracing_mode(mode)
	_phase_frames += 1
	if _phase_frames < 6 or RenderingServer.get_rendering_not_ready_reasons() != 0 and _phase_frames < 3000:
		return false
	if _phase_frames < 30:
		return false
	var img := root.get_texture().get_image()
	var w := img.get_width()
	var h := img.get_height()
	# Image row through the middle: the occluder edge (x = 0 in the plane of the light) shows on the wall at x = 0.
	var cam: Camera3D = root.get_camera_3d()
	var row: Array = []
	for x in w:
		row.append(_luma(img.get_pixel(x, h / 2)))
	# Metres per pixel on the wall (vertical fov, square pixels).
	var metres_per_pixel := 2.0 * (1.0 - WALL_Z) * tan(deg_to_rad(cam.fov * 0.5)) / float(h)
	var centre := w / 2
	var lit := 0.0
	for x in range(centre - 6, centre - 1):
		lit += row[x]
	lit /= 5.0
	# Penumbra: pixels (to the left of the occluder edge) between 90 % and 10 % of the lit value; x grows to the right.
	var far_lit := 0.0
	for x in range(centre - int(2.5 / metres_per_pixel), centre - int(2.0 / metres_per_pixel)):
		far_lit += row[x]
	far_lit /= float(int(2.5 / metres_per_pixel) - int(2.0 / metres_per_pixel))
	var x90 := -1
	var x10 := -1
	for x in range(centre - int(2.5 / metres_per_pixel), centre + int(2.5 / metres_per_pixel)):
		if x90 < 0 and row[x] < 0.9 * far_lit:
			x90 = x
		if x10 < 0 and row[x] < 0.1 * far_lit:
			x10 = x
	var width := (x10 - x90) * metres_per_pixel if x90 >= 0 and x10 >= 0 else -1.0
	_frame_sum["lit"] = _frame_sum.get("lit", 0.0) + lit
	_frame_sum["penumbra"] = _frame_sum.get("penumbra", 0.0) + width
	_frame_count += 1
	if _frame_count < AVERAGE_FRAMES:
		return false
	_results["%s/%d/lit" % [v, mode]] = _frame_sum["lit"] / _frame_count
	_results["%s/%d/penumbra" % [v, mode]] = _frame_sum["penumbra"] / _frame_count
	_step += 1
	_phase_frames = 0
	return false

func _report() -> void:
	print("%-9s %-9s %-9s %-9s %-9s %s" % ["row", "raster", "pt", "analytic", "pt/raster", "pt/analytic"])
	for v in ROWS:
		var size := float(v.split("_")[1])
		var analytic := _analytic(size, not v.begins_with("raw"))
		var r: float = _results["%s/0/lit" % v]
		var p: float = _results["%s/2/lit" % v]
		print("%-9s lit      %.4f    %.4f    %.4f    %.2f %s   %.2f" % [v, r, p, analytic, p / maxf(r, 0.00001), "OK" if absf(p / maxf(r, 0.00001) - 1.0) <= 0.1 else "DIFFERS", p / maxf(analytic, 0.00001)])
		var rw: float = _results["%s/0/penumbra" % v]
		var pw: float = _results["%s/2/penumbra" % v]
		print("%-9s penumbra %.3f m  %.3f m  expected about %.3f m  pt/raster %.2f %s" % [v, rw, pw, 0.8 * size, pw / maxf(rw, 0.0001), "OK" if rw > 0.0 and absf(pw / rw - 1.0) <= 0.25 else "DIFFERS"])
