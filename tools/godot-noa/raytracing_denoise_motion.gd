# Motion test for the built-in path tracing denoiser: a red sphere moves across a grey floor while the
# camera slowly turns. Saves frames so ghosting (a smeared trail behind the sphere) can be judged by eye.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_denoise_motion.gd
# Optional environment variables: DENOISER=0|1|2 (see raytracing_diag.gd), OUT=<prefix for the png files>.
extends SceneTree

var _frames := 0
var _sphere: MeshInstance3D
var _cam: Camera3D

func _initialize() -> void:
	var floor_mi := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(40, 40)
	floor_mi.mesh = plane
	var floor_mat := StandardMaterial3D.new()
	floor_mat.albedo_color = Color(0.6, 0.6, 0.6)
	floor_mi.material_override = floor_mat
	root.add_child(floor_mi)
	_sphere = MeshInstance3D.new()
	_sphere.mesh = SphereMesh.new()
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.9, 0.1, 0.1)
	_sphere.material_override = mat
	root.add_child(_sphere)
	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.rotation_degrees = Vector3(-50, 30, 0)
	root.add_child(sun)
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	sky.sky_material = ProceduralSkyMaterial.new()
	env.sky = sky
	if OS.get_environment("DENOISER") != "":
		env.pathtracing_denoiser = int(OS.get_environment("DENOISER"))
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	_cam = Camera3D.new()
	_cam.position = Vector3(0, 2.5, 6)
	_cam.rotation_degrees = Vector3(-18, 0, 0)
	root.add_child(_cam)
	RenderingServer.set_raytracing_mode(2)

func _process(_delta: float) -> bool:
	_frames += 1
	# Fixed step motion so the result does not depend on the frame rate.
	var t := float(_frames) / 60.0
	_sphere.position = Vector3(sin(t * 2.0) * 3.0, 1.0, 0.0)
	_cam.rotation_degrees.y = sin(t) * 6.0
	if _frames == 40 or _frames == 41 or _frames == 100:
		var prefix := OS.get_environment("OUT") if OS.get_environment("OUT") != "" else "denoise_motion"
		root.get_texture().get_image().save_png("%s_%d.png" % [prefix, _frames])
	if _frames == 100:
		quit()
	return false
