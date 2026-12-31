extends Node3D
## Renderer check (needs a window and a GPU, any renderer):
##   godot --path misc/noa/packages/water_flow_kit res://tests/render_check.tscn --resolution 480x270 --fixed-fps 60
## Draws a strip of the demo water twice: with a flow speed from FlowPath3D.apply_to_material() and with none, and with and
## without foam. The stripes must move at the speed that was set (and stand still at 0), foam must be brighter.
## Prints "RESULT: PASS" or "RESULT: FAIL".

var failures := 0
var camera: Camera3D
var water: MeshInstance3D
var material: ShaderMaterial


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _ready() -> void:
	var environment := Environment.new()
	environment.background_mode = Environment.BG_COLOR
	environment.background_color = Color(0.1, 0.1, 0.1)
	var world_environment := WorldEnvironment.new()
	world_environment.environment = environment
	add_child(world_environment)
	camera = Camera3D.new()
	camera.position = Vector3(0.0, 6.0, 0.0)
	camera.rotation_degrees = Vector3(-90.0, 0.0, 0.0)
	camera.fov = 50.0
	add_child(camera)
	# a river of 40 m, 5 m wide, 1.5 % fall, as a flat strip with the UV the demo uses (4 m per texture repeat)
	var river := FlowPath3D.new()
	var curve := Curve3D.new()
	curve.add_point(Vector3(0.0, 0.0, -20.0))
	curve.add_point(Vector3(0.0, -0.6, 20.0))
	river.curve = curve
	river.width_m = 5.0
	river.discharge_m3s = 0.6
	add_child(river)
	var surface := SurfaceTool.new()
	surface.begin(Mesh.PRIMITIVE_TRIANGLE_STRIP)
	for k in 41:
		var z := -20.0 + k
		for edge in [-1.0, 1.0]:
			surface.set_uv(Vector2(0.5 + 0.5 * edge, float(k) / 4.0))
			surface.set_normal(Vector3.UP)
			surface.add_vertex(Vector3(2.5 * edge, 0.0, z))
	water = MeshInstance3D.new()
	water.mesh = surface.commit()
	material = ShaderMaterial.new()
	material.shader = load("res://addons/water_flow_kit/demo/flow_stripes.gdshader")
	water.material_override = material
	add_child(water)
	check(river.apply_to_material(material, 0.0, 40.0, 4.0, &"flow_speed", &"foam"), "the demo shader has the uniforms")
	print("flow_speed set: ", material.get_shader_parameter("flow_speed"), " repeats/s, mean speed ", river.mean_speed(), " m/s")
	_run.call_deferred()


func _frames(count: int) -> void:
	for i in count:
		await get_tree().process_frame


func _shot() -> Image:
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()


func _difference(a: Image, b: Image) -> float:
	var sum := 0.0
	var n := 0
	for y in range(0, a.get_height(), 2):
		for x in range(0, a.get_width(), 2):
			var ca := a.get_pixel(x, y)
			var cb := b.get_pixel(x, y)
			sum += absf(ca.r - cb.r) + absf(ca.g - cb.g) + absf(ca.b - cb.b)
			n += 1
	return sum / n


func _mean(a: Image) -> float:
	var sum := 0.0
	var n := 0
	for y in range(0, a.get_height(), 2):
		for x in range(0, a.get_width(), 2):
			var c := a.get_pixel(x, y)
			sum += c.r + c.g + c.b
			n += 1
	return sum / n


func _run() -> void:
	var speed := float(material.get_shader_parameter("flow_speed"))
	check(speed > 0.05, "a speed was set (%f)" % speed)
	material.set_shader_parameter("foam", 0.0)
	await _frames(10)
	var first := await _shot()
	await _frames(30)
	var second := await _shot()
	var moving := _difference(first, second)
	check(moving > 0.02, "the stripes move while the water runs (%f)" % moving)
	material.set_shader_parameter("flow_speed", 0.0)
	await _frames(10)
	var third := await _shot()
	await _frames(30)
	var fourth := await _shot()
	var standing := _difference(third, fourth)
	check(standing < 0.001, "the stripes stand still at speed 0 (%f)" % standing)
	material.set_shader_parameter("foam", 1.0)
	await _frames(5)
	var foamy := await _shot()
	check(_mean(foamy) > _mean(fourth) * 1.15, "foam is brighter (%f vs %f)" % [_mean(foamy), _mean(fourth)])
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	get_tree().quit(0 if failures == 0 else 1)
