extends Node3D

# Colour test for tonemappers: a grid of flat colors (rows) at rising brightness (columns, 0.25 to 8), drawn
# without lighting, so the value that reaches the tonemapper is exactly colour * brightness.
# Prints, per patch, how far the hue and the saturation of the result are from those of the input (both
# measured in linear light), so a tonemapper that keeps colors shows hue error 0.
#
# User arguments (after "--"):
#   --tonemapper=linear|reinhard|filmic|aces|agx|neutral   (default neutral)
#   --out=<file.png>   save a screenshot
#   --frames=<n>       frames to wait (default 8)
#   --hdr              turn on Viewport.use_hdr_2d (the Mobile renderer clips values above 1.0 before the
#                      tonemapper without it, so only the HDR run shows the shoulder there)
#
# Output lines: "TONEMAP <name> <color index> <brightness> out=(r,g,b) hue_err=<degrees> sat_ratio=<out/in>"

const COLORS := [
	Color(1.0, 0.1, 0.1), # red
	Color(1.0, 0.5, 0.05), # orange
	Color(0.1, 0.8, 0.3), # green
	Color(0.05, 0.6, 1.0), # blue
	Color(0.9, 0.2, 0.9), # magenta
	Color(1.0, 0.75, 0.6), # skin
]
const BRIGHTNESS := [0.25, 0.5, 1.0, 2.0, 4.0, 8.0]
const CELL := 1.0

func _ready() -> void:
	var name := "neutral"
	var hdr := false
	var out := ""
	var frames := 8
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--tonemapper="):
			name = a.substr(13)
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a == "--hdr":
			get_viewport().use_hdr_2d = true
			hdr = true

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.tonemap_mode = {
		"linear": Environment.TONE_MAPPER_LINEAR,
		"reinhard": Environment.TONE_MAPPER_REINHARDT,
		"filmic": Environment.TONE_MAPPER_FILMIC,
		"aces": Environment.TONE_MAPPER_ACES,
		"agx": Environment.TONE_MAPPER_AGX,
		"neutral": Environment.TONE_MAPPER_NEUTRAL,
	}[name]
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var shader := Shader.new()
	shader.code = "shader_type spatial;\nrender_mode unshaded;\nuniform vec3 c;\nvoid fragment() { ALBEDO = c; }"
	for r in COLORS.size():
		for k in BRIGHTNESS.size():
			var mi := MeshInstance3D.new()
			var q := QuadMesh.new()
			q.size = Vector2(CELL * 0.92, CELL * 0.92)
			mi.mesh = q
			var m := ShaderMaterial.new()
			m.shader = shader
			var col: Color = COLORS[r]
			m.set_shader_parameter("c", Vector3(col.r, col.g, col.b) * BRIGHTNESS[k])
			mi.material_override = m
			mi.position = Vector3((k - (BRIGHTNESS.size() - 1) * 0.5) * CELL, -(r - (COLORS.size() - 1) * 0.5) * CELL, 0)
			add_child(mi)
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = COLORS.size() * CELL * 1.02
	cam.position = Vector3(0, 0, 10)
	add_child(cam)

	for i in frames:
		await get_tree().process_frame
	var img := get_viewport().get_texture().get_image()
	if out != "":
		img.save_png(out)

	var vs := get_viewport().get_visible_rect().size
	for r in COLORS.size():
		for k in BRIGHTNESS.size():
			var px := Vector2(vs.x * 0.5 + (k - (BRIGHTNESS.size() - 1) * 0.5) * (vs.y / (COLORS.size() * 1.02)),
					vs.y * 0.5 + (r - (COLORS.size() - 1) * 0.5) * (vs.y / (COLORS.size() * 1.02)))
			var c := img.get_pixelv(Vector2i(px))
			if not hdr:
				c = c.srgb_to_linear() # an HDR screenshot is already linear
			var input: Color = COLORS[r]
			print("TONEMAP %s %d %.2f out=(%.3f,%.3f,%.3f) hue_err=%.2f sat_ratio=%.3f" % [name, r, BRIGHTNESS[k], c.r, c.g, c.b,
					_hue_diff(input, c), _sat(c) / maxf(_sat(input), 1e-4)])
	get_tree().quit()


func _sat(c: Color) -> float:
	var mx := maxf(c.r, maxf(c.g, c.b))
	var mn := minf(c.r, minf(c.g, c.b))
	return (mx - mn) / maxf(mx, 1e-4)


func _hue(c: Color) -> float:
	var mx := maxf(c.r, maxf(c.g, c.b))
	var mn := minf(c.r, minf(c.g, c.b))
	var d := mx - mn
	if d < 1e-4:
		return 0.0
	var h := 0.0
	if mx == c.r:
		h = fmod((c.g - c.b) / d, 6.0)
	elif mx == c.g:
		h = (c.b - c.r) / d + 2.0
	else:
		h = (c.r - c.g) / d + 4.0
	return fposmod(h * 60.0, 360.0)


func _hue_diff(a: Color, b: Color) -> float:
	var d := absf(_hue(a) - _hue(b))
	return minf(d, 360.0 - d)
