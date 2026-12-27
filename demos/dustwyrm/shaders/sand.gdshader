shader_type spatial;
// Single sided: the grid in terrain.gd is wound clockwise seen from above.
render_mode cull_back, specular_schlick_ggx;

uniform highp vec3 sun_dir = vec3(-0.6, 0.2, -0.77);
uniform highp vec3 sand_light : source_color = vec3(0.84, 0.66, 0.46);
uniform highp vec3 sand_dark : source_color = vec3(0.5, 0.36, 0.25);
uniform highp float debug_tint = 0.0;
uniform highp float arena_radius = 440.0;
uniform highp vec2 ring = vec2(0.0, 100000.0);
uniform highp vec2 cam_xz = vec2(0.0);
uniform sampler2D grain_tex : repeat_enable, filter_linear_mipmap;

varying highp vec3 v_wpos;
varying highp vec3 v_wnormal;

highp float dune_h(highp vec2 p) {
	highp float x = p.x;
	highp float z = p.y;
	highp float qx = x + sin(z * 0.011 + 1.3) * 26.0 + sin(z * 0.027 + x * 0.006) * 9.0;
	highp float qz = z + sin(x * 0.009 + 4.1) * 22.0 + sin(x * 0.023 - z * 0.005) * 8.0;
	highp float a = (qx * 0.9397 + qz * 0.3420) * (TAU / 100.0);
	a += 0.8 * sin((-qx * 0.3420 + qz * 0.9397) * 0.013);
	a += 0.75 * sin(a);
	highp float h1 = pow(1.0 - abs(sin(a * 0.5)), 1.3);
	highp float b = (qx * 0.3420 + qz * 0.9397) * (TAU / 46.0) + 1.7 * sin(qx * 0.008);
	highp float h2 = 1.0 - abs(sin(b * 0.5));
	highp float mask = 0.5 + 0.5 * sin(x * 0.0047 + z * 0.0031 + 1.0);
	return 15.0 * h1 + 5.0 * h2 * mask + 5.0 * sin(x * 0.0061 + 1.0) * sin(z * 0.0053 + 2.0);
}

void vertex() {
	highp vec3 w = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	highp float h = dune_h(w.xz);
	highp float e = 1.6;
	highp float dx = dune_h(w.xz - vec2(e, 0.0)) - dune_h(w.xz + vec2(e, 0.0));
	highp float dz = dune_h(w.xz - vec2(0.0, e)) - dune_h(w.xz + vec2(0.0, e));
	v_wnormal = normalize(vec3(dx, 2.0 * e, dz));
	// Vertices outside this mesh's ring sink out of sight (done per vertex, not per pixel).
	highp float rd = length(w.xz - cam_xz);
	highp float sunk = (rd < ring.x || rd > ring.y) ? 90.0 : 0.0;
	VERTEX.y = h - sunk - MODEL_MATRIX[3].y;
	v_wpos = vec3(w.x, h, w.z);
	NORMAL = v_wnormal;
}

void fragment() {
	highp vec3 n = normalize(v_wnormal);
	highp float dist = length(VERTEX);
	highp float fade = 1.0 - smoothstep(10.0, 120.0, dist);
	highp float fade_near = 1.0 - smoothstep(10.0, 90.0, dist);
	// Wind ripples: crests that bend slowly, perpendicular to the wind.
	highp vec2 wind = vec2(0.82, 0.57);
	highp vec2 perp = vec2(-wind.y, wind.x);
	highp float bend = 2.6 * sin(dot(v_wpos.xz, perp) * 0.11) + 1.4 * sin(dot(v_wpos.xz, wind) * 0.05 + 2.0);
	highp float ph = dot(v_wpos.xz, wind) * 4.4 + bend * 2.2;
	highp float rip = sin(ph) + 0.35 * sin(ph * 2.0 + 1.0);
	highp float drip = cos(ph) + 0.7 * cos(ph * 2.0 + 1.0);
	// Grain from a tiled noise texture: two scales, so it works near and far.
	highp vec3 g1 = texture(grain_tex, v_wpos.xz * 0.37).rgb;
	highp vec3 g2 = texture(grain_tex, v_wpos.xz * 0.031 + 0.3).rgb;
	highp float flat_up = smoothstep(0.35, 0.95, n.y);
	highp vec3 nw = n;
	nw.xz += wind * drip * 0.15 * fade * flat_up * (0.4 + 1.2 * g2.b);
	nw.xz += (g1.rg - 0.5) * 0.42 * fade_near;
	nw.xz += (g2.rg - 0.5) * 0.18 * fade;
	nw = normalize(nw);
	NORMAL = normalize((VIEW_MATRIX * vec4(nw, 0.0)).xyz);

	highp float hn = clamp(v_wpos.y / 26.0, 0.0, 1.0);
	highp float patch_n = 0.5 + 0.5 * sin(v_wpos.x * 0.021 + sin(v_wpos.z * 0.017) * 2.0) * sin(v_wpos.z * 0.013 + 1.0);
	highp vec3 col = mix(sand_dark, sand_light, clamp(0.18 + hn * 0.6 + patch_n * 0.3 + (g2.b - 0.5) * 0.35, 0.0, 1.0));
	// Ripple troughs are darker, crests catch the light.
	col *= 1.0 - 0.13 * (0.5 - 0.5 * rip) * fade * (0.4 + 1.2 * g2.b);
	col *= 0.9 + 0.2 * g1.b * fade_near + 0.1 * g2.b;
	// Lee side of the dunes: a touch colder and darker, which gives the sun-and-shade look.
	highp float lee = clamp(dot(n, normalize(-sun_dir)) * -1.0 + 0.0, 0.0, 1.0);
	col = mix(col, col * vec3(0.78, 0.66, 0.66), lee * 0.5);
	// Sparkle: a few grains flash when they face the sun.
	highp float spark = step(0.965, g1.g) * fade_near * clamp(dot(nw, normalize(-sun_dir)), 0.0, 1.0);
	// The wall of the storm ring that closes the arena.
	highp float r = length(v_wpos.xz);
	highp float wall = smoothstep(arena_radius - 40.0, arena_radius + 10.0, r);
	col = mix(col, vec3(0.5, 0.3, 0.18), wall * 0.6);
	col = mix(col, vec3(1.0, 0.0, 1.0), debug_tint);
	ALBEDO = col;
	ROUGHNESS = 0.95;
	SPECULAR = 0.12;
	EMISSION = vec3(1.0, 0.85, 0.6) * spark * 0.6;
}
