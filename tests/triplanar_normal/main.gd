extends Node3D

# Compares a triplanar normal map on a sphere with a reference that computes the correct bumped normal for the same bumps directly
# (surface gradient of the bump height, blended over the three projections).
# Left: reference shader. Middle: StandardMaterial3D with triplanar normal map. Right: no normal map.
# Prints "TRIPLANAR <setting> rms=<mean difference middle to reference> flat=<difference of the plain sphere to reference>".
# The smaller the number, the closer to the reference. The bumps are the same everywhere (a grid of round bumps).
#
# User arguments (after "--"):
#   --out=<file.png>   save a screenshot
#   --frames=<n>       frames to wait (default 15)
#   --sharp=<f>        blend sharpness (default 1.0)
#   --zoom             bigger spheres
#   --world            world space triplanar (the three spheres then show different parts of the pattern, compare only the numbers of the same run)
#   --flat             a flat square facing the camera instead of spheres (checks the conventions)

var spacing := 2.0
var flat_quad := false
var world := false
var cam_size := 3.2

const BUMP_HEIGHT := 0.04
const BUMP_FREQUENCY := 6.283185307 * 3.0 # three bumps per unit

const REFERENCE_SHADER := """
shader_type spatial;
varying vec3 opos;
varying vec3 onrm;
uniform float sharp = 1.0;
uniform bool world_space = false;
const float A = 0.04;
const float K = 18.849555921;
vec2 hg(vec2 uv) {
	return vec2(A * K * cos(K * uv.x) * sin(K * uv.y), A * K * sin(K * uv.x) * cos(K * uv.y));
}
void vertex() {
	opos = world_space ? (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz : VERTEX;
	onrm = world_space ? normalize(MODEL_NORMAL_MATRIX * NORMAL) : NORMAL;
}
void fragment() {
	ALBEDO = vec3(0.604); // the same gray as StandardMaterial3D with albedo_color 0.8 (sRGB)
	ROUGHNESS = 0.5;
	vec3 n = normalize(onrm);
	vec3 w = pow(abs(n), vec3(sharp));
	w /= dot(w, vec3(1.0));
	// The three projections and their frames (right, up) as the triplanar texture lookup uses them.
	vec2 gx = hg(vec2(-opos.z, opos.y));
	vec2 gy = hg(vec2(opos.x, -opos.z));
	vec2 gz = hg(vec2(opos.x, opos.y));
	vec3 g = w.x * (gx.x * vec3(0.0, 0.0, -1.0) + gx.y * vec3(0.0, 1.0, 0.0))
		+ w.y * (gy.x * vec3(1.0, 0.0, 0.0) + gy.y * vec3(0.0, 0.0, -1.0))
		+ w.z * (gz.x * vec3(1.0, 0.0, 0.0) + gz.y * vec3(0.0, 1.0, 0.0));
	vec3 pn = normalize(n - (g - dot(g, n) * n));
	// Hand the result to the renderer as a normal map, so that it takes the same path as the materials it is compared to.
	vec3 vn = normalize(mat3(VIEW_MATRIX) * (world_space ? pn : MODEL_NORMAL_MATRIX * pn));
	vec3 nv = normalize(NORMAL);
	TANGENT = normalize(abs(nv.x) > abs(nv.z) ? vec3(-nv.y, nv.x, 0.0) : vec3(0.0, -nv.z, nv.y));
	BINORMAL = cross(nv, TANGENT);
	vec2 c = vec2(dot(vn, TANGENT), dot(vn, BINORMAL));
	c *= min(1.0, inversesqrt(max(dot(c, c), 1e-6)));
	NORMAL_MAP = vec3(c * 0.5 + 0.5, 1.0);
	NORMAL_MAP_DEPTH = 1.0;
}
"""

func _bump_normal_map(size: int) -> ImageTexture:
	var img := Image.create(size, size, true, Image.FORMAT_RGB8)
	for j in size:
		for i in size:
			var u := (i + 0.5) / size
			var v := -(j + 0.5) / size # image rows run down, the "up" direction of the tangent space is up
			var du := BUMP_HEIGHT * BUMP_FREQUENCY * cos(BUMP_FREQUENCY * u) * sin(BUMP_FREQUENCY * v)
			var dv := BUMP_HEIGHT * BUMP_FREQUENCY * sin(BUMP_FREQUENCY * u) * cos(BUMP_FREQUENCY * v)
			var n := Vector3(-du, -dv, 1.0).normalized()
			img.set_pixel(i, j, Color(n.x * 0.5 + 0.5, n.y * 0.5 + 0.5, n.z * 0.5 + 0.5))
	img.generate_mipmaps()
	return ImageTexture.create_from_image(img)

func _ready() -> void:
	var out := ""
	var frames := 15
	var sharp := 1.0
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a == "--world":
			world = true
		elif a == "--flat":
			flat_quad = true
		elif a == "--zoom":
			spacing = 1.0
			cam_size = 1.1
		elif a.begins_with("--sharp="):
			sharp = float(a.substr(8))

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 0.2
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-40.0, 35.0, 0.0)
	sun.light_energy = 1.2
	add_child(sun)

	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = cam_size
	cam.position = Vector3(0, 0, 6)
	add_child(cam)

	var mesh: Mesh = SphereMesh.new()
	mesh.radial_segments = 96
	mesh.rings = 48
	if flat_quad:
		mesh = QuadMesh.new()
		mesh.size = Vector2(1.0, 1.0)

	var ref_material := ShaderMaterial.new()
	var ref_shader := Shader.new()
	ref_shader.code = REFERENCE_SHADER
	ref_material.shader = ref_shader
	ref_material.set_shader_parameter("sharp", sharp)
	ref_material.set_shader_parameter("world_space", world)

	var tri_material := StandardMaterial3D.new()
	tri_material.albedo_color = Color(0.8, 0.8, 0.8)
	tri_material.roughness = 0.5
	tri_material.normal_enabled = true
	tri_material.normal_texture = _bump_normal_map(256)
	tri_material.uv1_triplanar = true
	tri_material.uv1_triplanar_sharpness = sharp
	tri_material.uv1_world_triplanar = world

	var plain_material := StandardMaterial3D.new()
	plain_material.albedo_color = Color(0.8, 0.8, 0.8)
	plain_material.roughness = 0.5

	var materials := [ref_material, tri_material, plain_material]
	for i in 3:
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.material_override = materials[i]
		mi.position = Vector3((i - 1) * spacing, 0, 0)
		add_child(mi)

	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	if out != "":
		img.save_png(out)
	var w := img.get_width()
	var h := img.get_height()
	var px := h / cam.size
	var rms := 0.0
	var flat := 0.0
	var count := 0
	for y in range(int(h / 2.0 - 0.5 * px), int(h / 2.0 + 0.5 * px)):
		for x in range(int(w / 2.0 - 0.5 * px), int(w / 2.0 + 0.5 * px)):
			var dx := x - w / 2.0
			var dy := y - h / 2.0
			if dx * dx + dy * dy > 0.48 * 0.48 * px * px:
				continue
			var r := img.get_pixel(x - int(spacing * px), y).srgb_to_linear()
			var m := img.get_pixel(x, y).srgb_to_linear()
			var p := img.get_pixel(x + int(spacing * px), y).srgb_to_linear()
			rms += ((m.r - r.r) * (m.r - r.r) + (m.g - r.g) * (m.g - r.g) + (m.b - r.b) * (m.b - r.b)) / 3.0
			flat += ((p.r - r.r) * (p.r - r.r) + (p.g - r.g) * (p.g - r.g) + (p.b - r.b) * (p.b - r.b)) / 3.0
			count += 1
	var setting := bool(ProjectSettings.get_setting("rendering/textures/triplanar/whiteout_normal_blend", false))
	print("TRIPLANAR whiteout=", setting, " sharp=", sharp, " rms=%.4f flat=%.4f" % [sqrt(rms / count), sqrt(flat / count)])
	get_tree().quit()
