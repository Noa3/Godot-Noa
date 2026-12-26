extends Node3D
## Demo of the Fluid Kit in 3D. Everything is built in code so the scene file stays tiny.
##   1  pour water into a glass     2  dam break     3  slime     4  lava     5  blood
##   B  drop a floating box         Q  next quality level          R  start again
## The camera turns with the right mouse button; the wheel zooms.

var volume: FluidVolume3D
var glass: FluidCollider3D
var emitter: FluidEmitter3D
var label := Label.new()
var camera := Camera3D.new()
var yaw := 0.6
var pitch := -0.4
var distance := 1.15
var box_body: RigidBody3D


func _ready() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.52, 0.62, 0.76)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.75, 0.8, 0.9)
	env.ambient_light_energy = 0.8
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	add_child(sun)
	add_child(camera)
	_floor()
	var layer := CanvasLayer.new()
	label.position = Vector2(12, 8)
	label.add_theme_color_override("font_color", Color.WHITE)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 6)
	layer.add_child(label)
	add_child(layer)
	_scene_glass()
	_update_camera()


func _floor() -> void:
	var mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(6, 6)
	mesh.mesh = plane
	var mat := StandardMaterial3D.new()
	var img := Image.create(8, 8, false, Image.FORMAT_RGB8)
	for y in 8:
		for x in 8:
			img.set_pixel(x, y, Color(0.9, 0.9, 0.9) if (x + y) % 2 == 0 else Color(0.3, 0.34, 0.4))
	mat.albedo_texture = ImageTexture.create_from_image(img)
	mat.uv1_scale = Vector3(12, 12, 1)
	mat.texture_filter = BaseMaterial3D.TEXTURE_FILTER_NEAREST
	mesh.material_override = mat
	add_child(mesh)
	var ground := FluidCollider3D.new()
	ground.shape = FluidCollider3D.Shape.PLANE
	add_child(ground)
	var body := StaticBody3D.new()
	var cs := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(6, 0.2, 6)
	cs.shape = box
	body.add_child(cs)
	body.position.y = -0.1
	add_child(body)


func _clear() -> void:
	for n in [volume, glass, box_body]:
		if n != null and is_instance_valid(n):
			n.queue_free()
	volume = null
	glass = null
	box_body = null


func _new_volume(settings: FluidSettings, size: Vector3) -> void:
	volume = FluidVolume3D.new()
	volume.settings = settings
	volume.size = size
	volume.position = Vector3(0, size.y * 0.5, 0)
	volume.max_particles = 60000
	add_child(volume)


func _scene_glass() -> void:
	_clear()
	_new_volume(FluidSettings.water(), Vector3(0.6, 0.7, 0.6))
	# A glass: the liquid is kept inside a box (container) of 0.3 x 0.4 x 0.3 m.
	glass = FluidCollider3D.new()
	glass.shape = FluidCollider3D.Shape.BOX
	glass.role = FluidCollider3D.Role.CONTAINER
	glass.box_size = Vector3(0.3, 0.4, 0.3)
	glass.position = Vector3(0.0, 0.2 - volume.position.y, 0.0)
	volume.add_child(glass)
	var wire := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = glass.box_size
	wire.mesh = bm
	var gm := StandardMaterial3D.new()
	gm.albedo_color = Color(0.8, 0.9, 1.0, 0.12)
	gm.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	gm.cull_mode = BaseMaterial3D.CULL_FRONT
	wire.material_override = gm
	glass.add_child(wire)
	emitter = FluidEmitter3D.new()
	emitter.rotation_degrees = Vector3(-90, 0, 0)
	emitter.position = Vector3(0.02, 0.62 - volume.position.y, 0.0)
	emitter.rate = 1500.0
	emitter.speed = 1.2
	emitter.radius = 0.025
	volume.add_child(emitter)
	_hint("1: pour water into a glass")


func _scene_dam(settings: FluidSettings, title: String) -> void:
	_clear()
	_new_volume(settings, Vector3(1.2, 0.8, 0.6))
	var fill := FluidEmitter3D.new()
	fill.shape = FluidEmitter3D.Shape.BOX
	fill.box_size = Vector3(0.35, 0.5, 0.5)
	fill.position = Vector3(-0.38, -0.12, 0.0)
	volume.add_child(fill)
	var wall := FluidCollider3D.new()
	wall.shape = FluidCollider3D.Shape.BOX
	wall.box_size = Vector3(0.04, 0.2, 0.6)
	wall.position = Vector3(0.25, -0.3, 0.0)
	volume.add_child(wall)
	var mesh := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = wall.box_size
	mesh.mesh = bm
	wall.add_child(mesh)
	_hint(title)


func _hint(text: String) -> void:
	label.text = text + "\n1 glass, 2 dam break, 3 slime, 4 lava, 5 blood, B box, Q quality, R restart"


func _drop_box() -> void:
	if box_body != null:
		box_body.queue_free()
	box_body = RigidBody3D.new()
	var cs := CollisionShape3D.new()
	var shape := BoxShape3D.new()
	shape.size = Vector3.ONE * 0.1
	cs.shape = shape
	box_body.add_child(cs)
	box_body.mass = 0.5
	box_body.position = Vector3(0, 0.5, 0)
	var mesh := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = Vector3.ONE * 0.1
	mesh.mesh = bm
	box_body.add_child(mesh)
	var fc := FluidCollider3D.new()
	fc.shape = FluidCollider3D.Shape.BOX
	fc.box_size = Vector3.ONE * 0.1
	fc.body = box_body
	box_body.add_child(fc)
	add_child(box_body)


func _unhandled_key_input(event: InputEvent) -> void:
	if not event.pressed:
		return
	var key := (event as InputEventKey).keycode
	match key:
		KEY_1: _scene_glass()
		KEY_2: _scene_dam(FluidSettings.water(), "2: dam break")
		KEY_3: _scene_dam(FluidSettings.slime(), "3: slime")
		KEY_4: _scene_dam(FluidSettings.lava(), "4: lava")
		KEY_5: _scene_dam(FluidSettings.blood(), "5: blood")
		KEY_B: _drop_box()
		KEY_Q:
			if volume != null:
				volume.quality = ((volume.quality + 1) % 4) as FluidVolume3D.Quality
				volume.rebuild()
		KEY_R:
			_scene_glass()


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion and Input.is_mouse_button_pressed(MOUSE_BUTTON_RIGHT):
		yaw -= event.relative.x * 0.005
		pitch = clampf(pitch - event.relative.y * 0.005, -1.4, -0.05)
		_update_camera()
	elif event is InputEventMouseButton and event.pressed:
		if event.button_index == MOUSE_BUTTON_WHEEL_UP:
			distance = maxf(0.6, distance * 0.92)
		elif event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			distance = minf(6.0, distance * 1.08)
		_update_camera()


func _update_camera() -> void:
	var target := Vector3(0, 0.2, 0)
	camera.position = target + Vector3(sin(yaw) * cos(pitch), -sin(pitch), cos(yaw) * cos(pitch)) * distance
	camera.look_at(target)


func _process(_delta: float) -> void:
	if volume != null and volume.solver != null:
		var q: String = ["low", "medium", "high", "ultra"][volume.quality]
		label.text = label.text.get_slice("\n", 0) + "\n1 glass, 2 dam break, 3 slime, 4 lava, 5 blood, B box, Q quality, R restart\n%s solver, quality %s, %d particles, %d fps" % [volume.status, q, volume.solver.spawned_total, Engine.get_frames_per_second()]
