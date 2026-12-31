extends Node3D
## Test scene for run.sh: a red cube that moves at a known speed, a floor, a light, a tone, and a log line per
## frame ("TESTFRAME index delta game_time x") that the checks read.

const SPEED := 6.0 # meters per second

var _cube: MeshInstance3D
var _t := 0.0
var _frame := 0


func _ready() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.3, 0.5)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.4, 0.4, 0.4)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var cam := Camera3D.new()
	cam.name = "MainCamera"
	cam.position = Vector3(0, 1.5, 6)
	add_child(cam)
	cam.current = true

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	add_child(sun)

	var floor_mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(30, 30)
	floor_mesh.mesh = plane
	var floor_mat := StandardMaterial3D.new()
	floor_mat.albedo_color = Color(0.6, 0.6, 0.6)
	floor_mesh.material_override = floor_mat
	add_child(floor_mesh)

	_cube = MeshInstance3D.new()
	_cube.name = "Cube"
	_cube.mesh = BoxMesh.new()
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.9, 0.1, 0.1)
	_cube.material_override = mat
	_cube.position = Vector3(-3, 0.5, 0)
	add_child(_cube)

	var player := AudioStreamPlayer.new()
	player.stream = _tone()
	add_child(player)
	player.play()


func _tone() -> AudioStreamWAV:
	var rate := 44100
	var data := PackedByteArray()
	data.resize(rate * 2)
	for i in rate:
		data.encode_s16(i * 2, int(sin(TAU * 440.0 * i / rate) * 12000.0))
	var wav := AudioStreamWAV.new()
	wav.format = AudioStreamWAV.FORMAT_16_BITS
	wav.mix_rate = rate
	wav.data = data
	wav.loop_mode = AudioStreamWAV.LOOP_FORWARD
	wav.loop_end = rate
	return wav


func _process(delta: float) -> void:
	_t += delta
	_cube.position.x = -3.0 + _t * SPEED
	print("TESTFRAME %d %.6f %.6f %.4f" % [_frame, delta, _t, _cube.position.x])
	_frame += 1
