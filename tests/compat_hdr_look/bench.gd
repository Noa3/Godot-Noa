extends SceneTree

# Frame time of a Compatibility scene with sky light, reflections and glow, to compare hdr_look on and off.
# Run through bench.sh. Prints "MEAN_FRAME_MS <value>" over the measured frames (vsync must be off).

const WARMUP := 60
const FRAMES := 300

var _frame := 0
var _start := 0
var _frames := FRAMES


func _initialize() -> void:
	if OS.has_environment("BENCH_FRAMES"):
		_frames = int(OS.get_environment("BENCH_FRAMES"))
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	sky.sky_material = ProceduralSkyMaterial.new()
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	env.glow_enabled = true
	env.glow_intensity = 0.8
	env.glow_hdr_threshold = 0.8
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var cam := Camera3D.new()
	root.add_child(cam)
	cam.position = Vector3(0, 1.5, 6)
	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.rotation_degrees = Vector3(-45, -30, 0)
	root.add_child(sun)
	for i in 25:
		var s := MeshInstance3D.new()
		s.mesh = SphereMesh.new()
		var m := StandardMaterial3D.new()
		m.albedo_color = Color.from_hsv(i / 25.0, 0.6, 0.9)
		m.metallic = (i % 5) / 4.0
		m.roughness = 0.2 + 0.15 * (i / 5)
		if i % 7 == 0:
			m.emission_enabled = true
			m.emission = m.albedo_color
			m.emission_energy_multiplier = 4.0
		s.material_override = m
		s.position = Vector3((i % 5) * 1.6 - 3.2, 0.8 + (i / 5) * 1.2, -1.0)
		root.add_child(s)


func _process(_delta: float) -> bool:
	_frame += 1
	if _frame == WARMUP:
		_start = Time.get_ticks_usec()
	elif _frame == WARMUP + _frames:
		var ms := (Time.get_ticks_usec() - _start) / 1000.0 / _frames
		print("MEAN_FRAME_MS ", snappedf(ms, 0.001))
		quit()
	return false
