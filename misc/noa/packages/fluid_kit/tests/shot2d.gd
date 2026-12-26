extends SceneTree
## Renders a FluidVolume2D scene to a PNG: godot --path . -s tests/shot2d.gd -- out.png [frames] [preset] [backend]

func _initialize() -> void:
	Engine.max_physics_steps_per_frame = 1
	var args := OS.get_cmdline_user_args()
	var out := args[0] if args.size() > 0 else "/tmp/fl/shot2d.png"
	var frames := int(args[1]) if args.size() > 1 else 90
	var preset := args[2] if args.size() > 2 else "water"
	var backend := args[3] if args.size() > 3 else "gpu"
	var scene := Node2D.new()
	root.add_child(scene)
	var bg := ColorRect.new()
	bg.color = Color(0.12, 0.13, 0.16)
	bg.size = Vector2(1000, 700)
	scene.add_child(bg)
	var vol := FluidVolume2D.new()
	match preset:
		"slime": vol.settings = FluidSettings.slime()
		"lava": vol.settings = FluidSettings.lava()
		"blood": vol.settings = FluidSettings.blood()
		_: vol.settings = FluidSettings.water()
	vol.size = Vector2(640, 400)
	vol.position = Vector2(320, 200)
	vol.max_particles = 6000 if backend == "gpu" else 1500
	vol.backend = FluidVolume2D.Backend.GPU if backend == "gpu" else FluidVolume2D.Backend.CPU
	scene.add_child(vol)
	var floor := FluidCollider2D.new()
	floor.shape = FluidCollider2D.Shape.PLANE
	floor.position = Vector2(0, 200)
	vol.add_child(floor)
	var ball := FluidCollider2D.new()
	ball.shape = FluidCollider2D.Shape.CIRCLE
	ball.radius = 40.0
	ball.position = Vector2(100, 130)
	vol.add_child(ball)
	await process_frame
	await process_frame
	vol.fill_rect(Rect2(Vector2(-300, -190) + vol.position, Vector2(200, 300)))
	for f in frames:
		await physics_frame
	await process_frame
	await process_frame
	await process_frame
	var image := root.get_viewport().get_texture().get_image()
	image.save_png(out)
	var ps := vol.solver.read_positions()
	var lo := Vector3(1e9, 1e9, 0)
	var hi := Vector3(-1e9, -1e9, 0)
	for q in ps:
		lo = Vector3(minf(lo.x, q.x), minf(lo.y, q.y), 0)
		hi = Vector3(maxf(hi.x, q.x), maxf(hi.y, q.y), 0)
	print("bounds ", lo, hi)
	var vi: Image = vol._viewport.get_texture().get_image()
	vi.save_png("/tmp/fl/blobs.png")
	var mx := 0.0
	for yy in range(0, vi.get_height(), 4):
		for xx in range(0, vi.get_width(), 4):
			mx = maxf(mx, vi.get_pixel(xx, yy).r)
	print("blob max red ", mx, " vp ", vi.get_size())
	print("saved ", out, " ", image.get_size(), " status=", vol.status, " particles=", vol.solver.read_positions().size())
	vol.queue_free()
	await process_frame
	quit(0)
