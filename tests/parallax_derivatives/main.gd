extends Node3D
# Parallax derivative test: does the height-map loop of StandardMaterial3D show seams or flicker where the
# texture derivatives jump? Renders the stock material and a copy of its generated shader in which every
# texture read uses the derivatives of the UV before the offset (textureGrad), then compares.
# Options: --dump (print the generated shader)  --tilt=<degrees from the normal, default 72>  --scale=<heightmap_scale>
# --deep=0|1  --out=<prefix for PNG files>  --frames=<n>

const N := 512

func _brick_height() -> Image:
	# Sharp edged bricks: mortar lines low, brick faces raised by a random amount per brick.
	var img := Image.create(N, N, true, Image.FORMAT_RGBA8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var rows := 8
	var cols := 4
	var levels := []
	for r in rows:
		for c in cols + 1:
			levels.append(rng.randf_range(0.55, 1.0))
	for y in N:
		var r := int(y * rows / N)
		var ry := float(y * rows) / N - r
		for x in N:
			var xx := float(x * cols) / N + (0.5 if r % 2 == 1 else 0.0)
			var c := int(floor(xx))
			var rx := xx - c
			var h := 0.0
			if ry > 0.12 and rx > 0.06:
				h = levels[r * (cols + 1) + (c % (cols + 1))]
			img.set_pixel(x, y, Color(h, h, h, 1.0))
	img.generate_mipmaps()
	return img

var check_shift := 3

func _albedo() -> Image:
	# Fine checker with brick tint, so that a wrong mip level shows as gray or as aliasing.
	var img := Image.create(N, N, true, Image.FORMAT_RGBA8)
	for y in N:
		for x in N:
			var ch := ((x >> check_shift) + (y >> check_shift)) & 1
			var v := 0.15 + 0.7 * ch
			img.set_pixel(x, y, Color(v, v * 0.8, v * 0.6, 1.0))
	img.generate_mipmaps()
	return img

func _set_params(sm: ShaderMaterial, mat: StandardMaterial3D, hscale: float) -> void:
	sm.set_shader_parameter("texture_albedo", mat.albedo_texture)
	sm.set_shader_parameter("texture_heightmap", mat.heightmap_texture)
	sm.set_shader_parameter("heightmap_scale", hscale)
	sm.set_shader_parameter("heightmap_min_layers", 8)
	sm.set_shader_parameter("heightmap_max_layers", 32)
	sm.set_shader_parameter("heightmap_flip", Vector2(1, 1))
	sm.set_shader_parameter("uv1_scale", Vector3(3, 3, 1))

# Unshaded copy of what BaseMaterial3D generates for a height map (scene/resources/material.cpp). With
# grad = true every texture read uses the derivatives of the UV before the offset.
func _shader(grad: bool, deep: bool) -> String:
	var hs := "textureGrad(texture_heightmap, %s, gdx, gdy)" if grad else "texture(texture_heightmap, %s)"
	var code := """shader_type spatial;
render_mode unshaded;
uniform sampler2D texture_albedo : source_color, filter_linear_mipmap;
uniform sampler2D texture_heightmap : hint_default_black, filter_linear_mipmap;
uniform float heightmap_scale;
uniform int heightmap_min_layers;
uniform int heightmap_max_layers;
uniform vec2 heightmap_flip;
uniform vec3 uv1_scale;
void fragment() {
	vec2 base_uv = UV * uv1_scale.xy;
	vec2 gdx = dFdx(base_uv);
	vec2 gdy = dFdy(base_uv);
	{
		vec3 view_dir = normalize(normalize(-VERTEX) * mat3(TANGENT * heightmap_flip.x, -BINORMAL * heightmap_flip.y, NORMAL));
"""
	if deep:
		code += """		float num_layers = mix(float(heightmap_max_layers), float(heightmap_min_layers), abs(dot(vec3(0.0, 0.0, 1.0), view_dir)));
		float layer_depth = 1.0 / num_layers;
		vec2 p = view_dir.xy * heightmap_scale * 0.01;
		vec2 delta = p / num_layers;
		vec2 ofs = base_uv;
		float depth = 1.0 - %s.r;
		float current_depth = 0.0;
		while (current_depth < depth) {
			ofs -= delta;
			depth = 1.0 - %s.r;
			current_depth += layer_depth;
		}
		vec2 prev_ofs = ofs + delta;
		float after_depth = depth - current_depth;
		float before_depth = (1.0 - %s.r) - current_depth + layer_depth;
		float weight = after_depth / (after_depth - before_depth);
		ofs = mix(ofs, prev_ofs, weight);
""" % [hs % "ofs", hs % "ofs", hs % "prev_ofs"]
	else:
		code += """		float depth = 1.0 - %s.r;
		vec2 ofs = base_uv - view_dir.xy * depth * heightmap_scale * 0.01;
""" % (hs % "base_uv")
	code += """		base_uv = ofs;
	}
	ALBEDO = %s.rgb;
}
""" % ("textureGrad(texture_albedo, base_uv, gdx, gdy)" if grad else "texture(texture_albedo, base_uv)")
	return code

func _shot(vp: SubViewport, frames: int, path: String) -> Image:
	for i in frames:
		await get_tree().process_frame
	var img := vp.get_texture().get_image()
	img.save_png(path)
	return img

func _ready() -> void:
	var tilt := 72.0
	var hscale := 6.0
	var deep := true
	var out := "/tmp/parallax"
	var dump := false
	var frames := 4
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--tilt="):
			tilt = float(a.substr(7))
		elif a.begins_with("--scale="):
			hscale = float(a.substr(8))
		elif a.begins_with("--deep="):
			deep = a.substr(7) == "1"
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--check="):
			check_shift = int(a.substr(8))
		elif a == "--dump":
			dump = true
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
	var vp := SubViewport.new()
	vp.size = Vector2i(800, 600)
	vp.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(vp)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.3, 0.3, 0.35)
	var cam := Camera3D.new()
	cam.environment = env
	vp.add_child(cam)
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_texture = ImageTexture.create_from_image(_albedo())
	mat.heightmap_enabled = true
	mat.heightmap_texture = ImageTexture.create_from_image(_brick_height())
	mat.heightmap_scale = hscale
	mat.heightmap_deep_parallax = deep
	mat.heightmap_min_layers = 8
	mat.heightmap_max_layers = 32
	mat.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS
	mat.uv1_scale = Vector3(3, 3, 1)
	var plane := PlaneMesh.new()
	plane.size = Vector2(4, 4)
	var mi := MeshInstance3D.new()
	mi.mesh = plane
	mi.material_override = mat
	vp.add_child(mi)
	var d := 3.2
	cam.position = Vector3(0, d * cos(deg_to_rad(tilt)), d * sin(deg_to_rad(tilt)))
	cam.look_at(Vector3(0, 0, 0.3))
	var stock: Image = await _shot(vp, frames, out + "_stock.png")
	if dump:
		print(_shader(true, deep))
	var plain := ShaderMaterial.new()
	plain.shader = Shader.new()
	plain.shader.code = _shader(false, deep)
	_set_params(plain, mat, hscale)
	mi.material_override = plain
	var replica: Image = await _shot(vp, frames, out + "_replica.png")
	var gm := ShaderMaterial.new()
	gm.shader = Shader.new()
	gm.shader.code = _shader(true, deep)
	_set_params(gm, mat, hscale)
	mi.material_override = gm
	var grad: Image = await _shot(vp, frames, out + "_grad.png")
	# Reference: the stock shader at 4 x 4 samples per pixel, averaged (brute-force supersampling).
	vp.size = Vector2i(3200, 2400)
	mi.material_override = plain
	var big_img: Image = await _shot(vp, frames, out + "_ref4.png")
	big_img.resize(800, 600, Image.INTERPOLATE_TRILINEAR)
	big_img.save_png(out + "_ref.png")
	var ref := big_img
	var e_stock := 0.0
	var e_grad := 0.0
	var seam_stock := 0
	var seam_grad := 0
	for y in 600:
		for x in 800:
			var r := ref.get_pixel(x, y).get_luminance()
			var es := absf(stock.get_pixel(x, y).get_luminance() - r)
			var eg := absf(grad.get_pixel(x, y).get_luminance() - r)
			e_stock += es
			e_grad += eg
			if es > 0.15:
				seam_stock += 1
			if eg > 0.15:
				seam_grad += 1
	print("PARALLAX setting=%s stock material vs 4x4 supersample: mean_err stock=%.4f grad=%.4f pixels_err>0.15 stock=%d grad=%d" % [str(ProjectSettings.get_setting("rendering/textures/height_map/explicit_derivatives", false)), e_stock / 480000.0, e_grad / 480000.0, seam_stock, seam_grad])
	var rsum := 0.0
	var sum := 0.0
	var big := 0
	var diff := Image.create(800, 600, false, Image.FORMAT_RGB8)
	for y in 600:
		for x in 800:
			rsum += absf(stock.get_pixel(x, y).get_luminance() - replica.get_pixel(x, y).get_luminance())
			var dv := absf(stock.get_pixel(x, y).get_luminance() - grad.get_pixel(x, y).get_luminance())
			sum += dv
			if dv > 0.08:
				big += 1
			diff.set_pixel(x, y, Color(dv * 4, dv * 4, dv * 4))
	diff.save_png(out + "_diff.png")
	print("PARALLAX stock_vs_replica(original derivatives)=%.5f tilt=%.0f scale=%.1f deep=%s mean_abs_diff_stock_vs_grad=%.4f pixels_over_0.08=%d" % [rsum / 480000.0, tilt, hscale, str(deep), sum / 480000.0, big])
	get_tree().quit()
