extends Node3D

# Soft shadows of an AreaLight3D: the penumbra of a straight shadow edge should be as wide as the light rectangle times
# (receiver distance - occluder distance) / occluder distance. A 1.0 x 1.0 m (or 1.0 x 0.3 m) light hangs 3 m above a plane,
# a plate with its edge under the middle of the light 1.5 m above the plane (ratio 1.0): the penumbra is as wide as the light.
# The picture of the plane is rendered once with and once without the plate; the ratio is the visible share of the light.
# Prints "AREASHADOW <case> setting=<on|off> penumbra10_90=<m> expected=<m> ... vis_min=<darkest visible share>" (width between 10 % and 90 % of the ramp; for a
# linear ramp over the light width that is 0.8 x width).
# User arguments (after "--"): --shot=<png prefix>

const RES := 800
const HALF := 2.0 # meters from the middle to the edge of the picture

var cam: Camera3D
var vp: SubViewport
var light: AreaLight3D
var plate: MeshInstance3D
var results := {}

func _setup() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color.BLACK
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var ground := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(12, 12)
	ground.mesh = pm
	var gm := StandardMaterial3D.new()
	gm.albedo_color = Color(0.8, 0.8, 0.8)
	gm.roughness = 1.0
	ground.material_override = gm
	add_child(ground)
	light = AreaLight3D.new()
	light.position = Vector3(0, 3, 0)
	light.rotation_degrees = Vector3(-90, 0, 0)
	light.light_energy = 4.0
	light.area_range = 14.0
	light.shadow_enabled = true
	light.shadow_blur = 1.0
	light.shadow_bias = 0.02
	add_child(light)
	plate = MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = Vector3(4, 0.04, 4) # tessellated: the omni/area shadow map is a dual paraboloid, which bends long triangles
	bm.subdivide_width = 48
	bm.subdivide_depth = 48
	plate.mesh = bm
	plate.position = Vector3(-2, 1.5, 0)
	plate.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_SHADOWS_ONLY # invisible to the camera, still in the shadow map (instance transparency is Forward+ only)
	add_child(plate)
	cam = Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = HALF * 2.0
	cam.position = Vector3(0, 6, 0)
	cam.rotation_degrees = Vector3(-90, 0, 0)
	cam.far = 20
	cam.current = true
	cam.environment = env # on the camera: a camera in a SubViewport does not pick up the WorldEnvironment node in every renderer
	# The picture comes from a SubViewport of a fixed size: resizing the window at run time does not change the picture in Mobile.
	vp = SubViewport.new()
	vp.size = Vector2i(RES, RES)
	vp.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(vp)
	vp.add_child(cam)

func _grab() -> Image:
	for i in 6:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	return vp.get_texture().get_image()

# luminance along the picture row through the middle (average of a few rows to calm the kernel noise)
func _row(img: Image, along_x: bool) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	for i in RES:
		var s := 0.0
		for k in range(-6, 7):
			var c := img.get_pixel(i, RES / 2 + k) if along_x else img.get_pixel(RES / 2 + k, i)
			s += c.get_luminance()
		out.append(s / 13.0)
	return out

func _min(v: PackedFloat32Array) -> float:
	var m := 99.0
	for x in v:
		m = minf(m, x)
	return m

func _width(vis: PackedFloat32Array) -> float:
	# x at which the visible share crosses 10 % and 90 %, in meters
	var x10 := NAN
	var x90 := NAN
	for i in range(1, RES):
		if is_nan(x10) and vis[i] >= 0.1 and vis[i - 1] < 0.1:
			x10 = (float(i) / RES - 0.5) * HALF * 2.0
		if is_nan(x90) and vis[i] >= 0.9 and vis[i - 1] < 0.9:
			x90 = (float(i) / RES - 0.5) * HALF * 2.0
	return x90 - x10

func _case(name: String, size: Vector2, edge_along_x_axis_of_light: bool, setting: bool, shot: String) -> void:
	ProjectSettings.set_setting("rendering/lights_and_shadows/area_light/shadow_penumbra_from_size", setting)
	light.area_size = size
	# the plate edge runs along z (shadow edge moves along x), or along x (shadow edge moves along z)
	plate.visible = false
	var ref := await _grab()
	plate.visible = true
	if edge_along_x_axis_of_light:
		plate.position = Vector3(0, 1.5, -2)
		plate.rotation_degrees = Vector3(0, 90, 0)
	else:
		plate.position = Vector3(-2, 1.5, 0)
		plate.rotation_degrees = Vector3.ZERO
	var shadowed := await _grab()
	if shot != "":
		shadowed.save_png("%s_%s_%s.png" % [shot, name, "on" if setting else "off"])
	var a := _row(ref, not edge_along_x_axis_of_light)
	var b := _row(shadowed, not edge_along_x_axis_of_light)
	var vis := PackedFloat32Array()
	for i in RES:
		vis.append(clampf(b[i] / maxf(a[i], 1e-4), 0.0, 1.2))
	var expected := (size.y if edge_along_x_axis_of_light else size.x) * 0.8
	var w := _width(vis)
	results["%s_%s" % [name, "on" if setting else "off"]] = w
	print("AREASHADOW %s setting=%s penumbra10_90=%.3f expected=%.3f ratio=%.2f vis_min=%.2f" % [name, "on" if setting else "off", w, expected, w / expected, _min(vis)])

func _ready() -> void:
	if RenderingServer.get_current_rendering_method() == "gl_compatibility":
		print("AREASHADOW skipped: the Compatibility renderer draws no area light shadows (upstream limit, see AreaLight3D), nothing to measure")
		get_tree().quit()
		return
	var shot := ""
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--shot="):
			shot = a.trim_prefix("--shot=")
	_setup()
	await _case("square0.4", Vector2(0.4, 0.4), false, false, shot)
	await _case("square2.0", Vector2(2.0, 2.0), false, false, shot)
	await _case("square0.4", Vector2(0.4, 0.4), false, true, shot)
	await _case("square1.0", Vector2(1, 1), false, true, shot)
	await _case("square2.0", Vector2(2.0, 2.0), false, true, shot)
	# 1.0 wide, 0.3 high: the edge parallel to z (moving along x) sees the width, the edge parallel to x sees the height
	await _case("wide_edge_x", Vector2(1.0, 0.3), false, true, shot)
	await _case("wide_edge_z", Vector2(1.0, 0.3), true, true, shot)
	# off: the penumbra does not depend on the size; on: it follows it within 20 %
	var off_same: bool = absf(results["square0.4_off"] - results["square2.0_off"]) < 0.05
	var on_follows: bool = results["square2.0_on"] > 3.5 * results["square0.4_on"] and results["square1.0_on"] / 0.8 > 0.8 and results["square1.0_on"] / 0.8 < 1.2 and results["wide_edge_x_on"] > 2.5 * results["wide_edge_z_on"]
	print("AREASHADOW result off_independent_of_size=%s on_follows_size=%s" % [str(off_same), str(on_follows)])
	get_tree().quit()
