shader_type spatial;
render_mode depth_draw_always, specular_schlick_ggx;
// Water for rivers and canals made with SplineMesh3D (profile SplineProfile.flat). The texture u runs along the
// curve, so the water flows along the river: `flow_speed` is in texture repeats per second along the curve.
//
// What it does: absorbs light with depth (shallow colour to deep colour), refracts what lies under it, shows
// the sky and the sun by Fresnel (the PBR specular does that), makes foam where the water meets something, and
// moves two layers of small waves against each other. Works in all three renderers.

uniform vec4 shallow_color : source_color = vec4(0.16, 0.46, 0.46, 1.0);
uniform vec4 deep_color : source_color = vec4(0.015, 0.09, 0.14, 1.0);
uniform float clarity = 1.6;            // meters of water until it looks like the deep colour
uniform float flow_speed = 0.25;        // texture repeats per second along the curve
uniform float refraction = 0.05;
uniform sampler2D wave_normal_a : hint_normal, repeat_enable, filter_linear_mipmap;
uniform sampler2D wave_normal_b : hint_normal, repeat_enable, filter_linear_mipmap;
uniform vec2 wave_tiling_a = vec2(1.0, 3.0);   // repeats along, repeats across per texture repeat of the mesh
uniform vec2 wave_tiling_b = vec2(2.3, 5.0);
uniform float wave_strength = 0.65;
uniform sampler2D foam_texture : hint_default_white, repeat_enable, filter_linear_mipmap;
uniform vec4 foam_color : source_color = vec4(0.92, 0.96, 0.97, 1.0);
uniform float foam_width = 0.3;        // meters of depth where foam shows
uniform float roughness_value = 0.04;
uniform sampler2D depth_tex : hint_depth_texture, repeat_disable, filter_nearest;
uniform sampler2D screen_tex : hint_screen_texture, repeat_disable, filter_linear_mipmap;

// Compatibility works in sRGB: its screen texture, colour uniforms and ALBEDO / EMISSION are sRGB values. The water is worked out in
// linear light (decode what is read, encode what is written), so that it looks the same in all renderers; both are no-ops elsewhere.
vec3 to_linear(vec3 c) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return mix(pow((c + vec3(0.055)) / 1.055, vec3(2.4)), c / 12.92, lessThan(c, vec3(0.04045)));
#else
	return c;
#endif
}

vec3 from_linear(vec3 c) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return mix(vec3(1.055) * pow(max(c, vec3(0.0)), vec3(1.0 / 2.4)) - vec3(0.055), c * 12.92, lessThan(c, vec3(0.0031308)));
#else
	return c;
#endif
}

float view_depth_behind(vec2 uv, mat4 inv_projection) {
	float d = texture(depth_tex, uv).r;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	vec3 ndc = vec3(uv * 2.0 - 1.0, d * 2.0 - 1.0);
#else
	vec3 ndc = vec3(uv * 2.0 - 1.0, d);
#endif
	vec4 view = inv_projection * vec4(ndc, 1.0);
	view.xyz /= view.w;
	return view.z;
}

void fragment() {
	float t = TIME * flow_speed;
	vec2 uv_a = vec2(UV.x * wave_tiling_a.x - t, UV.y * wave_tiling_a.y);
	vec2 uv_b = vec2(UV.x * wave_tiling_b.x - t * 1.7, UV.y * wave_tiling_b.y + 0.07 * sin(UV.x * 6.0));
	vec3 n = normalize(mix(vec3(0.5, 0.5, 1.0), texture(wave_normal_a, uv_a).rgb, 0.5) * 2.0 - 1.0
		+ (texture(wave_normal_b, uv_b).rgb * 2.0 - 1.0) * 0.8);
	NORMAL_MAP = n * 0.5 + 0.5;
	NORMAL_MAP_DEPTH = wave_strength;

	float behind = view_depth_behind(SCREEN_UV, INV_PROJECTION_MATRIX);
	float depth = max(VERTEX.z - behind, 0.0);

	// Refraction: shift the look-up with the wave normal, but not where the new spot is in front of the water.
	vec2 shift = NORMAL.xy * refraction * clamp(depth * 2.0, 0.0, 1.0);
	vec2 uv_under = SCREEN_UV + shift;
	float behind_shifted = view_depth_behind(uv_under, INV_PROJECTION_MATRIX);
	if (behind_shifted > VERTEX.z) {
		uv_under = SCREEN_UV;
	}
	vec3 under = to_linear(textureLod(screen_tex, uv_under, 0.0).rgb);

	float absorb = 1.0 - exp(-depth / clarity);
	vec3 shallow = to_linear(shallow_color.rgb);
	vec3 water_tint = mix(shallow, to_linear(deep_color.rgb), clamp(absorb * 1.25, 0.0, 1.0));
	vec3 color = mix(under * shallow * 1.6, water_tint, absorb);

	// Foam: a thin, uneven, lapping rim at the shore. Two noise scales decide how far it reaches and where it breaks up.
	float n1 = texture(foam_texture, vec2(UV.x * 2.5 - t * 0.35, UV.y * 6.0)).r;
	float n2 = texture(foam_texture, vec2(UV.x * 9.0 + t * 0.55, UV.y * 13.0 + t * 0.2)).r;
	float lap = 0.55 + 0.45 * sin(TIME * 0.8 + UV.x * 17.0 + n1 * 7.0);
	float reach = max(foam_width * (0.1 + 0.9 * n1) * lap, 0.001);
	float foam_edge = 1.0 - smoothstep(0.0, reach, depth);
	float foam = smoothstep(0.2, 0.6, foam_edge * (0.45 + n2 * 0.9) - 0.15);

	ALBEDO = from_linear(to_linear(foam_color.rgb) * foam * 0.9 + vec3(0.01));
	EMISSION = from_linear(color * (1.0 - foam));
	METALLIC = 0.0;
	SPECULAR = 0.5;
	ROUGHNESS = mix(roughness_value, 0.6, foam);
	ALPHA = 1.0;
}
