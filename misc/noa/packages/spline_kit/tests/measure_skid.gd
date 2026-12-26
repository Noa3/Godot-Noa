extends SceneTree
## Renders a dark skid mark over gray ground and checks that the mark is darker than the ground. Needs a window:
##   xvfb-run godot --path . --rendering-method forward_plus|mobile|gl_compatibility -s tests/measure_skid.gd
## Prints the brightness of both and "RESULT: PASS" or "RESULT: FAIL".

func _initialize() -> void:
	await process_frame
	var root := Node3D.new()
	get_root().add_child(root)
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_COLOR
	env.environment.background_color = Color(0.3, 0.3, 0.3)
	env.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.environment.ambient_light_color = Color(1, 1, 1)
	root.add_child(env)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 20, 0)
	root.add_child(sun)
	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(40, 40)
	ground.mesh = plane
	var ground_material := StandardMaterial3D.new()
	ground_material.albedo_color = Color(0.3, 0.3, 0.33)
	ground_material.roughness = 0.9
	ground.material_override = ground_material
	root.add_child(ground)
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 12.0
	root.add_child(cam)
	cam.position = Vector3(0, 10, 0)
	cam.look_at(Vector3.ZERO, Vector3(0, 0, -1))
	# The same gradient as the demo's skid marks.
	var skid := RibbonLine3D.new()
	skid.alignment = RibbonLine3D.Alignment.LOCAL_Y
	skid.width_multiplier = 0.8
	skid.color_gradient = preload("res://addons/spline_kit/demo/spline_demo.gd").skid_gradient()
	var points := PackedVector3Array()
	for i in 41:
		points.push_back(Vector3(-5.0 + i * 0.25, 0.012, 0))
	skid.positions = points
	root.add_child(skid)
	for i in 5:
		await process_frame
	var image := get_root().get_texture().get_image()
	var center := image.get_pixel(image.get_width() / 2, image.get_height() / 2)
	var beside := image.get_pixel(image.get_width() / 2, image.get_height() / 2 + 120)
	var mark := (center.r + center.g + center.b) / 3.0
	var floor_value := (beside.r + beside.g + beside.b) / 3.0
	print("mark ", snappedf(mark, 0.001), " ground ", snappedf(floor_value, 0.001))
	var ok := mark < floor_value * 0.75
	print("RESULT: ", "PASS" if ok else "FAIL")
	quit(0 if ok else 1)
