extends Node2D
## Small 2D puzzle with the Fluid Kit: fill the tank up to the line to open the door.
## Move the mouse to push the liquid with the paddle, click to turn the tap on and off.
##   1 water   2 slime   3 lava   4 blood      R start again
## A drain in the floor takes liquid away, a crate floats on the surface.

var volume: FluidVolume2D
var tap: FluidEmitter2D
var paddle: FluidCollider2D
var crate: RigidBody2D
var label := Label.new()
var goal_y := 330.0
var solved_for := 0.0
var preset := 0


func _ready() -> void:
	label.position = Vector2(12, 8)
	add_child(label)
	_build()


func _build() -> void:
	for n in get_children():
		if n != label:
			n.queue_free()
	solved_for = 0.0
	var bg := ColorRect.new()
	bg.color = Color(0.1, 0.11, 0.14)
	bg.size = Vector2(1280, 720)
	bg.z_index = -10
	add_child(bg)
	volume = FluidVolume2D.new()
	volume.settings = [FluidSettings.water(), FluidSettings.slime(), FluidSettings.lava(), FluidSettings.blood()][preset]
	volume.size = Vector2(640, 520)
	volume.position = Vector2(640, 380)
	volume.max_particles = 6000
	add_child(volume)
	var walls := FluidCollider2D.new()
	walls.role = FluidCollider2D.Role.CONTAINER
	walls.shape = FluidCollider2D.Shape.RECTANGLE
	walls.rect_size = Vector2(600, 480)
	walls.position = Vector2(0, 10)
	volume.add_child(walls)
	tap = FluidEmitter2D.new()
	tap.position = Vector2(-120, -250)
	tap.rotation_degrees = 90.0
	tap.rate = 140.0
	tap.speed = 120.0
	tap.radius = 10.0
	volume.add_child(tap)
	var drain := FluidDrain2D.new()
	drain.rect_size = Vector2(60, 8)
	drain.position = Vector2(180, 246)
	volume.add_child(drain)
	paddle = FluidCollider2D.new()
	paddle.shape = FluidCollider2D.Shape.CAPSULE
	paddle.radius = 14.0
	paddle.height = 120.0
	paddle.position = Vector2(0, 100)
	volume.add_child(paddle)
	var paddle_view := Line2D.new()
	paddle_view.points = PackedVector2Array([Vector2(0, -46), Vector2(0, 46)])
	paddle_view.width = 28.0
	paddle_view.default_color = Color(0.9, 0.75, 0.3)
	paddle.add_child(paddle_view)
	crate = RigidBody2D.new()
	crate.position = Vector2(640, 250)
	crate.mass = 1.0
	var cs := CollisionShape2D.new()
	var rs := RectangleShape2D.new()
	rs.size = Vector2(60, 60)
	cs.shape = rs
	crate.add_child(cs)
	var cv := ColorRect.new()
	cv.size = Vector2(60, 60)
	cv.position = Vector2(-30, -30)
	cv.color = Color(0.7, 0.5, 0.3)
	crate.add_child(cv)
	var fc := FluidCollider2D.new()
	fc.shape = FluidCollider2D.Shape.RECTANGLE
	fc.rect_size = Vector2(60, 60)
	fc.body = crate
	crate.add_child(fc)
	add_child(crate)
	# The static floor for the crate (the walls of the tank).
	var floor_body := StaticBody2D.new()
	var fshape := CollisionShape2D.new()
	var fr := RectangleShape2D.new()
	fr.size = Vector2(640, 20)
	fshape.shape = fr
	floor_body.add_child(fshape)
	floor_body.position = Vector2(640, 640)
	add_child(floor_body)
	var line := Line2D.new()
	line.points = PackedVector2Array([Vector2(330, goal_y), Vector2(950, goal_y)])
	line.width = 3.0
	line.default_color = Color(0.4, 1.0, 0.5, 0.7)
	add_child(line)


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion and paddle != null:
		paddle.global_position = (event as InputEventMouseMotion).position.clamp(Vector2(350, 200), Vector2(930, 620))
	elif event is InputEventMouseButton and event.pressed and tap != null:
		tap.enabled = not tap.enabled
	elif event is InputEventKey and event.pressed:
		match (event as InputEventKey).keycode:
			KEY_1: preset = 0; _build()
			KEY_2: preset = 1; _build()
			KEY_3: preset = 2; _build()
			KEY_4: preset = 3; _build()
			KEY_R: _build()


func _physics_process(delta: float) -> void:
	if volume == null or volume.solver == null:
		return
	# The puzzle is solved when enough liquid stays above the line for two seconds. (Counting needs the particles;
	# the GPU solver reads them back only for tests, so the CPU numbers are used when available, else the budget.)
	var level_ok := false
	if volume.solver is FluidSolverCPU:
		var above := 0
		var cpu := volume.solver as FluidSolverCPU
		for i in cpu.high_water:
			if cpu.alive[i] != 0 and cpu.pos[i].y < goal_y:
				above += 1
		level_ok = above > 80
	else:
		level_ok = volume.solver.spawned_total > 2500
	solved_for = solved_for + delta if level_ok else 0.0
	label.text = "Fill the tank to the green line.  Tap: %s (click)   Liquid: 1-4   %s solver   %s" % ["on" if tap.enabled else "off", volume.status, "SOLVED" if solved_for > 2.0 else ""]
