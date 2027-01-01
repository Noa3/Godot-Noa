extends Node3D

# Measures two things that a shadow bias trades against each other, for the sun in Forward+:
#   acne    how noisy a lit, grazing ground is (false self-shadowing). Relative luminance noise, 0 = clean.
#   gap     how far the shadow of a thin wall starts away from the wall's foot, in cm (peter-panning). 0 = attached.
# The setting rendering/lights_and_shadows/directional_shadow/receiver_plane_bias moves the balance: with it a much smaller
# bias is clean, so the gap shrinks without acne.
#
# Run with a real renderer (not --headless), for example under xvfb with Mesa's software Vulkan:
#   godot --path tests/shadow_detail --rendering-method forward_plus -- --plane=1 --bias=0.02 --nbias=0.5
#
# User arguments (after "--"):
#   --plane=0|1      receiver plane bias (default 0)
#   --bias=<f>       DirectionalLight3D.shadow_bias (default 0.1, the engine default)
#   --nbias=<f>      DirectionalLight3D.shadow_normal_bias (default 2.0, the engine default)
#   --elev=<deg>     sun elevation above the horizon (default 12)
#   --filter=<0..5>  RenderingServer soft shadow filter quality for the sun (0 = hard, 2 = medium, default 2)
#   --angle=<deg>    sun angular distance, 0 = hard shadows (default 0)
#   --contact=0|1    screen space contact shadows (default 0)
#   --dist=<m>       height of the top-down camera for the gap measurement; the shadow cascade is picked by this distance (default 4)
#   --level=<0..4>   RenderQuality level (0 = custom, none applied; 1 Low, 2 Medium, 3 High, 4 Ultra); Low and Medium forbid contact shadows
#   --slope=<deg>    tilt of the extra receiver slab toward the sun (default 20)
#   --out=<prefix>   save <prefix>_ground.png, <prefix>_top.png and <prefix>_slope.png
#   --frames=<n>     frames to wait per view (default 12)
# gap_cm has a floor of 5 / (dist - 1) cm (see _gap_cm).
# Prints "SHADOW_DETAIL plane=.. bias=.. nbias=.. elev=.. acne=.. slope_acne=.. gap_cm=..".

var plane := false
var bias := 0.1
var nbias := 2.0
var elev := 12.0
var filter_quality := 2
var angle := 0.0
var contact := false
var slope_deg := 20.0
var dist := 4.0
var level := 0
var out := ""
var frames := 12

var sun: DirectionalLight3D
var wall: MeshInstance3D
var slab: MeshInstance3D
var cam: Camera3D

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--plane="):
			plane = a.substr(8) == "1"
		elif a.begins_with("--bias="):
			bias = float(a.substr(7))
		elif a.begins_with("--nbias="):
			nbias = float(a.substr(8))
		elif a.begins_with("--elev="):
			elev = float(a.substr(7))
		elif a.begins_with("--filter="):
			filter_quality = int(a.substr(9))
		elif a.begins_with("--angle="):
			angle = float(a.substr(8))
		elif a.begins_with("--contact="):
			contact = a.substr(10) == "1"
		elif a.begins_with("--dist="):
			dist = float(a.substr(7))
		elif a.begins_with("--level="):
			level = int(a.substr(8))
		elif a.begins_with("--slope="):
			slope_deg = float(a.substr(8))
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))

	ProjectSettings.set_setting("rendering/lights_and_shadows/directional_shadow/receiver_plane_bias", plane)
	ProjectSettings.set_setting("rendering/lights_and_shadows/contact_shadow/enabled", contact)
	RenderingServer.directional_soft_shadow_filter_set_quality(filter_quality)
	if level > 0:
		Engine.get_singleton("RenderQuality").set_level(level)

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.4, 0.5, 0.7)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 0.1
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	# The sun shines toward -z and down, so shadows fall to -z.
	sun = DirectionalLight3D.new()
	var e := deg_to_rad(elev)
	sun.transform = Transform3D(Basis.looking_at(Vector3(0, -sin(e), -cos(e))), Vector3.ZERO)
	sun.light_energy = 1.0
	sun.light_angular_distance = angle
	sun.shadow_enabled = true
	sun.shadow_bias = bias
	sun.shadow_normal_bias = nbias
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	sun.directional_shadow_max_distance = 100.0
	add_child(sun)

	var ground_mat := StandardMaterial3D.new()
	ground_mat.albedo_color = Color(0.8, 0.8, 0.8)
	ground_mat.roughness = 1.0
	var ground := MeshInstance3D.new()
	var plane_mesh := PlaneMesh.new()
	plane_mesh.size = Vector2(300, 300)
	ground.mesh = plane_mesh
	ground.material_override = ground_mat
	add_child(ground)

	# A thin wall standing on the ground at z = 0, facing the sun with its +z side.
	wall = MeshInstance3D.new()
	var wall_mesh := BoxMesh.new()
	wall_mesh.size = Vector3(4.0, 1.0, 0.1)
	wall.mesh = wall_mesh
	var wall_mat := StandardMaterial3D.new()
	wall_mat.albedo_color = Color(0.9, 0.3, 0.2)
	wall_mat.roughness = 1.0
	wall.material_override = wall_mat
	wall.position = Vector3(0, 0.5, 0)
	add_child(wall)

	# A slab tilted toward the sun, far from the wall, with nothing above it: every shadow on it is false.
	slab = MeshInstance3D.new()
	var slab_mesh := BoxMesh.new()
	slab_mesh.size = Vector3(6.0, 0.1, 4.0)
	slab.mesh = slab_mesh
	slab.material_override = ground_mat
	slab.position = Vector3(10, 0.5, -6)
	slab.rotation_degrees = Vector3(slope_deg, 0, 0)
	add_child(slab)

	cam = Camera3D.new()
	add_child(cam)

	await _show_ground()
	var acne := _ground_noise()
	if out != "":
		get_viewport().get_texture().get_image().save_png(out + "_ground.png")

	await _show_slope()
	var slope_acne := _slab_noise()
	if out != "":
		get_viewport().get_texture().get_image().save_png(out + "_slope.png")

	if out != "":
		wall.visible = true
		slab.visible = false
		cam.projection = Camera3D.PROJECTION_PERSPECTIVE
		cam.fov = 50
		cam.transform = Transform3D(Basis.looking_at(Vector3(0, 0.4, -2) - Vector3(3, 2.0, 3.5)), Vector3(3, 2.0, 3.5))
		cam.make_current()
		await _wait()
		get_viewport().get_texture().get_image().save_png(out + "_side.png")

	await _show_top()
	var gap := _gap_cm()
	if out != "":
		get_viewport().get_texture().get_image().save_png(out + "_top.png")

	print("SHADOW_DETAIL plane=%d bias=%s nbias=%s elev=%s filter=%d angle=%s contact=%d level=%d dist=%s acne=%.4f slope_acne=%.4f gap_cm=%.1f" % [int(plane), bias, nbias, elev, filter_quality, angle, int(contact), level, dist, acne, slope_acne, gap])
	get_tree().quit()

func _wait() -> void:
	for i in frames:
		await get_tree().process_frame

func _show_ground() -> void:
	# Only the ground: wall and slab are out of the way.
	wall.visible = false
	slab.visible = false
	cam.projection = Camera3D.PROJECTION_PERSPECTIVE
	cam.fov = 60
	cam.transform = Transform3D(Basis.looking_at(Vector3(0.3, -0.35, -1.0)), Vector3(0, 1.6, 12))
	cam.make_current()
	await _wait()

func _show_slope() -> void:
	wall.visible = false
	slab.visible = true
	cam.projection = Camera3D.PROJECTION_PERSPECTIVE
	cam.fov = 40
	cam.transform = Transform3D(Basis.looking_at(Vector3(10, 0.5, -6) - Vector3(10, 4.0, 4.0)), Vector3(10, 4.0, 4.0))
	cam.make_current()
	await _wait()

func _show_top() -> void:
	wall.visible = true
	slab.visible = false
	cam.projection = Camera3D.PROJECTION_PERSPECTIVE
	cam.fov = rad_to_deg(2.0 * atan(1.07 / dist))
	# Straight down from "dist" above the wall, image up = -z. A perspective camera, so the cascades are the ones of a normal game camera
	# (an orthogonal camera would split its whole far plane into four equal cascades).
	cam.transform = Transform3D(Basis.looking_at(Vector3.DOWN, Vector3(0, 0, -1)), Vector3(0, dist, 0))
	cam.make_current()
	await _wait()

func _luma(c: Color) -> float:
	return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b

# Relative noise (standard deviation / mean) of the luminance in a rectangle of the image that shows only lit ground.
func _region_noise(img: Image, rect: Rect2i) -> float:
	var sum := 0.0
	var sum2 := 0.0
	var n := 0
	for y in range(rect.position.y, rect.end.y):
		for x in range(rect.position.x, rect.end.x):
			var l := _luma(img.get_pixel(x, y))
			sum += l
			sum2 += l * l
			n += 1
	var mean := sum / n
	var variance := maxf(sum2 / n - mean * mean, 0.0)
	return sqrt(variance) / maxf(mean, 1e-5)

func _ground_noise() -> float:
	var img := get_viewport().get_texture().get_image()
	# The lower half of the picture: ground within about 12 m of the camera, no wall, no slab.
	return _region_noise(img, Rect2i(100, 380, 600, 200))

func _slab_noise() -> float:
	var img := get_viewport().get_texture().get_image()
	# The middle of the slab.
	return _region_noise(img, Rect2i(300, 220, 200, 160))

# Where image row p_row (column x = 400) hits the ground, as z in meters.
func _ground_z(p_row: int) -> float:
	var origin := cam.project_ray_origin(Vector2(400, p_row))
	var dir := cam.project_ray_normal(Vector2(400, p_row))
	return origin.z + dir.z * (-origin.y / dir.y)

# Distance in cm between the wall's foot (its -z face, z = -5 cm) and the first dark pixel of its shadow, along the image
# column x = 400. The shadow falls to -z, which is up in the image.
func _gap_cm() -> float:
	var img := get_viewport().get_texture().get_image()
	var size := img.get_size()
	var x := size.x / 2
	# The wall's top edge (1 m up) hides the ground a little behind the foot: the smallest gap that can be seen is
	# 5 cm * (1 / (dist - 1) - 1 / dist) * dist = 5 / (dist - 1) cm, 1.7 cm at 4 m.
	var foot_row := int(cam.unproject_position(Vector3(0, 1.0, -0.05)).y)
	var lit := _luma(img.get_pixel(x, size.y - 8))
	var dark := _luma(img.get_pixel(x, 8))
	var threshold := (lit + dark) * 0.5
	var row := foot_row - 1
	while row > 0 and _luma(img.get_pixel(x, row)) > threshold:
		row -= 1
	return (_ground_z(row) - (-0.05)) * -100.0
