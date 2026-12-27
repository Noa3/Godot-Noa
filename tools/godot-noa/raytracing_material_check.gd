# Check for the StandardMaterial3D switches under path tracing (Godot-Noa, PR 320): backlight, subsurface scattering,
# skin mode and transmittance. A sphere is lit from BEHIND by a sun, so the side facing the camera is only lit by these
# terms. For every variant the script renders the rasterizer (mode 0) and the path tracer (mode 2) and prints the mean
# linear brightness of a patch in the middle of the sphere, and the ratio PT / raster.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_material_check.gd
#
# The object is a thin plate (2 cm), lit from behind. "back" and "none" run without sun shadows (the raster backlight
# does not need them). sss, skin and trans run WITH sun shadows, because the raster transmittance reads the thickness
# from the shadow map; without shadows the raster shows 0 for them.
#
# The *_noshadow variants repeat sss, skin and trans with the sun shadows off. There the raster backlight is not
# shadowed by the plate, so raster and path tracer can be compared directly (ratio roughly 0.5 to 2; the raster has no
# thickness without shadows, so "trans_noshadow" raster is 0).
#
# Expected: "none" is dark in both (below 0.02). "back": ratio PT / raster between 0.8 and 1.2. "trans": raster above 0
# (about 0.0002: since the transmittance thickness fix the raster adds the light's transmittance bias to the measured
# thickness, so a 2 cm plate counts as thicker than it is) and pathtraced above 0 (it measures the real thickness). "sss" and "skin": the raster shows 0 with sun shadows (its backlight is shadowed
# by the plate itself), the path tracer lets light through parts thinner than 5 cm, so pathtraced above 0 is expected
# and the raster 0.0000 is not an error. A pathtraced 0.0000 for any of the three means the plate shadows itself.
extends SceneTree

const VARIANTS := ["none", "back", "sss", "skin", "trans", "sss_noshadow", "skin_noshadow", "trans_noshadow"]
var _step := 0
var _mat: StandardMaterial3D
var _sun: DirectionalLight3D
var _results := {}

func _initialize() -> void:
	var m := MeshInstance3D.new()
	var plate := BoxMesh.new()
	plate.size = Vector3(1.5, 1.5, 0.02)
	m.mesh = plate
	_mat = StandardMaterial3D.new()
	m.material_override = _mat
	root.add_child(m)
	var c := Camera3D.new()
	c.position = Vector3(0, 0, 3)
	root.add_child(c)
	_sun = DirectionalLight3D.new()
	_sun.rotation_degrees = Vector3(0, 180, 0)
	root.add_child(_sun)
	var we := WorldEnvironment.new()
	we.environment = Environment.new()
	we.environment.background_mode = Environment.BG_COLOR
	we.environment.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	root.add_child(we)

func _apply(v: String) -> void:
	_mat.albedo_color = Color(0.8, 0.5, 0.4)
	_sun.shadow_enabled = v in ["sss", "skin", "trans"]
	var v_base := v.trim_suffix("_noshadow")
	_mat.backlight_enabled = v == "back"
	_mat.backlight = Color(0.6, 0.3, 0.2)
	_mat.subsurf_scatter_enabled = v_base in ["sss", "skin", "trans"]
	_mat.subsurf_scatter_strength = 1.0
	_mat.subsurf_scatter_skin_mode = v_base == "skin"
	_mat.subsurf_scatter_transmittance_enabled = v_base == "trans"
	_mat.subsurf_scatter_transmittance_color = Color(1, 0.4, 0.3)
	_mat.subsurf_scatter_transmittance_depth = 0.1

func _process(_d: float) -> bool:
	# 2 modes x all variants, 20 frames each (the denoiser needs a few frames to settle).
	var idx := _step / 20
	if idx >= VARIANTS.size() * 2:
		_report()
		quit()
		return false
	var v: String = VARIANTS[idx / 2]
	var mode := 0 if idx % 2 == 0 else 2
	var phase := _step % 20
	if phase == 0:
		_apply(v)
		RenderingServer.set_raytracing_mode(mode)
	if phase == 19:
		var img := root.get_texture().get_image()
		var w := img.get_width()
		var h := img.get_height()
		var sum := Vector3.ZERO
		var n := 0
		for y in range(h * 2 / 5, h * 3 / 5):
			for x in range(w * 2 / 5, w * 3 / 5):
				var col := img.get_pixel(x, y).srgb_to_linear()
				sum += Vector3(col.r, col.g, col.b)
				n += 1
		_results["%s/%d" % [v, mode]] = (sum / float(n)).length() / sqrt(3.0)
	_step += 1
	return false

func _report() -> void:
	for v in VARIANTS:
		var r: float = _results["%s/0" % v]
		var p: float = _results["%s/2" % v]
		print("%-5s raster %.4f  pathtraced %.4f  ratio %.2f" % [v, r, p, p / maxf(r, 0.0001)])
