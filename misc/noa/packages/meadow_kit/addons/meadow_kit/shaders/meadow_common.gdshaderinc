// Shared by all Meadow Kit shaders (spatial). Everything is computed in linear light and written once at the end:
// meadow_out() encodes for Compatibility (which treats ALBEDO as sRGB), see docs/godot-noa/SHADERS_ALL_RENDERERS.md.
//
// Authored colours: `source_color` uniforms are decoded with meadow_dec() (Compatibility hands them over as sRGB),
// vertex colours and INSTANCE_CUSTOM are plain numbers that mean sRGB and are decoded with meadow_srgb().

// ---- look, set from the Meadow node on every material
uniform vec3 u_sun_dir = vec3(-0.6, 0.7, 0.38);           // direction TO the sun, normalised
uniform vec3 u_sun_tint : source_color = vec3(1.0, 0.93, 0.72);
uniform vec3 u_shade : source_color = vec3(0.45, 0.62, 0.78);   // colour of the unlit side (cool)
uniform vec3 u_haze_color : source_color = vec3(0.72, 0.84, 0.95);
uniform vec3 u_haze_sun : source_color = vec3(1.0, 0.88, 0.62);
uniform float u_haze_density = 0.0045;
uniform float u_haze_falloff = 0.05;                        // haze thins out with height
uniform vec2 u_wind = vec2(0.8, 0.25);                      // direction * strength
uniform float u_cloud_shadow = 0.35;                        // 0 = off
uniform float u_time = 0.0;
// baked shadow mask (trees, rocks): R = lit amount, covers [origin, origin + extent]
uniform sampler2D u_mask : filter_linear, repeat_disable, hint_default_white;
uniform vec4 u_mask_rect = vec4(-200.0, -200.0, 400.0, 400.0);

vec3 meadow_srgb(vec3 c) { // sRGB number -> linear
	return mix(pow((max(c, vec3(0.0)) + vec3(0.055)) * (1.0 / 1.055), vec3(2.4)), c * (1.0 / 12.92), lessThan(c, vec3(0.04045)));
}
vec3 meadow_dec(vec3 c) { // source_color uniform -> linear
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return meadow_srgb(c);
#else
	return c;
#endif
}
vec3 meadow_out(vec3 c) { // linear -> value for ALBEDO / EMISSION
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	c = max(c, vec3(0.0));
	return mix(vec3(1.055) * pow(c, vec3(1.0 / 2.4)) - vec3(0.055), c * 12.92, lessThan(c, vec3(0.0031308)));
#else
	return c;
#endif
}

// ---- ground shape (the same formulas are in meadow.gd: Meadow.height_at / path_mask)
float meadow_height(vec2 p) {
	float h = 0.9 * sin(p.x * 0.045) * cos(p.y * 0.037) + 0.45 * sin(p.x * 0.11 + p.y * 0.07) + 0.2 * sin(p.y * 0.23 - p.x * 0.17);
	return h * smoothstep(0.0, 40.0, length(p) + 8.0) ; // calm near the middle
}
float meadow_path(vec2 p) { // 1 on the dirt path, 0 in the grass
	float c = p.y - 7.0 * sin(p.x * 0.022) - 6.0;
	return 1.0 - smoothstep(1.3, 2.4, abs(c));
}

// ---- noise
float meadow_hash(vec2 p) {
	p = fract(p * vec2(123.34, 456.21));
	p += dot(p, p + 45.32);
	return fract(p.x * p.y);
}
float meadow_noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(meadow_hash(i), meadow_hash(i + vec2(1.0, 0.0)), f.x), mix(meadow_hash(i + vec2(0.0, 1.0)), meadow_hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

// 1 = lit by the sun, lower in the shadow of trees and clouds
float meadow_mask_lit(vec2 xz) {
	vec2 uv = (xz - u_mask_rect.xy) / u_mask_rect.zw;
	return textureLod(u_mask, uv, 0.0).r;
}
float meadow_cloud_lit(vec2 xz) {
	if (u_cloud_shadow <= 0.0) {
		return 1.0;
	}
	vec2 q = xz * 0.012 - u_wind * u_time * 0.015;
	float n = meadow_noise(q) * 0.6 + meadow_noise(q * 2.3 + 7.1) * 0.4;
	return 1.0 - u_cloud_shadow * smoothstep(0.5, 0.72, n);
}

// paint * mix(shade, sun, light): the painted light ramp
vec3 meadow_sunlit(vec3 paint, float light) {
	return paint * mix(meadow_dec(u_shade), meadow_dec(u_sun_tint) * 1.15, clamp(light, 0.0, 1.0));
}

// distance haze with height falloff and a warm glow towards the sun
vec3 meadow_haze(vec3 col, vec3 world_pos, vec3 cam) {
	vec3 v = world_pos - cam;
	float d = length(v);
	float hf = exp(-max(world_pos.y - 1.0, 0.0) * u_haze_falloff);
	float f = 1.0 - exp(-d * u_haze_density * hf);
	float s = pow(max(dot(v / max(d, 1e-3), u_sun_dir), 0.0), 6.0);
	vec3 hc = mix(meadow_dec(u_haze_color), meadow_dec(u_haze_sun), s * 0.6);
	return mix(col, hc, clamp(f, 0.0, 0.97));
}
