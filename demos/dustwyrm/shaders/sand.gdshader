shader_type spatial;
render_mode cull_back, specular_schlick_ggx;

uniform vec3 sun_dir = vec3(-0.6, 0.2, -0.77);
uniform vec3 sand_light : source_color = vec3(0.97, 0.78, 0.5);
uniform vec3 sand_dark : source_color = vec3(0.74, 0.46, 0.25);
uniform float arena_radius = 360.0;
uniform vec2 ring = vec2(0.0, 100000.0);
uniform vec2 cam_xz = vec2(0.0);

varying vec3 v_wpos;
varying vec3 v_wnormal;

float dune_h(vec2 p) {
	float x = p.x;
	float z = p.y;
	float qx = x + sin(z * 0.011 + 1.3) * 26.0 + sin(z * 0.027 + x * 0.006) * 9.0;
	float qz = z + sin(x * 0.009 + 4.1) * 22.0 + sin(x * 0.023 - z * 0.005) * 8.0;
	float a = (qx * 0.9397 + qz * 0.3420) * (TAU / 100.0);
	a += 0.8 * sin((-qx * 0.3420 + qz * 0.9397) * 0.013);
	a += 0.75 * sin(a);
	float h1 = pow(1.0 - abs(sin(a * 0.5)), 1.3);
	float b = (qx * 0.3420 + qz * 0.9397) * (TAU / 46.0) + 1.7 * sin(qx * 0.008);
	float h2 = 1.0 - abs(sin(b * 0.5));
	float mask = 0.5 + 0.5 * sin(x * 0.0047 + z * 0.0031 + 1.0);
	return 15.0 * h1 + 5.0 * h2 * mask + 5.0 * sin(x * 0.0061 + 1.0) * sin(z * 0.0053 + 2.0);
}

void vertex() {
	vec3 w = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	float h = dune_h(w.xz);
	float e = 1.6;
	float dx = dune_h(w.xz - vec2(e, 0.0)) - dune_h(w.xz + vec2(e, 0.0));
	float dz = dune_h(w.xz - vec2(0.0, e)) - dune_h(w.xz + vec2(0.0, e));
	v_wnormal = normalize(vec3(dx, 2.0 * e, dz));
	VERTEX.y = h - MODEL_MATRIX[3].y;
	v_wpos = vec3(w.x, h, w.z);
	NORMAL = v_wnormal;
}

float hash21(vec2 p) {
	p = fract(p * vec2(123.34, 456.21));
	p += dot(p, p + 45.32);
	return fract(p.x * p.y);
}

void fragment() {
	float ring_d = length(v_wpos.xz - cam_xz);
	if (ring_d < ring.x || ring_d > ring.y) {
		discard;
	}
	vec3 n = normalize(v_wnormal);
	float dist = length(VERTEX);
	float fade = 1.0 - smoothstep(30.0, 170.0, dist);
	// Wind ripples: thin crests that bend slowly, perpendicular to the wind.
	vec2 wind = vec2(0.82, 0.57);
	vec2 perp = vec2(-wind.y, wind.x);
	float bend = 2.6 * sin(dot(v_wpos.xz, perp) * 0.11) + 1.4 * sin(dot(v_wpos.xz, wind) * 0.05 + 2.0);
	float ph = dot(v_wpos.xz, wind) * 2.1 + bend;
	float rip = sin(ph) + 0.35 * sin(ph * 2.0 + 1.0);
	float drip = cos(ph) + 0.7 * cos(ph * 2.0 + 1.0);
	// Fine grain so the sand does not look like plastic.
	float g = hash21(floor(v_wpos.xz * 9.0));
	vec3 nw = n;
	nw.xz += wind * drip * 0.3 * fade * smoothstep(0.3, 1.0, n.y);
	nw.xz += (g - 0.5) * 0.06 * fade;
	nw = normalize(nw);
	NORMAL = normalize((VIEW_MATRIX * vec4(nw, 0.0)).xyz);

	float hn = clamp(v_wpos.y / 26.0, 0.0, 1.0);
	float patch_n = 0.5 + 0.5 * sin(v_wpos.x * 0.021 + sin(v_wpos.z * 0.017) * 2.0) * sin(v_wpos.z * 0.013 + 1.0);
	vec3 col = mix(sand_dark, sand_light, clamp(0.25 + hn * 0.55 + patch_n * 0.25, 0.0, 1.0));
	// Ripple troughs are a little darker, which sells the texture at a distance.
	col *= 1.0 - 0.08 * (0.5 - 0.5 * rip) * fade;
	col *= 0.94 + 0.12 * g;
	// The wall of the storm ring that closes the arena.
	float r = length(v_wpos.xz);
	float wall = smoothstep(arena_radius - 40.0, arena_radius + 10.0, r);
	col = mix(col, vec3(0.55, 0.34, 0.2), wall * 0.6);
	ALBEDO = col;
	ROUGHNESS = 0.92;
	SPECULAR = 0.18;
}
