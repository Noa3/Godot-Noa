extends Node3D
## Demo of the Destruction Kit: a brick wall, a stone pillar, a glass pane and a crate. They are cut
## into pieces when the demo starts (this takes a moment); then you break them.
##
## Keys: Space or left mouse button shoots a ball from the camera, E blows up the wall's foot,
## 1 to 4 quality (low to ultra), R builds everything again.
## Command line (after --): --quality=2 --shot=out.png (saves an image after 6 s and quits).

var camera: Camera3D
var label: Label
var things: Array[Destructible3D] = []
var clock := 0.0
var shot_path := ""
var shot_taken := false


func _ready() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--quality="):
			DestructionSettings.set_quality(int(arg.get_slice("=", 1)) as DestructionSettings.Quality)
		elif arg.begins_with("--shot="):
			shot_path = arg.get_slice("=", 1)
	_build_environment()
	_build_ground()
	_build_things()
	_build_hud()


func _process(delta: float) -> void:
	clock += delta
	var manager := DestructionManager.instance
	var loose := manager.get_loose_piece_count() if manager != null else 0
	var standing := 0
	var total := 0
	for thing in things:
		standing += thing.get_standing_piece_count()
		total += thing.fracture_data.get_piece_count()
	label.text = "Destruction Kit demo\nquality %s   loose pieces %d / %d   standing %d of %d\nSpace or click: shoot   E: blast the wall   1 to 4 quality   R rebuild" % [
		DestructionSettings.Quality.keys()[DestructionSettings.get_quality()], loose, DestructionSettings.get_max_pieces(), standing, total]
	if shot_path != "":
		if clock > 1.0 and not shot_taken:
			shot_taken = true
			_shoot(Vector3(-1.0, 2.0, 0.0))
		if clock > 6.0:
			get_viewport().get_texture().get_image().save_png(shot_path)
			get_tree().quit()


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed:
		match event.keycode:
			KEY_SPACE: _shoot(Vector3.ZERO)
			KEY_E: things[0].explode(things[0].to_global(Vector3(0, -1.2, 0)), 1200.0, 2.5)
			KEY_1: DestructionSettings.set_quality(DestructionSettings.Quality.LOW)
			KEY_2: DestructionSettings.set_quality(DestructionSettings.Quality.MEDIUM)
			KEY_3: DestructionSettings.set_quality(DestructionSettings.Quality.HIGH)
			KEY_4: DestructionSettings.set_quality(DestructionSettings.Quality.ULTRA)
			KEY_R: get_tree().reload_current_scene()
	elif event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
		_shoot(Vector3.ZERO)


func _shoot(aim_offset: Vector3) -> void:
	var ball := RigidBody3D.new()
	var shape := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = 0.25
	shape.shape = sphere
	ball.add_child(shape)
	var mesh := MeshInstance3D.new()
	var sphere_mesh := SphereMesh.new()
	sphere_mesh.radius = 0.25
	sphere_mesh.height = 0.5
	mesh.mesh = sphere_mesh
	ball.add_child(mesh)
	ball.mass = 25.0
	ball.position = camera.global_position + Vector3(0, -0.3, -1)
	add_child(ball)
	var target := Vector3(0, 1.8, 0) + aim_offset
	ball.linear_velocity = (target - ball.position).normalized() * 28.0
	get_tree().create_timer(8.0).timeout.connect(ball.queue_free)


func _build_environment() -> void:
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-45, 35, 0)
	sun.shadow_enabled = true
	add_child(sun)
	var environment := Environment.new()
	environment.background_mode = Environment.BG_COLOR
	environment.background_color = Color(0.6, 0.72, 0.88)
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	environment.ambient_light_color = Color(0.6, 0.65, 0.75)
	var world := WorldEnvironment.new()
	world.environment = environment
	add_child(world)
	camera = Camera3D.new()
	camera.position = Vector3(0, 2.4, 9.5)
	camera.look_at_from_position(camera.position, Vector3(0, 1.6, 0))
	add_child(camera)


func _build_ground() -> void:
	var ground := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(80, 1, 80)
	shape.shape = box
	shape.position.y = -0.5
	ground.add_child(shape)
	var mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(80, 80)
	mesh.mesh = plane
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.45, 0.5, 0.4)
	mesh.material_override = material
	ground.add_child(mesh)
	add_child(ground)


func _material(color: Color, roughness := 0.8, alpha := 1.0) -> StandardMaterial3D:
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(color, alpha)
	material.roughness = roughness
	if alpha < 1.0:
		material.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	return material


func _thing(mesh: Mesh, at: Vector3, strength: Destructible3D.Strength, pieces: int, anchor := Destructible3D.Anchor.BOTTOM, mass := 800.0) -> Destructible3D:
	var thing := Destructible3D.new()
	thing.source_mesh = mesh
	thing.strength = strength
	thing.piece_count = pieces
	thing.anchor = anchor
	thing.mass = mass
	thing.position = at
	thing.inner_material = _material(Color(0.35, 0.3, 0.28), 1.0)
	add_child(thing)
	thing.fracture_in_editor()
	things.append(thing)
	return thing


func _build_things() -> void:
	var wall := BoxMesh.new()
	wall.size = Vector3(4.0, 3.0, 0.4)
	wall.material = _material(Color(0.7, 0.35, 0.25))
	_thing(wall, Vector3(0, 1.5, 0), Destructible3D.Strength.BRICK, 70)

	var pillar := CylinderMesh.new()
	pillar.top_radius = 0.4
	pillar.bottom_radius = 0.4
	pillar.height = 3.2
	pillar.material = _material(Color(0.75, 0.75, 0.72), 0.9)
	_thing(pillar, Vector3(-4.0, 1.6, -0.5), Destructible3D.Strength.STONE, 36)

	var glass := BoxMesh.new()
	glass.size = Vector3(1.6, 2.2, 0.06)
	glass.material = _material(Color(0.6, 0.85, 1.0), 0.1, 0.45)
	_thing(glass, Vector3(3.8, 1.1, 0.5), Destructible3D.Strength.GLASS, 30)

	var crate := BoxMesh.new()
	crate.size = Vector3(1.0, 1.0, 1.0)
	crate.material = _material(Color(0.55, 0.38, 0.2))
	_thing(crate, Vector3(2.0, 0.5, 2.5), Destructible3D.Strength.WOOD, 14, Destructible3D.Anchor.NONE, 40.0)


func _build_hud() -> void:
	var layer := CanvasLayer.new()
	label = Label.new()
	label.position = Vector2(12, 8)
	layer.add_child(label)
	add_child(layer)
