extends RefCounted
## Sand and dust: head spray, a dust wake along the body, landing bursts and
## wind-blown sand that surrounds the camera.

static var _sprite: ImageTexture
static var _mats := {}
static var _inited := false

static var spray_proc: ParticleProcessMaterial
static var wake_proc: ParticleProcessMaterial
static var burst_proc: ParticleProcessMaterial
static var wind_proc: ParticleProcessMaterial
static var quad_soft: QuadMesh
static var quad_wake: QuadMesh
static var quad_streak: QuadMesh


static func _ramp(c0: Color, c1: Color, peak_at: float, peak_a: float) -> GradientTexture1D:
	var g := Gradient.new()
	g.set_color(0, Color(c0.r, c0.g, c0.b, 0.0))
	g.add_point(peak_at, Color(c0.r, c0.g, c0.b, peak_a))
	g.set_color(g.get_point_count() - 1, Color(c1.r, c1.g, c1.b, 0.0))
	var t := GradientTexture1D.new()
	t.gradient = g
	return t


static func _curve(a: float, b: float) -> CurveTexture:
	var c := Curve.new()
	c.add_point(Vector2(0, a))
	c.add_point(Vector2(1, b))
	var t := CurveTexture.new()
	t.curve = c
	return t


static func _quad(tex: Texture2D, size: Vector2, additive: bool) -> QuadMesh:
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	if additive:
		mat.blend_mode = BaseMaterial3D.BLEND_MODE_ADD
	mat.vertex_color_use_as_albedo = true
	mat.albedo_texture = tex
	mat.billboard_mode = BaseMaterial3D.BILLBOARD_PARTICLES
	mat.billboard_keep_scale = true
	mat.disable_receive_shadows = true
	mat.disable_fog = false
	var q := QuadMesh.new()
	q.size = size
	q.material = mat
	return q


## A dust puff: soft round falloff broken up by noise so it does not look like a bokeh disc.
static func _make_puff() -> ImageTexture:
	var fn := FastNoiseLite.new()
	fn.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
	fn.frequency = 0.045
	fn.fractal_octaves = 3
	fn.seed = 5
	var n := fn.get_image(64, 64)
	var im := Image.create(64, 64, false, Image.FORMAT_RGBA8)
	for y in 64:
		for x in 64:
			var dx := (x - 31.5) / 32.0
			var dy := (y - 31.5) / 32.0
			var d := sqrt(dx * dx + dy * dy)
			var fall := clampf(1.0 - d, 0.0, 1.0)
			fall = fall * fall * (3.0 - 2.0 * fall)
			var nv := n.get_pixel(x, y).r
			var a := clampf(fall * (0.35 + 1.3 * nv), 0.0, 1.0)
			im.set_pixel(x, y, Color(1, 1, 1, a))
	return ImageTexture.create_from_image(im)


static func _setup() -> void:
	if _inited:
		return
	_inited = true
	_sprite = _make_puff()
	quad_soft = _quad(_sprite, Vector2(1, 1), false)
	quad_wake = _quad(_sprite, Vector2(1, 1), false)
	quad_streak = _quad(_sprite, Vector2(0.35, 0.35), false)

	# spray thrown up by the head
	spray_proc = ParticleProcessMaterial.new()
	spray_proc.direction = Vector3(0, 1, 0.9)
	spray_proc.spread = 42.0
	spray_proc.initial_velocity_min = 4.0
	spray_proc.initial_velocity_max = 13.0
	spray_proc.gravity = Vector3(0, -4.0, 0)
	spray_proc.damping_min = 0.4
	spray_proc.damping_max = 1.2
	spray_proc.angle_min = -180.0
	spray_proc.angle_max = 180.0
	spray_proc.scale_min = 1.8
	spray_proc.scale_max = 4.6
	spray_proc.scale_curve = _curve(0.4, 1.0)
	spray_proc.color_ramp = _ramp(Color(0.9, 0.74, 0.54), Color(0.84, 0.66, 0.46), 0.12, 0.75)
	spray_proc.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_SPHERE
	spray_proc.emission_sphere_radius = 1.6

	# slow dust that hangs behind the worm and marks its path
	wake_proc = ParticleProcessMaterial.new()
	wake_proc.direction = Vector3(0, 1, 0.4)
	wake_proc.spread = 70.0
	wake_proc.initial_velocity_min = 0.6
	wake_proc.initial_velocity_max = 3.2
	wake_proc.gravity = Vector3(0.8, 0.5, 0.5)
	wake_proc.damping_min = 0.5
	wake_proc.damping_max = 1.0
	wake_proc.angle_min = -180.0
	wake_proc.angle_max = 180.0
	wake_proc.scale_min = 3.0
	wake_proc.scale_max = 8.0
	wake_proc.scale_curve = _curve(0.5, 1.3)
	wake_proc.color_ramp = _ramp(Color(0.86, 0.7, 0.52), Color(0.8, 0.64, 0.46), 0.2, 0.55)
	wake_proc.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_BOX
	wake_proc.emission_box_extents = Vector3(1.8, 0.3, 4.0)

	# landing burst
	burst_proc = ParticleProcessMaterial.new()
	burst_proc.direction = Vector3(0, 1, 0)
	burst_proc.spread = 65.0
	burst_proc.initial_velocity_min = 5.0
	burst_proc.initial_velocity_max = 17.0
	burst_proc.gravity = Vector3(0, -11.0, 0)
	burst_proc.damping_min = 0.8
	burst_proc.damping_max = 1.8
	burst_proc.angle_min = -180.0
	burst_proc.angle_max = 180.0
	burst_proc.scale_min = 1.6
	burst_proc.scale_max = 5.2
	burst_proc.scale_curve = _curve(0.5, 1.4)
	burst_proc.color_ramp = _ramp(Color(1.0, 0.82, 0.56), Color(0.9, 0.7, 0.46), 0.1, 0.8)
	burst_proc.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_SPHERE
	burst_proc.emission_sphere_radius = 3.0

	# wind-blown sand streaks around the camera
	wind_proc = ParticleProcessMaterial.new()
	wind_proc.direction = Vector3(0.82, 0.04, 0.57)
	wind_proc.spread = 6.0
	wind_proc.initial_velocity_min = 14.0
	wind_proc.initial_velocity_max = 28.0
	wind_proc.gravity = Vector3(0, -0.2, 0)
	wind_proc.scale_min = 0.25
	wind_proc.scale_max = 0.8
	wind_proc.color_ramp = _ramp(Color(1.0, 0.88, 0.66), Color(1.0, 0.85, 0.6), 0.2, 0.55)
	wind_proc.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_BOX
	wind_proc.emission_box_extents = Vector3(70, 5, 70)


static func _node(amount: int, life: float, mesh: Mesh, proc: ParticleProcessMaterial, aabb: AABB) -> GPUParticles3D:
	_setup()
	var p := GPUParticles3D.new()
	p.amount = amount
	p.lifetime = life
	p.local_coords = false
	p.draw_pass_1 = mesh
	p.process_material = proc
	p.emitting = false
	p.visibility_aabb = aabb
	p.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	return p


static func make_dust(amount: int) -> GPUParticles3D:
	_setup()
	return _node(amount, 1.2, quad_soft, spray_proc, AABB(Vector3(-40, -10, -40), Vector3(80, 40, 80)))


static func make_wake(amount: int) -> GPUParticles3D:
	_setup()
	return _node(amount, 3.6, quad_wake, wake_proc, AABB(Vector3(-60, -10, -60), Vector3(120, 40, 120)))


static func make_burst() -> GPUParticles3D:
	_setup()
	var p := _node(46, 1.5, quad_soft, burst_proc, AABB(Vector3(-50, -10, -50), Vector3(100, 50, 100)))
	p.one_shot = true
	p.explosiveness = 0.92
	return p


static func make_wind(amount: int) -> GPUParticles3D:
	_setup()
	var p := _node(amount, 4.0, quad_streak, wind_proc, AABB(Vector3(-120, -10, -120), Vector3(240, 40, 240)))
	p.preprocess = 4.0
	p.emitting = true
	return p
