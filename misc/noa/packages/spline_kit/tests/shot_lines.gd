extends SceneTree
## Pictures of the ribbon lines: godot --path . -s tests/shot_lines.gd -- --out=lines.png [--flat]
## --flat uses the flat alignment instead of the camera-facing one (both must look the same from above).

func _initialize() -> void:
	await process_frame
	var out := "lines.png"
	var flat := false
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
		elif a == "--flat":
			flat = true
	var root := Node3D.new()
	get_root().add_child(root)
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_COLOR
	env.environment.background_color = Color(0.16, 0.16, 0.18)
	root.add_child(env)
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 12.0
	root.add_child(cam)
	cam.position = Vector3(0, 10, 0)
	cam.look_at(Vector3.ZERO, Vector3(0, 0, -1))
	var checker := _checker()
	var zig := PackedVector3Array([Vector3(-5, 0, 0), Vector3(-3, 0, 1.2), Vector3(-1, 0, -1.2), Vector3(1, 0, 1.2), Vector3(3, 0, 0), Vector3(5, 0, 1.6)])
	var rows := [
		{"z": -4.5, "corner": 0, "cap": 0, "tex": 0, "gradient": false},
		{"z": -2.5, "corner": 8, "cap": 8, "tex": 0, "gradient": false},
		{"z": -0.5, "corner": 8, "cap": 8, "tex": 1, "gradient": false},
		{"z": 1.5, "corner": 4, "cap": 4, "tex": 3, "gradient": false},
		{"z": 3.5, "corner": 8, "cap": 8, "tex": 0, "gradient": true},
	]
	for r in rows:
		var line := RibbonLine3D.new()
		line.alignment = RibbonLine3D.Alignment.LOCAL_Y if flat else RibbonLine3D.Alignment.VIEW
		line.positions = zig
		line.width_multiplier = 0.9
		line.corner_vertices = r["corner"]
		line.end_cap_vertices = r["cap"]
		line.texture_mode = r["tex"]
		line.texture = checker
		line.texture_scale = Vector2(1.0, 1.0) if r["tex"] != 3 else Vector2(1.0, 1.0)
		if r["gradient"]:
			var g := Gradient.new()
			g.set_color(0, Color(1, 0.3, 0.2))
			g.set_color(1, Color(0.2, 0.6, 1, 0.3))
			line.color_gradient = g
			var c := Curve.new()
			c.add_point(Vector2(0, 0.4))
			c.add_point(Vector2(0.5, 1.0))
			c.add_point(Vector2(1, 0.2))
			line.width_curve = c
		root.add_child(line)
		line.position = Vector3(0, 0, r["z"])
	for i in 6:
		await process_frame
	get_root().get_texture().get_image().save_png(out)
	print("saved ", out)
	quit()

func _checker() -> Texture2D:
	var img := Image.create(32, 32, false, Image.FORMAT_RGBA8)
	for y in 32:
		for x in 32:
			var on := ((x / 8) + (y / 16)) % 2 == 0
			img.set_pixel(x, y, Color(1, 1, 1) if on else Color(0.55, 0.55, 0.6))
	return ImageTexture.create_from_image(img)
