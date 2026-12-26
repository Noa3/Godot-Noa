# Grey card brightness check for Godot-Noa: renders a flat card lit only by a sun, with a black
# environment, in each raytracing mode, and prints the mean LINEAR value of the image centre (a card of albedo a, source_color, has linear value srgb_to_linear(a)).
# Direct light on a plain diffuse surface should be about equal in all modes.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_greycard.gd
# Optional environment variables: ALBEDO (default 0.5), SUN_PITCH (degrees, default -90 = overhead),
# ENERGY (default 1.0), SKY=1 for a uniform white sky, DEFAULT_SKY=1 for Godot's procedural sky,
# TILT=<pitch degrees> for an oblique camera instead of looking straight down.
extends SceneTree

var _frame := 0
var _mode := 0
var _sun: DirectionalLight3D

func _initialize() -> void:
	var albedo := float(OS.get_environment("ALBEDO")) if OS.get_environment("ALBEDO") != "" else 0.5
	var pitch := float(OS.get_environment("SUN_PITCH")) if OS.get_environment("SUN_PITCH") != "" else -90.0
	var energy := float(OS.get_environment("ENERGY")) if OS.get_environment("ENERGY") != "" else 1.0
	var card := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(20, 20)
	card.mesh = plane
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(albedo, albedo, albedo)
	mat.roughness = 1.0
	mat.metallic_specular = 0.0
	if OS.get_environment("NO_MATERIAL") == "":
		card.material_override = mat
	root.add_child(card)
	_sun = DirectionalLight3D.new()
	_sun.rotation_degrees = Vector3(pitch, 0, 0)
	_sun.light_energy = energy
	_sun.shadow_enabled = true
	root.add_child(_sun)
	var env := Environment.new()
	if OS.get_environment("SKY") != "":
		# Uniform white sky: every direction has radiance 1, so a diffuse card of albedo a should
		# come out at about a in every mode.
		var sky_mat := ProceduralSkyMaterial.new()
		for c in ["sky_top_color", "sky_horizon_color", "ground_bottom_color", "ground_horizon_color"]:
			sky_mat.set(c, Color(1, 1, 1))
		sky_mat.sun_angle_max = 0.0
		sky_mat.sun_curve = 1000.0
		var sky := Sky.new()
		sky.sky_material = sky_mat
		env.background_mode = Environment.BG_SKY
		env.sky = sky
	elif OS.get_environment("DEFAULT_SKY") != "":
		# Godot's default procedural sky, as used by new projects.
		var sky2 := Sky.new()
		sky2.sky_material = ProceduralSkyMaterial.new()
		env.background_mode = Environment.BG_SKY
		env.sky = sky2
	else:
		env.background_mode = Environment.BG_COLOR
		env.background_color = Color(0, 0, 0)
		env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 3, 0)
	cam.rotation_degrees = Vector3(-90, 0, 0)
	if OS.get_environment("TILT") != "":
		# Oblique view like raytracing_diag.gd: the sampled centre then looks at the floor at an angle.
		cam.position = Vector3(0, 2.5, 5)
		cam.rotation_degrees = Vector3(float(OS.get_environment("TILT")), 0, 0)
	root.add_child(cam)
	RenderingServer.set_raytracing_mode(0)
	print("greycard albedo=", albedo, " sun pitch=", pitch, " energy=", energy)

func _mean_linear() -> float:
	var img := root.get_texture().get_image()
	var w := img.get_width()
	var h := img.get_height()
	var sum := 0.0
	var n := 0
	for y in range(h / 2 - 20, h / 2 + 20):
		for x in range(w / 2 - 20, w / 2 + 20):
			sum += img.get_pixel(x, y).srgb_to_linear().r
			n += 1
	return sum / n

func _process(_delta: float) -> bool:
	_frame += 1
	if _frame % 40 == 0:
		print("eff=", RenderingServer.get_effective_raytracing_mode(), " mode ", _mode, " (", ["off", "ray tracing", "path tracing"][_mode], ") mean = ", snapped(_mean_linear(), 0.0001))
		_mode += 1
		if _mode > 2:
			quit()
		else:
			RenderingServer.set_raytracing_mode(_mode)
	return false
