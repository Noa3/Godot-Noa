extends Node3D

# Probes how each shader construct is treated in Forward+, Mobile and Compatibility. One quad per construct, each with a tiny shader;
# the mean linear colour of the quad is printed as "PROBE <name> <r> <g> <b>". The constructs whose value differs between the renderers
# are the ones that need the Compatibility fix described in docs/godot-noa/SHADERS_ALL_RENDERERS.md.
# User arguments (after "--"): --frames=N   --list (print the case names only)
#   --shader=<file.gdshader>   probe one of your own shaders instead of the built-in cases; prints "PROBE shader r g b" (mean linear colour of the quad)
#   --param=<name>=<v>[,<v>,<v>]   set a shader parameter (a float, or a colour/vector as 3 numbers); can be repeated; --param=<name>=@gray sets a gray texture
#   --backdrop=<v>   linear gray behind the quad (default 1); --light adds a directional light from the front; --frames=N waits N frames
# Run run_all.sh to run all three renderers and compare them.

const HEAD := "shader_type spatial;\nrender_mode unshaded, cull_disabled;\n"

# name -> shader body (fragment() and uniforms). TEX is a 2x2 mid-grey texture (sRGB 0.5), set as "tex".
var cases := {
	"uniform_source_color": "uniform vec4 c : source_color = vec4(0.5, 0.5, 0.5, 1.0); void fragment() { ALBEDO = c.rgb; }",
	"uniform_plain_vec3": "uniform vec3 c = vec3(0.2); void fragment() { ALBEDO = c; }",
	"texture_source_color": "uniform sampler2D tex : source_color; void fragment() { ALBEDO = texture(tex, UV).rgb; }",
	"texture_plain": "uniform sampler2D tex; void fragment() { ALBEDO = texture(tex, UV).rgb; }",
	"albedo_scalar_factor": "void fragment() { ALBEDO = vec3(0.8) * 0.5; }",
	"albedo_mix": "void fragment() { ALBEDO = mix(vec3(0.0), vec3(0.8), 0.5); }",
	"albedo_add": "void fragment() { ALBEDO = vec3(0.1) + vec3(0.1); }",
	"albedo_luminance_mask": "uniform sampler2D tex : source_color; void fragment() { ALBEDO = vec3(dot(texture(tex, UV).rgb, vec3(0.299, 0.587, 0.114))); }",
	"vertex_color": "void fragment() { ALBEDO = COLOR.rgb; }",
	"vertex_color_scaled": "void fragment() { ALBEDO = COLOR.rgb * 0.5; }",
	"alpha_blend_over_white": "render_mode blend_mix; void fragment() { ALBEDO = vec3(0.0); ALPHA = 0.5; }",
	"alpha_blend_colour": "render_mode blend_mix; void fragment() { ALBEDO = vec3(0.8, 0.2, 0.2); ALPHA = 0.5; }",
	"add_blend_over_black": "render_mode blend_add; void fragment() { ALBEDO = vec3(0.1); }",
	"emission_energy_lit": "render_mode diffuse_burley; void fragment() { ALBEDO = vec3(0.0); EMISSION = vec3(0.2) * 2.0; }",
	"emission_color_lit": "render_mode diffuse_burley; uniform vec4 c : source_color = vec4(0.5, 0.5, 0.5, 1.0); void fragment() { ALBEDO = vec3(0.0); EMISSION = c.rgb; }",
	"screen_texture_scaled": "uniform sampler2D scr : hint_screen_texture, filter_linear_mipmap; void fragment() { ALBEDO = texture(scr, SCREEN_UV).rgb * 0.5; }",
	"fog_like_mix": "uniform vec4 c : source_color = vec4(0.5, 0.5, 0.5, 1.0); void fragment() { ALBEDO = mix(vec3(0.2), c.rgb, 0.5); }",
}

func _frames(n: int) -> void:
	for i in n:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw

func _mean(img: Image, cx: int, cy: int, r: int) -> Vector3:
	var c := Vector3()
	var n := 0
	for dy in range(-r, r + 1):
		for dx in range(-r, r + 1):
			var p := img.get_pixel(cx + dx, cy + dy).srgb_to_linear()
			c += Vector3(p.r, p.g, p.b)
			n += 1
	return c / n

func _quad_mesh() -> ArrayMesh:
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	var col := Color(0.5, 0.5, 0.5)
	# Godot's front faces are clockwise when seen from the front
	for v in [Vector2(-0.5, -0.5), Vector2(0.5, 0.5), Vector2(0.5, -0.5), Vector2(-0.5, -0.5), Vector2(-0.5, 0.5), Vector2(0.5, 0.5)]:
		st.set_color(col)
		st.set_normal(Vector3(0, 0, 1))
		st.set_uv(v + Vector2(0.5, 0.5))
		st.add_vertex(Vector3(v.x, v.y, 0))
	return st.commit()

func _ready() -> void:
	var frames := 15
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--frames="):
			frames = int(a.substr(9))
		if a == "--list":
			for k in cases:
				print(k)
			get_tree().quit()
			return
	var shader_path := ""
	var params := {}
	var backdrop := 1.0
	var with_light := false
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--shader="):
			shader_path = a.substr(9)
		elif a.begins_with("--param="):
			var kv := a.substr(8).split("=")
			params[kv[0]] = kv[1]
		elif a.begins_with("--backdrop="):
			backdrop = float(a.substr(11))
		elif a == "--light":
			with_light = true
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 5.0
	cam.position = Vector3(0, 0, 10)
	add_child(cam)
	# white backdrop for the blend cases (in a second pass of frames the quads sit in front of it)
	var back := MeshInstance3D.new()
	var bm := QuadMesh.new()
	bm.size = Vector2(40, 40)
	back.mesh = bm
	var bmat := StandardMaterial3D.new()
	bmat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	bmat.albedo_color = Color(backdrop, backdrop, backdrop).linear_to_srgb()
	back.material_override = bmat
	back.position = Vector3(0, 0, -1)
	add_child(back)
	var gray := Image.create(2, 2, false, Image.FORMAT_RGB8)
	gray.fill(Color(0.5, 0.5, 0.5))
	var grey_tex := ImageTexture.create_from_image(gray)
	var mesh := _quad_mesh()
	if shader_path != "":
		cases = {"shader": FileAccess.get_file_as_string(shader_path)}
		if with_light:
			var l := DirectionalLight3D.new()
			l.rotation_degrees = Vector3(-30, 20, 0)
			add_child(l)
	var names := cases.keys()
	var cols := 6
	var spacing := 0.8
	var holders := []
	for i in names.size():
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.scale = Vector3(0.6, 0.6, 1)
		mi.position = Vector3((float(i % cols) - (cols - 1) / 2.0) * spacing, -(float(i / cols) - 1.0) * spacing, 0)
		var sh := Shader.new()
		var body: String = cases[names[i]]
		var head := HEAD
		if shader_path != "":
			head = ""
		elif body.begins_with("render_mode"):
			var semi := body.find(";")
			head = "shader_type spatial;\n" + body.substr(0, semi).replace("render_mode ", "render_mode cull_disabled, ") + ";\n"
			body = body.substr(semi + 1)
		sh.code = head + body
		var m := ShaderMaterial.new()
		m.shader = sh
		m.set_shader_parameter("tex", grey_tex)
		for k in params:
			var v: String = params[k]
			if v == "@gray":
				m.set_shader_parameter(k, grey_tex)
			elif "," in v:
				var p := v.split(",")
				m.set_shader_parameter(k, Vector3(float(p[0]), float(p[1]), float(p[2])) if p.size() == 3 else Color(float(p[0]), float(p[1]), float(p[2]), float(p[3])))
			else:
				m.set_shader_parameter(k, float(v))
		mi.material_override = m
		add_child(mi)
		holders.append(mi)
	await _frames(frames)
	var img := get_viewport().get_texture().get_image()
	var size := img.get_size()
	if "--shot" in OS.get_cmdline_user_args():
		img.save_png("/tmp/probe_shot.png")
	print("PROBE_SIZE ", size)
	for i in names.size():
		var wp: Vector3 = holders[i].position
		var sx := int(size.x / 2.0 + wp.x / cam.size * size.y)
		var sy := int(size.y / 2.0 - wp.y / cam.size * size.y)
		var c := _mean(img, sx, sy, 3)
		print("PROBE %s %.4f %.4f %.4f" % [names[i], c.x, c.y, c.z])
	get_tree().quit()
