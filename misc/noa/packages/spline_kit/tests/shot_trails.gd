extends SceneTree
## Picture of the trails: godot --path . -s tests/shot_trails.gd -- --out=trails.png
## A "car" drives a curve and leaves two tracks on the ground; a "sword" swings and leaves a glowing swish.

func _initialize() -> void:
	await process_frame
	var out := "trails.png"
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
	var root := Node3D.new()
	get_root().add_child(root)
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_COLOR
	env.environment.background_color = Color(0.45, 0.55, 0.65)
	env.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.environment.ambient_light_color = Color(0.8, 0.8, 0.8)
	root.add_child(env)
	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(40, 40)
	ground.mesh = plane
	var gm := StandardMaterial3D.new()
	gm.albedo_color = Color(0.62, 0.55, 0.42)
	ground.material_override = gm
	root.add_child(ground)
	var cam := Camera3D.new()
	root.add_child(cam)
	cam.position = Vector3(-4, 9, 14)
	cam.look_at(Vector3(0, 0, -0.5))
	cam.fov = 55

	var car := Node3D.new()
	root.add_child(car)
	var tracks: Array[RibbonTrail3D] = []
	for side in [-0.7, 0.7]:
		var anchor := Node3D.new()
		anchor.position = Vector3(0, 0, side)
		car.add_child(anchor)
		var t := RibbonTrail3D.new()
		t.ground_normal = Vector3.UP
		t.width_multiplier = 0.4
		t.time = 20.0
		t.min_vertex_distance = 0.25
		t.corner_vertices = 3
		t.end_cap_vertices = 4
		t.color = Color(0.12, 0.1, 0.08, 0.85)
		var c := Curve.new()
		c.add_point(Vector2(0, 1.0))
		c.add_point(Vector2(1, 0.6))
		t.width_curve = c
		t.set_process(false)
		anchor.add_child(t)
		tracks.append(t)

	var sword := Node3D.new()
	root.add_child(sword)
	var swish := RibbonTrail3D.new()
	swish.width_multiplier = 0.9
	swish.time = 0.5
	swish.min_vertex_distance = 0.05
	swish.blend_mode = RibbonLine3D.BlendMode.ADD
	var g := Gradient.new()
	g.set_color(0, Color(1, 0.95, 0.7, 1))
	g.set_color(1, Color(1, 0.3, 0.1, 0))
	swish.color_gradient = g
	var wc := Curve.new()
	wc.add_point(Vector2(0, 1.0))
	wc.add_point(Vector2(1, 0.0))
	swish.width_curve = wc
	swish.set_process(false)
	sword.add_child(swish)

	var dt := 1.0 / 60.0
	var t := 0.0
	for i in 400:
		t += dt
		# the car drives an S curve
		var x := -9.0 + t * 2.4
		var z := 3.0 * sin(t * 0.9)
		car.position = Vector3(x, 0, z)
		var ahead := Vector3(2.4, 0, 3.0 * 0.9 * cos(t * 0.9))
		car.rotation.y = atan2(-ahead.z, ahead.x)
		for tr in tracks:
			tr._process(dt)
		# the sword tip swings an arc above the car's end position
		var a := -1.0 + minf(t, 6.5) * 0.0 + sin(t * 4.0) * 1.1
		sword.position = Vector3(3.5 + 2.6 * sin(a), 0.6 + 2.2 * cos(a) - 0.8, 3.0)
		swish._process(dt)
	for i in 4:
		await process_frame
	get_root().get_texture().get_image().save_png(out)
	print("saved ", out, " points ", tracks[0].get_point_count(), " ", swish.get_point_count())
	quit()
