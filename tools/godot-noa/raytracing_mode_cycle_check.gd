# Mode cycle check for path tracing (GodotN): switches the raytracing mode 2 -> 0 -> 1 -> 2 -> 0 -> 2 at runtime with a few
# dozen frames between, with one custom shader quad in view. The pipeline variant is built on first use, so every switch must
# draw without error messages, and the last path traced picture must show the shader colour. Exit code 1 on FAIL.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_mode_cycle_check.gd
extends SceneTree

const MODES := [2, 0, 1, 2, 0, 2]
const FRAMES_PER_MODE := 120

var _frames := 0
var _cam: Camera3D

func _initialize() -> void:
	_cam = Camera3D.new()
	_cam.position = Vector3(0, 0, 4)
	root.add_child(_cam)
	var mi := MeshInstance3D.new()
	var q := QuadMesh.new()
	q.size = Vector2(2, 2)
	mi.mesh = q
	var sh := Shader.new()
	sh.code = "shader_type spatial; render_mode unshaded; void fragment() { ALBEDO = vec3(0.0, 1.0, 0.0); }"
	var m := ShaderMaterial.new()
	m.shader = sh
	mi.material_override = m
	root.add_child(mi)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.2, 0.2)
	we.environment = env
	root.add_child(we)

func _process(_d: float) -> bool:
	var step := _frames / FRAMES_PER_MODE
	if _frames % FRAMES_PER_MODE == 0 and step < MODES.size():
		RenderingServer.set_raytracing_mode(MODES[step])
		print("mode ", MODES[step], " at frame ", _frames)
	_frames += 1
	if _frames >= FRAMES_PER_MODE * MODES.size():
		var p := root.get_texture().get_image().get_pixel(root.size.x / 2, root.size.y / 2).srgb_to_linear()
		if p.g > 0.8 and p.r < 0.3 and p.b < 0.3:
			print("PASS: mode cycle, centre pixel ", p)
			quit()
		else:
			print("FAIL: centre pixel ", p)
			quit(1)
	return false
