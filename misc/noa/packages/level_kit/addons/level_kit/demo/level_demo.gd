extends Node3D
## Demo of the Level Kit: a small hall built from blocks only, in code, the way an editor session would
## build it (shapes, extrude, inset, bevel, loop cut, texture placement). The textures are made here.
##
## Keys: W/S/A/D move, Q/E down/up, Shift faster, B bakes all blocks into plain nodes, Escape quits.
## Command line (after --): --shot=out.png (saves an image and quits), --bake (bake before the shot),
## --cam=x,y,z --yaw=degrees --pitch=degrees.

var camera: Camera3D
var label: Label
var shot_path := ""
var shot_wait := 0
var speed := 6.0
var yaw := -33.0
var pitch := -14.0


func _ready() -> void:
	var bake_first := false
	var cam_position := Vector3(-8.5, 4.2, 11.0)
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shot="):
			shot_path = arg.get_slice("=", 1)
		elif arg == "--bake":
			bake_first = true
		elif arg.begins_with("--cam="):
			var v := arg.get_slice("=", 1).split_floats(",")
			cam_position = Vector3(v[0], v[1], v[2])
		elif arg.begins_with("--yaw="):
			yaw = float(arg.get_slice("=", 1))
		elif arg.begins_with("--pitch="):
			pitch = float(arg.get_slice("=", 1))
	_environment()
	_build_level()
	camera = Camera3D.new()
	camera.position = cam_position
	camera.fov = 70.0
	add_child(camera)
	_aim()
	label = Label.new()
	label.position = Vector2(14.0, 10.0)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 6)
	var layer := CanvasLayer.new()
	layer.add_child(label)
	add_child(layer)
	if bake_first:
		await get_tree().process_frame
		_bake_all()
	_update_label()


func _aim() -> void:
	camera.rotation_degrees = Vector3(pitch, yaw, 0.0)


func _environment() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.55, 0.65, 0.78)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.62, 0.66, 0.72)
	env.ambient_light_energy = 1.0
	var world := WorldEnvironment.new()
	world.environment = env
	add_child(world)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-48.0, -30.0, 0.0)
	sun.light_energy = 0.9
	sun.shadow_enabled = true
	add_child(sun)


## A checker texture with a number-free pattern: grid lines every tile, tinted per material.
func _material(tint: Color) -> StandardMaterial3D:
	var image := Image.create(64, 64, false, Image.FORMAT_RGB8)
	for y in 64:
		for x in 64:
			var edge := x < 2 or y < 2
			var checker := ((x / 32) + (y / 32)) % 2 == 0
			var shade := 0.72 if checker else 0.86
			if edge:
				shade = 0.55
			image.set_pixel(x, y, Color(tint.r * shade, tint.g * shade, tint.b * shade))
	image.generate_mipmaps()
	var material := StandardMaterial3D.new()
	material.albedo_texture = ImageTexture.create_from_image(image)
	material.roughness = 0.9
	return material


func _block(shape: LevelMesh, at: Vector3, materials: Array[Material], yaw_degrees := 0.0) -> LevelBlock3D:
	var block := LevelBlock3D.new()
	block.level_mesh = shape
	block.materials = materials
	block.position = at
	block.rotation_degrees.y = yaw_degrees
	add_child(block)
	return block


func _build_level() -> void:
	var stone: Array[Material] = [_material(Color(0.78, 0.74, 0.68))]
	var wood: Array[Material] = [_material(Color(0.72, 0.5, 0.32))]
	var moss: Array[Material] = [_material(Color(0.5, 0.66, 0.45))]
	var tint2: Array[Material] = [stone[0], _material(Color(0.8, 0.4, 0.35))]

	# the floor: a slab whose top got a second material and a different texture scale
	var slab := LevelShapes.box(Vector3(16, 0.4, 16))
	_block(slab, Vector3(0, -0.4, 0), moss)

	# a wall with an arch, cut once through the middle so the lower half can get its own colour
	var arch := LevelShapes.arch(Vector3(8, 5, 0.6), 16, true)
	_block(arch, Vector3(0, 0, -6), stone)

	# a doorway in the side wall, bevelled on the outside corners
	var door := LevelShapes.arch(Vector3(5, 3.4, 0.5), 0, false)
	_block(door, Vector3(-7.8, 0, -1), stone, 90.0)

	# stairs up to a platform, the platform is a box with an inset panel pushed in
	var stairs := LevelShapes.stairs(Vector3(2.4, 2.0, 4.0), 8)
	_block(stairs, Vector3(5, 0, 2), wood)
	var platform := LevelShapes.box(Vector3(5, 2.0, 4))
	var top := _face_towards(platform, Vector3.UP)
	LevelOps.inset(platform, [top], 0.35)
	LevelOps.extrude(platform, [top], Vector3(0, -0.12, 0))
	_block(platform, Vector3(5, 0, -2.0), tint2)

	# a round column, a loop cut and a bevelled pillar next to it
	_block(LevelShapes.prism_round(Vector3(1.2, 4.0, 1.2), 20), Vector3(-3, 0, 2), stone)
	var pillar := LevelShapes.box(Vector3(1.2, 3.0, 1.2))
	var edge := _edge_between(pillar, Vector3.UP, Vector3.BACK)
	LevelOps.loop_cut(pillar, edge.x, edge.y, 0.5)
	LevelOps.bevel_edges(pillar, pillar.unique_edges().filter(func(e: Vector2i) -> bool:
			return absf(pillar.positions[e.x].y - pillar.positions[e.y].y) > 1.0), 0.12)
	_block(pillar, Vector3(-0.2, 0, 2.5), tint2)

	# a ramp
	_block(LevelShapes.ramp(Vector3(2.4, 1.0, 3.0)), Vector3(1.6, 0, 6.2), stone, 180.0)


func _face_towards(m: LevelMesh, direction: Vector3) -> int:
	var best := 0
	var best_dot := -2.0
	for f in m.faces.size():
		var d := m.face_normal(f).dot(direction)
		if d > best_dot:
			best_dot = d
			best = f
	return best


func _edge_between(m: LevelMesh, a: Vector3, b: Vector3) -> Vector2i:
	var fa := _face_towards(m, a)
	var fb := _face_towards(m, b)
	var edges: Dictionary = m.edge_face_map()
	for key: int in edges:
		var users: Array = edges[key]
		if users.has(fa) and users.has(fb):
			return Vector2i(key >> 32, key & 0xFFFFFFFF)
	return Vector2i(-1, -1)


func _bake_all() -> void:
	var count := 0
	for block in LevelBake.find_blocks(self):
		var baked := LevelBake.bake(block, false)
		LevelBake.swap_in_tree(block, baked)
		block.free()
		count += 1
	label.text = "Baked %d blocks into plain nodes" % count


func _update_label() -> void:
	var blocks := LevelBake.find_blocks(self).size()
	label.text = "%d level blocks. W/S/A/D/Q/E move, B bakes them into plain nodes." % blocks if blocks > 0 else label.text


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
		if event.keycode == KEY_B:
			_bake_all()
		elif event.keycode == KEY_ESCAPE:
			get_tree().quit()
	elif event is InputEventMouseMotion and event.button_mask & MOUSE_BUTTON_MASK_RIGHT:
		yaw -= event.relative.x * 0.2
		pitch = clampf(pitch - event.relative.y * 0.2, -85.0, 85.0)
		_aim()


func _process(delta: float) -> void:
	var dir := Vector3.ZERO
	if Input.is_key_pressed(KEY_W):
		dir -= camera.global_transform.basis.z
	if Input.is_key_pressed(KEY_S):
		dir += camera.global_transform.basis.z
	if Input.is_key_pressed(KEY_A):
		dir -= camera.global_transform.basis.x
	if Input.is_key_pressed(KEY_D):
		dir += camera.global_transform.basis.x
	if Input.is_key_pressed(KEY_E):
		dir += Vector3.UP
	if Input.is_key_pressed(KEY_Q):
		dir += Vector3.DOWN
	camera.position += dir * speed * delta * (3.0 if Input.is_key_pressed(KEY_SHIFT) else 1.0)
	if shot_path != "":
		shot_wait += 1
		if shot_wait == 20:
			get_viewport().get_texture().get_image().save_png(shot_path)
			get_tree().quit()
