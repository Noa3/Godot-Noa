extends RefCounted
## Sand spray kicked up by a worm's head.

static var _mesh: QuadMesh
static var _proc: ParticleProcessMaterial


static func _setup() -> void:
	if _mesh != null:
		return
	var grad := Gradient.new()
	grad.set_color(0, Color(1, 1, 1, 1))
	grad.set_color(1, Color(1, 1, 1, 0))
	var tex := GradientTexture2D.new()
	tex.gradient = grad
	tex.fill = GradientTexture2D.FILL_RADIAL
	tex.fill_from = Vector2(0.5, 0.5)
	tex.fill_to = Vector2(1.0, 0.5)
	tex.width = 64
	tex.height = 64
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	mat.vertex_color_use_as_albedo = true
	mat.albedo_texture = tex
	mat.billboard_mode = BaseMaterial3D.BILLBOARD_PARTICLES
	mat.billboard_keep_scale = true
	mat.no_depth_test = false
	mat.disable_receive_shadows = true
	_mesh = QuadMesh.new()
	_mesh.size = Vector2(1, 1)
	_mesh.material = mat

	var ramp := Gradient.new()
	ramp.set_color(0, Color(0.95, 0.76, 0.5, 0.0))
	ramp.add_point(0.12, Color(0.95, 0.76, 0.5, 0.55))
	ramp.set_color(ramp.get_point_count() - 1, Color(0.9, 0.7, 0.46, 0.0))
	var ramp_tex := GradientTexture1D.new()
	ramp_tex.gradient = ramp
	var curve := Curve.new()
	curve.add_point(Vector2(0, 0.35))
	curve.add_point(Vector2(1, 1.0))
	var curve_tex := CurveTexture.new()
	curve_tex.curve = curve
	_proc = ParticleProcessMaterial.new()
	_proc.direction = Vector3(0, 1, 0.9)
	_proc.spread = 38.0
	_proc.initial_velocity_min = 3.0
	_proc.initial_velocity_max = 9.0
	_proc.gravity = Vector3(0, -2.5, 0)
	_proc.damping_min = 0.6
	_proc.damping_max = 1.4
	_proc.scale_min = 1.6
	_proc.scale_max = 4.2
	_proc.scale_curve = curve_tex
	_proc.color_ramp = ramp_tex
	_proc.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_SPHERE
	_proc.emission_sphere_radius = 1.4


static func make_dust(amount: int) -> GPUParticles3D:
	_setup()
	var p := GPUParticles3D.new()
	p.amount = amount
	p.lifetime = 1.3
	p.local_coords = false
	p.draw_pass_1 = _mesh
	p.process_material = _proc
	p.emitting = false
	p.visibility_aabb = AABB(Vector3(-40, -10, -40), Vector3(80, 40, 80))
	p.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	return p
