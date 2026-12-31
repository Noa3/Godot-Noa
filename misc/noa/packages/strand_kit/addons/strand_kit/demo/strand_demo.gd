extends Node3D
## Demo of the Strand Kit: attach this script to a Node3D (or use demo.tscn behaviour by running it as the main scene).
## A rope with a heavy end that swings, a rope hung between two posts, a flag in the wind and a ball that the flag
## and the ropes collide with. Everything is built from code in about 40 lines.


func _ready() -> void:
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_COLOR
	env.environment.background_color = Color(0.55, 0.7, 0.9)
	env.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.environment.ambient_light_color = Color(0.7, 0.7, 0.75)
	add_child(env)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	add_child(sun)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 2.2, 8)
	add_child(cam)

	# A rope with a 100x heavy end, released horizontally: it swings and keeps its length.
	var swing_root := Node3D.new()
	swing_root.position = Vector3(-3, 4, 0)
	add_child(swing_root)
	var swing := StrandRope3D.new()
	swing.length = 3.0
	swing.end_weight = 100.0
	swing.radius = 0.04
	swing_root.add_child(swing)
	await get_tree().physics_frame
	swing.reset(Vector3.RIGHT)

	# A cable between two posts.
	var post_a := Node3D.new()
	post_a.position = Vector3(-1.5, 3, 0)
	var post_b := Node3D.new()
	post_b.position = Vector3(1.0, 3, 0)
	add_child(post_a)
	add_child(post_b)
	var cable := StrandRope3D.new()
	cable.slack = 0.15
	cable.length = 0.0
	cable.position = post_a.position
	add_child(cable)
	cable.end_node = cable.get_path_to(post_b)
	cable.reset()

	# A ball and a flag in the wind.
	var ball := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = 0.5
	shape.shape = sphere
	ball.add_child(shape)
	var ball_mesh := MeshInstance3D.new()
	var sm := SphereMesh.new()
	sm.radius = 0.5
	sm.height = 1.0
	ball_mesh.mesh = sm
	ball.add_child(ball_mesh)
	ball.position = Vector3(2.6, 1.0, 0.4)
	ball.add_to_group(StrandColliders.DEFAULT_GROUP)
	add_child(ball)
	var flag := StrandCloth3D.new()
	flag.size = Vector2(2.0, 1.4)
	flag.resolution = Vector2i(24, 17)
	flag.pin = StrandCloth3D.Pin.LEFT_EDGE
	flag.wind = Vector3(0, 0, 4)
	flag.position = Vector3(2.0, 3.0, 0)
	flag.rotation_degrees = Vector3(0, 0, -90)
	add_child(flag)
