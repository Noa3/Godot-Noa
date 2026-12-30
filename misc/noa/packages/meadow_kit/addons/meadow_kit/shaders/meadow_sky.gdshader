shader_type sky;
// Painted-looking day sky: gradient, sun glow, soft clouds from noise (no textures). The horizon colour is the
// colour of the haze in the other Meadow Kit shaders, so ground and sky meet without a seam.

uniform vec3 u_zenith : source_color = vec3(0.16, 0.42, 0.88);
uniform vec3 u_horizon : source_color = vec3(0.72, 0.84, 0.95);
uniform vec3 u_sun_color : source_color = vec3(1.0, 0.86, 0.6);
uniform vec3 u_sun_dir = vec3(-0.6, 0.7, 0.38);
uniform vec2 u_wind = vec2(0.8, 0.25);
uniform float u_cover = 0.52;
// Compatibility treats a sky shader's colour as sRGB (see docs/godot-noa/SHADERS_ALL_RENDERERS.md): set true there.
uniform bool u_encode_srgb = false;

vec3 to_lin(vec3 c) {
	return mix(pow((max(c, vec3(0.0)) + vec3(0.055)) * (1.0 / 1.055), vec3(2.4)), c * (1.0 / 12.92), lessThan(c, vec3(0.04045)));
}
float hash(vec2 p) {
	p = fract(p * vec2(123.34, 456.21));
	p += dot(p, p + 45.32);
	return fract(p.x * p.y);
}
float noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
float fbm(vec2 p) {
	float a = 0.5, v = 0.0;
	for (int i = 0; i < 4; i++) {
		v += a * noise(p);
		p = p * 2.03 + 1.7;
		a *= 0.5;
	}
	return v;
}

void sky() {
	vec3 d = EYEDIR;
	vec3 hz = u_encode_srgb ? to_lin(u_horizon) : u_horizon;
	vec3 zn = u_encode_srgb ? to_lin(u_zenith) : u_zenith;
	vec3 sc = u_encode_srgb ? to_lin(u_sun_color) : u_sun_color;
	vec3 sun = normalize(u_sun_dir);
	float up = clamp(d.y, 0.0, 1.0);
	vec3 col = mix(hz, zn, pow(up, 0.5));
	float s = max(dot(d, sun), 0.0);
	col += sc * (pow(s, 8.0) * 0.18 + pow(s, 200.0) * 2.5);
	if (d.y > 0.0) {
		vec2 uv = d.xz / (d.y + 0.15) * 0.6 + u_wind * TIME * 0.004;
		float n = fbm(uv);
		float cloud = smoothstep(u_cover, u_cover + 0.22, n) * smoothstep(0.0, 0.2, d.y);
		float shade = clamp(1.0 - (fbm(uv + sun.xz * 0.05) - n) * 3.0, 0.55, 1.1);
		vec3 cc = mix(vec3(0.62, 0.70, 0.84), vec3(1.0, 0.97, 0.92), shade);
		col = mix(col, cc * 1.05, cloud * 0.9);
	} else {
		col = hz;
	}
	COLOR = col;
	if (u_encode_srgb) {
		COLOR = max(vec3(1.055) * pow(max(COLOR, vec3(0.0)), vec3(0.416666667)) - vec3(0.055), vec3(0.0));
	}
}
