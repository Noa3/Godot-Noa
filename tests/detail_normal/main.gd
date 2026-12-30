extends Node3D

# A square with a coarse bump normal map and a fine detail normal map on top, against a reference that adds the two bump heights.
# Left: reference. Middle: StandardMaterial3D with normal map and detail normal map (detail visible everywhere). Right: base normal map only.
# Prints "DETAIL <setting> rms=<middle to reference> base_only=<right to reference>". Smaller is closer to the reference.
#
# User arguments (after "--"):
#   --out=<file.png>   save a screenshot
#   --frames=<n>       frames to wait (default 15)

var BASE_A := 0.05
const BASE_K := 6.283185307 * 2.0 # two bumps per square
var DETAIL_A := 0.006
const DETAIL_K := 6.283185307 * 12.0

const REFERENCE_SHADER := """
shader_type spatial;
uniform float BA = 0.05;
const float BK = 12.566370614;
uniform float DA = 0.006;
const float DK = 75.398223686;
vec2 hg(vec2 uv, float a, float k) {
	return vec2(a * k * cos(k * uv.x) * sin(k * uv.y), a * k * sin(k * uv.x) * cos(k * uv.y));
}
void fragment() {
	ALBEDO = vec3(0.604); // the same gray as StandardMaterial3D with albedo_color 0.8 (sRGB)
	ROUGHNESS = 0.5;
	vec2 p = vec2(UV.x, -UV.y); // "up" of the tangent space is up in the world, image rows run down
	vec2 g = hg(p, BA, BK) + hg(p, DA, DK);
	vec3 n = normalize(vec3(-g, 1.0));
	NORMAL_MAP = vec3(n.xy * 0.5 + 0.5, 1.0);
	NORMAL_MAP_DEPTH = 1.0;
}
"""

func _bump_map(size: int, a: float, k: float) -> ImageTexture:
	var img := Image.create(size, size, true, Image.FORMAT_RGB8)
	for j in size:
		for i in size:
			var u := (i + 0.5) / size
			var v := -(j + 0.5) / size
			var du := a * k * cos(k * u) * sin(k * v)
			var dv := a * k * sin(k * u) * cos(k * v)
			var n := Vector3(-du, -dv, 1.0).normalized()
			img.set_pixel(i, j, Color(n.x * 0.5 + 0.5, n.y * 0.5 + 0.5, n.z * 0.5 + 0.5))
	img.generate_mipmaps()
	return ImageTexture.create_from_image(img)

func _ready() -> void:
	var out := ""
	var frames := 15
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out = arg.substr(6)
		elif arg == "--detail-only":
			BASE_A = 0.0
		elif arg == "--base-only":
			DETAIL_A = 0.0
		elif arg.begins_with("--frames="):
			frames = int(arg.substr(9))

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
	sun.rotation_degrees = Vector3(-50.0, 30.0, 0.0)
	sun.light_energy = 1.0
	add_child(sun)

	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 1.1
	cam.position = Vector3(0, 0, 6)
	add_child(cam)

	var base_texture := _bump_map(512, BASE_A, BASE_K)
	var detail_texture := _bump_map(1024, DETAIL_A, DETAIL_K)
	var white := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	white.fill(Color(1, 1, 1, 1))

	var ref_material := ShaderMaterial.new()
	var ref_shader := Shader.new()
	ref_shader.code = REFERENCE_SHADER
	ref_material.shader = ref_shader
	ref_material.set_shader_parameter("BA", BASE_A)
	ref_material.set_shader_parameter("DA", DETAIL_A)

	var detail_material := StandardMaterial3D.new()
	detail_material.albedo_color = Color(0.8, 0.8, 0.8)
	detail_material.roughness = 0.5
	detail_material.normal_enabled = true
	detail_material.normal_texture = base_texture
	detail_material.detail_enabled = true
	detail_material.detail_albedo = ImageTexture.create_from_image(white)
	detail_material.detail_normal = detail_texture
	detail_material.detail_blend_mode = BaseMaterial3D.BLEND_MODE_MUL

	var base_material := StandardMaterial3D.new()
	base_material.albedo_color = Color(0.8, 0.8, 0.8)
	base_material.roughness = 0.5
	base_material.normal_enabled = true
	base_material.normal_texture = base_texture

	var quad := QuadMesh.new()
	quad.size = Vector2(1.0, 1.0)
	var materials := [ref_material, detail_material, base_material]
	for i in 3:
		var mi := MeshInstance3D.new()
		mi.mesh = quad
		mi.material_override = materials[i]
		mi.position = Vector3((i - 1) * 1.0, 0, 0)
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
	var base_only := 0.0
	var count := 0
	for y in range(int(h / 2.0 - 0.45 * px), int(h / 2.0 + 0.45 * px)):
		for x in range(int(w / 2.0 - 0.45 * px), int(w / 2.0 + 0.45 * px)):
			var r := img.get_pixel(x - int(px), y).srgb_to_linear()
			var m := img.get_pixel(x, y).srgb_to_linear()
			var b := img.get_pixel(x + int(px), y).srgb_to_linear()
			rms += ((m.r - r.r) * (m.r - r.r) + (m.g - r.g) * (m.g - r.g) + (m.b - r.b) * (m.b - r.b)) / 3.0
			base_only += ((b.r - r.r) * (b.r - r.r) + (b.g - r.g) * (b.g - r.g) + (b.b - r.b) * (b.b - r.b)) / 3.0
			count += 1
	var setting := bool(ProjectSettings.get_setting("rendering/textures/detail_normal/whiteout_blend", false))
	print("DETAIL whiteout=", setting, " rms=%.4f base_only=%.4f" % [sqrt(rms / count), sqrt(base_only / count)])
	get_tree().quit()
