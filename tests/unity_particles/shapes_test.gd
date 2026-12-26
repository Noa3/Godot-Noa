extends Node3D
# Renders each new Unity-style emission shape from the side and saves a montage.
# Run: xvfb-run godot --rendering-driver vulkan --path tests/unity_particles -- --out=/tmp/shapes.png
# Needs a window system and a Vulkan driver (lavapipe is enough).

const SHAPES := [
	["Cone 25", ParticleProcessMaterial.EMISSION_SHAPE_CONE],
	["Cone volume", ParticleProcessMaterial.EMISSION_SHAPE_CONE],
	["Hemisphere", ParticleProcessMaterial.EMISSION_SHAPE_HEMISPHERE],
	["Circle", ParticleProcessMaterial.EMISSION_SHAPE_CIRCLE],
	["Edge", ParticleProcessMaterial.EMISSION_SHAPE_EDGE],
	["Rectangle", ParticleProcessMaterial.EMISSION_SHAPE_RECTANGLE],
	["Sphere", ParticleProcessMaterial.EMISSION_SHAPE_SPHERE],
	["Box", ParticleProcessMaterial.EMISSION_SHAPE_BOX],
]

var out_path := "/tmp/unity_particles_shapes.png"

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out_path = a.substr(6)
	get_window().size = Vector2i(1280, 640)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.08, 0.08, 0.1)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 20.0
	cam.position = Vector3(0, 0, 10)
	add_child(cam)
	for i in SHAPES.size():
		var col := i % 4
		var row := i / 4
		var p := _make_system(SHAPES[i][0], SHAPES[i][1])
		# The shapes look along -Z. Turn them up (-Z -> +Y) like Unity's default (-90, 0, 0).
		p.rotation_degrees = Vector3(90, 0, 0)
		p.position = Vector3(-10.5 + col * 7.0, -1.0 - row * 7.5, 0)
		add_child(p)
	await get_tree().create_timer(2.5).timeout
	await RenderingServer.frame_post_draw
	get_viewport().get_texture().get_image().save_png(out_path)
	print("saved ", out_path)
	get_tree().quit()

func _make_system(label_text: String, shape: int) -> GPUParticles3D:
	var m := ParticleProcessMaterial.new()
	m.emission_shape = shape
	m.particle_flag_direction_from_shape = true
	m.initial_velocity_min = 3.0
	m.initial_velocity_max = 3.0
	m.gravity = Vector3.ZERO
	m.scale_min = 0.6
	m.scale_max = 0.6
	match label_text:
		"Cone 25":
			m.emission_cone_angle = 25.0
			m.emission_cone_length = 0.0
			m.emission_shape_radius = 1.0
		"Cone volume":
			m.emission_cone_angle = 25.0
			m.emission_cone_length = 2.0
			m.emission_shape_radius = 0.5
		"Hemisphere":
			m.emission_sphere_radius = 1.0
		"Circle":
			m.emission_shape_radius = 1.0
		"Edge":
			m.emission_shape_radius = 1.0
		"Rectangle":
			m.emission_box_extents = Vector3(1.0, 0.5, 0.0)
		"Sphere":
			m.emission_sphere_radius = 0.5
		"Box":
			m.emission_box_extents = Vector3(0.5, 0.5, 0.5)
	var mesh := QuadMesh.new()
	mesh.size = Vector2(0.18, 0.18)
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color = Color(1.0, 0.85, 0.3)
	mat.billboard_mode = BaseMaterial3D.BILLBOARD_ENABLED
	mesh.material = mat
	var g := GPUParticles3D.new()
	g.process_material = m
	g.draw_pass_1 = mesh
	g.amount = 400
	g.lifetime = 1.2
	g.preprocess = 2.0
	g.randomness = 0.0
	g.fixed_fps = 0
	g.visibility_aabb = AABB(Vector3(-10, -10, -10), Vector3(20, 20, 20))
	var l := Label3D.new()
	l.text = label_text
	l.pixel_size = 0.01
	l.font_size = 48
	l.position = Vector3(0, 0, 0)
	l.rotation_degrees = Vector3(-90, 0, 0)
	g.add_child(l)
	return g
