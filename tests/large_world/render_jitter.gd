extends SceneTree
# Renders a thin bar at several distances from the zero point while the camera moves in 0.5 mm steps and
# prints where the left edge of the bar appears on screen. With exact positions the edge moves evenly.
# Run (window needed, e.g. xvfb-run): godot --path tests/large_world --resolution 640x400 -s render_jitter.gd -- [--origin] [--distances=0,1e4,1e5]
# Output lines: "D=<meters> origin=<0|1> edges=<px,px,...>"

const STEPS := 36
const STEP_MM := 0.5

func _initialize() -> void:
	var use_origin := "--origin" in OS.get_cmdline_user_args()
	var distances: Array = [0.0, 1e3, 1e4, 1e5, 1e6]
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--distances="):
			distances = []
			for s in a.substr(12).split(","):
				distances.append(float(s))
	RenderingServer.set_default_clear_color(Color.BLACK)
	for d in distances:
		await _run(d, use_origin)
	quit()

func _unshaded(c: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.albedo_color = c
	return m

func _run(d: float, use_origin: bool) -> void:
	var world := Node3D.new()
	root.add_child(world)
	var wall := MeshInstance3D.new()
	var q := QuadMesh.new()
	q.size = Vector2(4, 4)
	wall.mesh = q
	wall.material_override = _unshaded(Color(0.1, 0.1, 0.1))
	wall.position = Vector3(d, 0, -3)
	world.add_child(wall)
	var bar := MeshInstance3D.new()
	var b := BoxMesh.new()
	b.size = Vector3(0.05, 0.5, 0.05)
	bar.mesh = b
	bar.material_override = _unshaded(Color.WHITE)
	bar.position = Vector3(d, 0, -2)
	world.add_child(bar)
	var cam := Camera3D.new()
	cam.name = "Camera3D"
	cam.fov = 5.0
	cam.near = 0.05
	cam.far = 20.0
	cam.current = true
	cam.position = Vector3(d, 0, 0)
	world.add_child(cam)
	if use_origin:
		var o := FloatingOrigin.new()
		o.name = "Origin"
		o.target = NodePath("../Camera3D")
		world.add_child(o)
	var cam_x := d # camera position in 64-bit math, as the game logic would keep it
	await physics_frame
	await physics_frame
	await RenderingServer.frame_post_draw
	var edges: Array = []
	for k in STEPS:
		# The game moves the camera by 0.5 mm. In a normal build the position is rounded to 32 bits.
		cam_x = d + STEP_MM * 0.001 * k
		if use_origin:
			var o: FloatingOrigin = world.get_node("Origin")
			cam.global_position = o.to_local(WorldPosition.from_doubles(cam_x, 0.0, 0.0))
		else:
			cam.global_position = Vector3(cam_x, 0.0, 0.0)
		await RenderingServer.frame_post_draw
		await RenderingServer.frame_post_draw
		var img := root.get_texture().get_image()
		var y := img.get_height() / 2
		var edge := -1
		for x in img.get_width():
			if img.get_pixel(x, y).r > 0.5:
				edge = x
				break
		edges.append(edge)
	print("D=%d origin=%d edges=%s" % [int(d), 1 if use_origin else 0, ",".join(PackedStringArray(edges.map(func(e): return str(e))))])
	world.queue_free()
	await process_frame
