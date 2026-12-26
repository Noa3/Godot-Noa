extends SceneTree
# Builds res://level.tscn: a handful of meshes with different shaders, a light and a particle system.
# Run: godot --headless --path . --script make_fixtures.gd (a Vulkan build is needed only for the real test, not here).

const SHADER_TEMPLATE := """
shader_type spatial;
%s
uniform vec4 tint : source_color = vec4(%f, %f, %f, 1.0);
uniform sampler2D noise_tex : source_color, hint_default_white;
float hash(vec3 p) { return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453); }
void vertex() {
	%s
}
void fragment() {
	float n = 0.0;
	for (int i = 0; i < %d; i++) {
		n += hash(vec3(UV * float(i + 1), float(i))) / float(%d);
	}
	ALBEDO = tint.rgb * (0.5 + 0.5 * n) * texture(noise_tex, UV).rgb;
	ROUGHNESS = 0.3 + 0.4 * n;
	%s
}
"""

func _initialize() -> void:
	var root := Node3D.new()
	root.name = "Level"
	var meshes := [SphereMesh.new(), BoxMesh.new(), CapsuleMesh.new(), TorusMesh.new(), PrismMesh.new(), CylinderMesh.new()]
	var variants := [
		["", "", "METALLIC = 0.8;"],
		["render_mode cull_disabled;", "VERTEX.y += sin(TIME + VERTEX.x) * 0.05;", "RIM = 0.5;"],
		["render_mode blend_add, depth_draw_never;", "", "ALPHA = 0.5;"],
		["render_mode unshaded;", "", ""],
		["render_mode specular_toon;", "", "SSS_STRENGTH = 0.3;"],
		["", "VERTEX += NORMAL * 0.02;", "CLEARCOAT = 0.7; CLEARCOAT_ROUGHNESS = 0.2;"],
	]
	for i in 12:
		var v: Array = variants[i % variants.size()]
		var shader := Shader.new()
		shader.code = SHADER_TEMPLATE % [v[0], randf(), randf(), randf(), v[1], 8 + i * 4, 8 + i * 4, v[2]]
		var mat := ShaderMaterial.new()
		mat.shader = shader
		var mi := MeshInstance3D.new()
		mi.mesh = meshes[i % meshes.size()].duplicate()
		mi.material_override = mat
		mi.name = "Mesh%d" % i
		mi.position = Vector3((i % 4) * 2.0 - 3.0, floorf(i / 4.0) * 2.0 - 2.0, -8)
		root.add_child(mi)
		mi.owner = root
	for i in 4:
		var m := StandardMaterial3D.new()
		m.albedo_color = Color.from_hsv(i * 0.25, 0.6, 0.9)
		match i:
			0: m.rim_enabled = true
			1: m.clearcoat_enabled = true
			2:
				m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
				m.albedo_color.a = 0.5
			3: m.anisotropy_enabled = true
		var mi := MeshInstance3D.new()
		mi.mesh = SphereMesh.new()
		mi.material_override = m
		mi.position = Vector3(i * 1.5 - 2.25, 3, -8)
		root.add_child(mi)
		mi.owner = root
	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.rotation_degrees = Vector3(-45, 30, 0)
	root.add_child(sun)
	sun.owner = root
	var omni := OmniLight3D.new()
	omni.shadow_enabled = true
	omni.position = Vector3(0, 2, -5)
	root.add_child(omni)
	omni.owner = root
	var particles := GPUParticles3D.new()
	var pm := ParticleProcessMaterial.new()
	pm.gravity = Vector3(0, 1, 0)
	particles.process_material = pm
	particles.draw_pass_1 = QuadMesh.new()
	particles.amount = 16
	particles.position = Vector3(0, -3, -8)
	root.add_child(particles)
	particles.owner = root
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.glow_enabled = true
	env.ssao_enabled = true
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	we.environment = env
	root.add_child(we)
	we.owner = root
	var cam := Camera3D.new()
	cam.current = true
	root.add_child(cam)
	cam.owner = root
	var packed := PackedScene.new()
	packed.pack(root)
	print("saved: ", ResourceSaver.save(packed, "res://level.tscn"))
	quit()
