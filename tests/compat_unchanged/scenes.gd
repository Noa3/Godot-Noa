extends SceneTree

# Renders one fixed Compatibility scene, chosen by the user argument (see run.sh). Used to check that scenes
# look the same with two binaries: with rendering/gl_compatibility/hdr_look off nothing may change, except
# for the "spot" scene (spot light shadow bias fix).

var _name := "sky"


func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		_name = a
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	sky.sky_material = ProceduralSkyMaterial.new()
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var cam := Camera3D.new()
	root.add_child(cam)
	cam.position = Vector3(0, 1.2, 5)
	var floor_mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(20, 20)
	floor_mesh.mesh = plane
	var floor_mat := StandardMaterial3D.new()
	floor_mat.albedo_color = Color(0.7, 0.7, 0.72)
	floor_mesh.material_override = floor_mat
	root.add_child(floor_mesh)
	for i in 3:
		var s := MeshInstance3D.new()
		s.mesh = SphereMesh.new()
		var m := StandardMaterial3D.new()
		m.albedo_color = [Color(0.9, 0.2, 0.2), Color(0.95, 0.8, 0.3), Color(0.3, 0.5, 0.9)][i]
		m.metallic = [0.0, 1.0, 0.5][i]
		m.roughness = [0.6, 0.25, 0.4][i]
		s.material_override = m
		s.position = Vector3(i * 2.2 - 2.2, 1.0, 0)
		root.add_child(s)
	match _name:
		"sky":
			pass
		"directional":
			var l := DirectionalLight3D.new()
			l.shadow_enabled = true
			l.rotation_degrees = Vector3(-50, -30, 0)
			root.add_child(l)
		"omni":
			var l := OmniLight3D.new()
			l.shadow_enabled = true
			l.omni_range = 12.0
			l.light_energy = 3.0
			l.position = Vector3(2, 4, 3)
			root.add_child(l)
		"spot":
			var l := SpotLight3D.new()
			l.shadow_enabled = true
			l.spot_range = 20.0
			l.light_energy = 6.0
			root.add_child(l)
			l.look_at_from_position(Vector3(-4, 8, 5), Vector3(0, 1, 0))
		"glow":
			env.glow_enabled = true
			env.glow_intensity = 0.8
			env.glow_hdr_threshold = 0.8
			var l := DirectionalLight3D.new()
			l.light_energy = 2.5
			l.rotation_degrees = Vector3(-40, 30, 0)
			root.add_child(l)
			var e := MeshInstance3D.new()
			e.mesh = SphereMesh.new()
			var em := StandardMaterial3D.new()
			em.emission_enabled = true
			em.emission = Color(1.0, 0.6, 0.2)
			em.emission_energy_multiplier = 6.0
			e.material_override = em
			e.position = Vector3(0, 3, -1)
			root.add_child(e)
		"fog":
			env.fog_enabled = true
			env.fog_density = 0.03
			env.fog_aerial_perspective = 0.6
			env.fog_sky_affect = 0.3
			var l := DirectionalLight3D.new()
			l.rotation_degrees = Vector3(-30, 40, 0)
			root.add_child(l)
		"unshaded_vertex":
			var q := MeshInstance3D.new()
			q.mesh = SphereMesh.new()
			var m2 := StandardMaterial3D.new()
			m2.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
			m2.vertex_color_use_as_albedo = true
			m2.albedo_color = Color(0.3, 0.6, 0.9)
			q.material_override = m2
			q.position = Vector3(0, 3, 0)
			root.add_child(q)
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)


func _process(_delta: float) -> bool:
	return false
