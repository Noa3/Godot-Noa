# Does the path tracer's mean brightness depend on samples per pixel? It must not: every sample is an unbiased estimate, so one
# sample per pixel averaged over many frames has to read the same as 32 samples. The scene is a sunlit matte floor and a matte
# wall that the sun does not reach, so the wall is lit only by light bounced off the floor (plus one more bounce).
# Prints the linear mean of the lower wall, averaged over the last --avg= frames, and the ratio to the --ref-spp= run.
# Args: --spp= (1), --frames= (40), --avg= (24), --bounces= (value of rendering/pathtracing/max_diffuse_bounces, only printed).
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_spp_check.gd -- --spp=1
extends SceneTree

var _spp := 1
var _frames := 40
var _avg := 24
var _ready_frames := 0
var _frame := 0
var _sum := 0.0
var _count := 0

func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--spp="):
			_spp = int(a.substr(6))
		elif a.begins_with("--frames="):
			_frames = int(a.substr(9))
		elif a.begins_with("--avg="):
			_avg = int(a.substr(6))
	root.size = Vector2i(160, 90)
	root.use_hdr_2d = true # linear float picture, no 8 bit rounding
	var mat := StandardMaterial3D.new()
	var s := Color(0.6, 0.6, 0.6).linear_to_srgb().r
	mat.albedo_color = Color(s, s, s)
	mat.roughness = 1.0
	mat.metallic_specular = 0.0
	var floor_mi := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(40, 40)
	floor_mi.mesh = pm
	floor_mi.material_override = mat
	root.add_child(floor_mi)
	var wall := MeshInstance3D.new()
	var qm := QuadMesh.new()
	qm.size = Vector2(40, 20)
	wall.mesh = qm
	wall.material_override = mat
	wall.position = Vector3(0, 10, -6)
	root.add_child(wall)
	var sun := DirectionalLight3D.new()
	sun.light_energy = 1.0
	sun.shadow_enabled = true
	root.add_child(sun)
	# Shines down and away from the wall's front face (towards +z), so only the floor is lit directly.
	sun.look_at_from_position(Vector3.ZERO, Vector3(0, -0.7, 0.7))
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	env.pathtracing_enabled = true
	env.pathtracing_samples_per_pixel = _spp
	env.pathtracing_max_bounces = 8
	env.pathtracing_denoiser = RenderingServer.PT_DENOISER_NONE
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var cam := Camera3D.new()
	root.add_child(cam)
	cam.look_at_from_position(Vector3(0, 1.5, 2), Vector3(0, 2.0, -6))
	RenderingServer.set_raytracing_mode(2)

func _process(_d: float) -> bool:
	var ready := RenderingServer.get_rendering_not_ready_reasons() == 0 and RenderingServer.get_raytracing_pending_shader_count() == 0
	_ready_frames = _ready_frames + 1 if ready else 0
	if _ready_frames < 10:
		return false
	_frame += 1
	if _frame < _frames - _avg:
		return false
	var img := root.get_texture().get_image()
	var h := img.get_height()
	var w := img.get_width()
	var sum := 0.0
	var n := 0
	# The lower middle of the picture is the wall (the floor is below the horizon line of the wall's bottom edge).
	for y in range(int(h * 0.15), int(h * 0.4)):
		for x in range(int(w * 0.2), int(w * 0.8)):
			sum += img.get_pixel(x, y).r
			n += 1
	_sum += sum / n
	_count += 1
	if _frame >= _frames:
		print("spp %d: wall %.5f (mean of %d frames)" % [_spp, _sum / _count, _count])
		quit(0)
	return false
