extends Node2D
# Prototype: 2D global illumination with radiance cascades as a chain of fragment passes.
# Args after --: [gi_scale (1 = full, 2 = half)] [cascades]

const SCREEN := Vector2i(1280, 720)
var gi_scale := 2
var cascades := 6
const BASE_INTERVAL := 4.0

const CASCADE_SHADER := """
shader_type canvas_item;
render_mode blend_disabled;
uniform sampler2D input_tex : filter_linear, repeat_disable;
uniform sampler2D upper_tex : filter_linear, repeat_disable;
uniform int level;
uniform int dir_side;       // b: directions per side in this cascade (directions = b*b)
uniform int cascade_count;
uniform vec2 tex_size;
uniform float interval_start;
uniform float interval_end;
uniform float emission_gain = 0.012;
uniform float falloff_radius = 90.0;

void fragment() {
	ivec2 px = ivec2(FRAGCOORD.xy);
	int b = dir_side;
	ivec2 probes = ivec2(tex_size) / b;
	ivec2 tile = px / probes;
	ivec2 probe = px % probes;
	int d = tile.y * b + tile.x;
	float angle = (float(d) + 0.5) / float(b * b) * 6.28318530718;
	vec2 dir = vec2(cos(angle), sin(angle));
	vec2 center = (vec2(probe) + 0.5) * float(b);

	float len = interval_end - interval_start;
	int steps = clamp(int(len * 0.5), 4, 24);
	float step_len = len / float(steps);
	vec3 radiance = vec3(0.0);
	float T = 1.0;
	for (int k = 0; k < 24; k++) {
		if (k >= steps) { break; }
		vec2 p = center + dir * (interval_start + (float(k) + 0.5) * step_len);
		vec2 uv = p / tex_size;
		if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) { break; }
		vec4 s = textureLod(input_tex, uv, 0.0);
		float dist = interval_start + (float(k) + 0.5) * step_len;
		float atten = 1.0 / (1.0 + dist * dist / (falloff_radius * falloff_radius));
		radiance += T * s.rgb * step_len * emission_gain * atten;
		T *= 1.0 - s.a;
		if (T < 0.01) { break; }
	}
	if (level < cascade_count - 1 && T > 0.01) {
		int ub = b * 2;
		vec2 uprobes = tex_size / float(ub);
		vec2 u = center / tex_size;
		u = clamp(u, 0.5 / uprobes, 1.0 - 0.5 / uprobes);
		vec3 merged = vec3(0.0);
		for (int j = 0; j < 4; j++) {
			int ud = d * 4 + j;
			vec2 tile_origin = vec2(float(ud % ub), float(ud / ub)) / float(ub);
			merged += textureLod(upper_tex, tile_origin + u / float(ub), 0.0).rgb;
		}
		radiance += T * merged * 0.25;
	}
	COLOR = vec4(radiance, 1.0);
}
"""

const INPUT_SHADER := """
shader_type canvas_item;
render_mode blend_disabled;
uniform sampler2D world_tex : filter_linear, repeat_disable;
uniform sampler2D occ_tex : filter_linear, repeat_disable;
void fragment() {
	vec3 lit = textureLod(world_tex, UV, 0.0).rgb;
	float occ = textureLod(occ_tex, UV, 0.0).a;
	COLOR = vec4(lit * (1.0 - occ), occ);
}
"""

const COMPOSITE_SHADER := """
shader_type canvas_item;
uniform sampler2D world_tex : filter_linear, repeat_disable;
uniform sampler2D c0_tex : filter_linear, repeat_disable;
uniform vec2 gi_size;
uniform float strength = 1.0;
uniform int mode = 0;  // 0 final, 1 gi only, 2 world only
vec3 irradiance(vec2 uv) {
	vec2 probes = gi_size / 2.0;
	vec2 u = clamp(uv, 0.5 / probes, 1.0 - 0.5 / probes);
	vec3 e = vec3(0.0);
	for (int j = 0; j < 4; j++) {
		vec2 tile_origin = vec2(float(j % 2), float(j / 2)) * 0.5;
		e += textureLod(c0_tex, tile_origin + u * 0.5, 0.0).rgb;
	}
	return e * 0.25;
}
vec3 tonemap(vec3 c) { return c / (1.0 + c); }
void fragment() {
	vec3 world = textureLod(world_tex, UV, 0.0).rgb;
	vec3 gi = irradiance(UV) * strength;
	vec3 col;
	if (mode == 0) { col = world + gi * vec3(0.35); }
	else if (mode == 1) { col = gi; }
	else { col = world; }
	COLOR = vec4(tonemap(col), 1.0);
}
"""

func _make_vp(size: Vector2i, hdr := true) -> SubViewport:
	var vp := SubViewport.new()
	vp.size = size
	vp.transparent_bg = true
	vp.use_hdr_2d = hdr
	vp.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	vp.disable_3d = true
	return vp

func _fullscreen(size: Vector2i, shader_code: String) -> ColorRect:
	var r := ColorRect.new()
	r.size = Vector2(size)
	r.color = Color.WHITE
	var m := ShaderMaterial.new()
	var s := Shader.new()
	s.code = shader_code
	m.shader = s
	r.material = m
	return r

func _glow_texture(radius: int) -> Texture2D:
	var g := Gradient.new()
	g.set_color(0, Color(1, 1, 1, 1))
	g.set_color(1, Color(1, 1, 1, 0))
	var t := GradientTexture2D.new()
	t.gradient = g
	t.fill = GradientTexture2D.FILL_RADIAL
	t.fill_from = Vector2(0.5, 0.5)
	t.fill_to = Vector2(1.0, 0.5)
	t.width = radius * 2
	t.height = radius * 2
	return t

func _add_glow(parent: Node, pos: Vector2, radius: int, color: Color) -> void:
	var s := Sprite2D.new()
	s.texture = _glow_texture(radius)
	s.position = pos
	s.modulate = color
	parent.add_child(s)

func _walls() -> Array[Rect2]:
	return [Rect2(600, 80, 24, 380), Rect2(880, 420, 140, 60), Rect2(160, 480, 200, 24)]

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() > 0:
		gi_scale = int(args[0])
	if args.size() > 1:
		cascades = int(args[1])
	var gi_size := SCREEN / gi_scale

	# World: what the 2D renderer would draw (floor, lit areas, walls).
	var world := _make_vp(SCREEN)
	add_child(world)
	var floor_rect := ColorRect.new()
	floor_rect.size = Vector2(SCREEN)
	floor_rect.color = Color(0.06, 0.06, 0.08)
	world.add_child(floor_rect)
	for w in _walls():
		var wr := ColorRect.new()
		wr.position = w.position
		wr.size = w.size
		wr.color = Color(0.12, 0.12, 0.14)
		world.add_child(wr)
	_add_glow(world, Vector2(300, 260), 170, Color(3.0, 0.5, 0.4))
	_add_glow(world, Vector2(940, 220), 150, Color(0.4, 0.8, 3.0))
	_add_glow(world, Vector2(700, 560), 120, Color(2.5, 2.2, 1.4))

	# Occluders (what LightOccluder2D polygons would draw).
	var occ := _make_vp(SCREEN, false)
	add_child(occ)
	for w in _walls():
		var r := ColorRect.new()
		r.position = w.position
		r.size = w.size
		r.color = Color(0, 0, 0, 1)
		occ.add_child(r)

	# GI input at GI resolution: emission (lit scene) and occlusion.
	var input_vp := _make_vp(gi_size)
	add_child(input_vp)
	var input_rect := _fullscreen(gi_size, INPUT_SHADER)
	input_rect.material.set_shader_parameter("world_tex", world.get_texture())
	input_rect.material.set_shader_parameter("occ_tex", occ.get_texture())
	input_vp.add_child(input_rect)

	# Cascades, highest first.
	var cascade_vps: Array[SubViewport] = []
	cascade_vps.resize(cascades)
	for i in range(cascades - 1, -1, -1):
		var vp := _make_vp(gi_size)
		add_child(vp)
		var rect := _fullscreen(gi_size, CASCADE_SHADER)
		var m: ShaderMaterial = rect.material
		m.set_shader_parameter("input_tex", input_vp.get_texture())
		if i < cascades - 1:
			m.set_shader_parameter("upper_tex", cascade_vps[i + 1].get_texture())
		else:
			m.set_shader_parameter("upper_tex", input_vp.get_texture())
		m.set_shader_parameter("level", i)
		m.set_shader_parameter("dir_side", 2 << i)
		m.set_shader_parameter("cascade_count", cascades)
		m.set_shader_parameter("tex_size", Vector2(gi_size))
		var start := 0.0 if i == 0 else BASE_INTERVAL * pow(4.0, i - 1)
		var end := BASE_INTERVAL * pow(4.0, i)
		m.set_shader_parameter("interval_start", start / gi_scale * gi_scale)
		m.set_shader_parameter("interval_end", end)
		vp.add_child(rect)
		cascade_vps[i] = vp

	# Composite on the main viewport: world | GI only | final, each at half size.
	var layout := {2: Vector2(0, 0), 1: Vector2(640, 0), 0: Vector2(0, 360)}
	for mode in [2, 1, 0]:
		var panel := _fullscreen(Vector2i(640, 360), COMPOSITE_SHADER)
		var m2: ShaderMaterial = panel.material
		m2.set_shader_parameter("world_tex", world.get_texture())
		m2.set_shader_parameter("c0_tex", cascade_vps[0].get_texture())
		m2.set_shader_parameter("gi_size", Vector2(gi_size))
		m2.set_shader_parameter("mode", mode)
		panel.position = layout[mode]
		add_child(panel)

	# Timing: average main-viewport render time (CPU only means something on a real GPU).
	for f in range(8):
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var vps := [world, occ, input_vp] + cascade_vps
	for v in vps:
		RenderingServer.viewport_set_measure_render_time(v.get_viewport_rid(), true)
	RenderingServer.viewport_set_measure_render_time(get_viewport().get_viewport_rid(), true)
	var gi_cpu := 0.0
	var gi_gpu := 0.0
	var n := 30
	for f in range(n):
		await RenderingServer.frame_post_draw
		for v in [input_vp] + cascade_vps:
			gi_cpu += RenderingServer.viewport_get_measured_render_time_cpu(v.get_viewport_rid())
			gi_gpu += RenderingServer.viewport_get_measured_render_time_gpu(v.get_viewport_rid())
	print("renderer=", RenderingServer.get_current_rendering_method(), " gi_size=", gi_size, " cascades=", cascades)
	print("GI passes (input + cascades): CPU %.3f ms, GPU %.3f ms per frame" % [gi_cpu / n, gi_gpu / n])
	var shot := OS.get_environment("SHOT")
	get_viewport().get_texture().get_image().save_png(shot if shot != "" else "/tmp/gi.png")
	get_tree().quit()
