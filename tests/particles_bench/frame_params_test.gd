# Checks that particles still see their attractors and colliders. The frame parameters are uploaded as a prefix
# (header, then only the attractors and colliders in use), so a wrong size would show up here.
#   godot --path tests/particles_bench res://frame_params_test.tscn
extends Node3D

var failed := false

func _check(ok: bool, text: String) -> void:
	print(("PASS  " if ok else "FAIL  "), text)
	if not ok:
		failed = true

func _make(pos: Vector3, layer: int, gravity: Vector3, speed: float) -> GPUParticles3D:
	var p := GPUParticles3D.new()
	p.amount = 400
	p.lifetime = 3.0
	p.layers = layer
	var m := ParticleProcessMaterial.new()
	m.gravity = gravity
	m.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_SPHERE
	m.emission_sphere_radius = 1.5
	m.initial_velocity_min = speed
	m.initial_velocity_max = speed
	m.spread = 180.0
	m.collision_mode = ParticleProcessMaterial.COLLISION_RIGID
	m.collision_bounce = 0.0
	m.collision_friction = 1.0
	p.process_material = m
	var mesh := QuadMesh.new()
	mesh.size = Vector2(0.05, 0.05)
	p.draw_pass_1 = mesh
	p.visibility_aabb = AABB(Vector3(-30, -30, -30), Vector3(60, 60, 60))
	p.position = pos
	p.fixed_fps = 60
	add_child(p)
	return p

func _ready() -> void:
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 12)
	add_child(cam)

	# 1. Collision: particles fall on a floor at y = -1 and must not go through it.
	var floor_col := GPUParticlesCollisionBox3D.new()
	floor_col.size = Vector3(40, 0.4, 40)
	floor_col.position = Vector3(0, -1.2, 0)
	add_child(floor_col)
	var falling := _make(Vector3(0, 2, 0), 1, Vector3(0, -9.8, 0), 1.0)

	# 2. Attractor on layer 2 only: pulls the particles of one system together, the other stays loose.
	var attr := GPUParticlesAttractorSphere3D.new()
	attr.radius = 20.0
	attr.strength = 14.0
	attr.attenuation = 0.0
	attr.cull_mask = 2
	attr.position = Vector3(30, 30, 0)
	add_child(attr)
	var pulled := _make(Vector3(30, 30, 0), 2, Vector3.ZERO, 3.0)
	var loose := _make(Vector3(-30, 30, 0), 4, Vector3.ZERO, 3.0)

	for i in 240:
		await get_tree().process_frame
	await get_tree().create_timer(2.5).timeout

	var a := falling.capture_aabb()
	# capture_aabb() is in the node's own space. The floor box spans y -1.4 to -1.0; without the collider the
	# particles would fall tens of meters.
	var lowest := a.position.y + falling.position.y
	_check(a.size.y > 0.0 and lowest > -1.35, "collider: lowest particle %.2f stays in the floor box (-1.4 to -1.0)" % lowest)
	var ap := pulled.capture_aabb()
	var al := loose.capture_aabb()
	_check(ap.size.length() > 0.0 and ap.size.length() < al.size.length() * 0.6, "attractor: pulled system %.2f is tighter than the loose one %.2f" % [ap.size.length(), al.size.length()])
	print("RESULT ", "FAIL" if failed else "PASS")
	get_tree().quit(1 if failed else 0)
