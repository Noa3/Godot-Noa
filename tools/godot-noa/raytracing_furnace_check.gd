# Furnace test of the path tracer's diffuse bounces: the camera sits inside a closed box whose walls are matte (albedo A) and
# emit E (A is the linear albedo; the script converts it for albedo_color). With unlimited matte bounces every pixel converges to E / (1 - A); with at most N matte bounces to
# E * (1 - A^(N+1)) / (1 - A) (the camera ray is not a bounce). The script prints the measured linear brightness
# next to both values. Args: --albedo= (0.5), --emission= (0.2), --bounces= (value of rendering/pathtracing/max_diffuse_bounces
# the project uses, for the expected value, default 2), --frames= (60), --spp= (8).
# PASS if the measured value is within 8 percent of the expected value for that limit (the Burley diffuse model is not energy
# conserving, like the rasterizer's, and adds 2 to 5 percent on rough surfaces). --sky=S switches to an open floor under a uniform sky.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_furnace_check.gd -- --bounces=7
extends SceneTree

var _albedo := 0.5
var _emission := 0.2
var _bounces := 2
var _frames := 60
var _spp := 8
var _sky := -1.0
var _raster := false
var _ready_frames := 0
var _frame := 0

func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--albedo="):
			_albedo = float(a.substr(9))
		elif a.begins_with("--emission="):
			_emission = float(a.substr(11))
		elif a.begins_with("--bounces="):
			_bounces = int(a.substr(10))
		elif a.begins_with("--frames="):
			_frames = int(a.substr(9))
		elif a == "--raster":
			_raster = true
		elif a.begins_with("--sky="):
			_sky = float(a.substr(6))
		elif a.begins_with("--spp="):
			_spp = int(a.substr(6))
	root.size = Vector2i(160, 90)
	var box := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = Vector3(8, 8, 8)
	bm.flip_faces = true
	box.mesh = bm
	var m := StandardMaterial3D.new()
	var srgb := Color(_albedo, _albedo, _albedo).linear_to_srgb().r # albedo_color is sRGB; _albedo is the linear value
	m.albedo_color = Color(srgb, srgb, srgb)
	m.roughness = 1.0
	m.metallic = 0.0
	m.metallic_specular = 0.0
	m.emission_enabled = true
	m.emission = Color(1, 1, 1)
	m.emission_energy_multiplier = _emission
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	box.material_override = m
	root.add_child(box)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	if _sky >= 0.0:
		# Open sky variant: a large matte floor under a uniform sky of linear brightness _sky, no emission. The floor sees the
		# whole sky, so it reads albedo * sky (plus one matte bounce from the floor onto nothing: there is nothing else).
		box.visible = false
		var floor_mi := MeshInstance3D.new()
		var pm := PlaneMesh.new()
		pm.size = Vector2(200, 200)
		floor_mi.mesh = pm
		var fm := StandardMaterial3D.new()
		var fs := Color(_albedo, _albedo, _albedo).linear_to_srgb().r
		fm.albedo_color = Color(fs, fs, fs)
		fm.roughness = 1.0
		fm.metallic_specular = 0.0
		floor_mi.material_override = fm
		root.add_child(floor_mi)
		var sc := Color(_sky, _sky, _sky).linear_to_srgb().r
		env.background_color = Color(sc, sc, sc)
		env.background_energy_multiplier = 1.0
		# The path tracer follows the raster flags: the sky lights the scene only with these two on.
		env.ambient_light_source = Environment.AMBIENT_SOURCE_BG
		env.reflected_light_source = Environment.REFLECTION_SOURCE_BG
	if _sky < 0.0:
		env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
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
	if _sky >= 0.0:
		cam.look_at_from_position(Vector3(0, 1, 0), Vector3(0, 0, -3))
	else:
		cam.look_at_from_position(Vector3(0, 0, 0), Vector3(0, 0, -1))
	if _raster:
		env.pathtracing_enabled = false
		RenderingServer.set_raytracing_mode(0)
	else:
		RenderingServer.set_raytracing_mode(2)

func _process(_d: float) -> bool:
	var ready := RenderingServer.get_rendering_not_ready_reasons() == 0 and RenderingServer.get_raytracing_pending_shader_count() == 0
	_ready_frames = _ready_frames + 1 if ready else 0
	if _ready_frames < 10:
		return false
	_frame += 1
	if _frame < _frames:
		return false
	var img := root.get_texture().get_image()
	var sum := 0.0
	var n := 0
	for y in range(img.get_height()):
		for x in range(img.get_width()):
			sum += img.get_pixel(x, y).srgb_to_linear().r
			n += 1
	var measured := sum / float(n)
	if _sky >= 0.0:
		# Only the floor part of the picture (below the horizon) counts.
		sum = 0.0
		n = 0
		for y in range(img.get_height() * 3 / 4, img.get_height()):
			for x in range(img.get_width()):
				sum += img.get_pixel(x, y).srgb_to_linear().r
				n += 1
		measured = sum / float(n)
		img.save_png("/tmp/furnace_sky.png")
		var expected := _albedo * _sky
		print("sky run: floor %.4f, expected albedo * sky = %.4f (ratio %.3f; Burley adds a few percent)" % [measured, expected, measured / expected])
		quit(0 if absf(measured / expected - 1.0) < 0.08 else 1)
		return false
	var unlimited := _emission / (1.0 - _albedo)
	var limited := _emission * (1.0 - pow(_albedo, _bounces + 1)) / (1.0 - _albedo)
	print("measured %.4f, expected for %d matte bounces %.4f, unlimited %.4f (ratio to limited %.3f)" % [measured, _bounces, limited, unlimited, measured / limited])
	var ok := absf(measured / limited - 1.0) < 0.08
	print("PASS" if ok else "FAIL")
	quit(0 if ok else 1)
	return false
