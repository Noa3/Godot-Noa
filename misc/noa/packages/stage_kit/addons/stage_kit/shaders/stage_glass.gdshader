shader_type spatial;
render_mode depth_draw_always, cull_back;
// Glass with thickness: refracts what is behind it (blurred by roughness), tints it by the path length
// through the glass, and adds the reflections of the sky and the lights on top.

uniform sampler2D screen_tex : hint_screen_texture, repeat_disable, filter_linear_mipmap;
uniform vec3 tint : source_color = vec3(0.7, 0.9, 1.0);
uniform float thickness = 1.2;
uniform float ior = 1.5;
uniform float glass_roughness = 0.04;

vec3 to_linear(vec3 c) {
	return mix(pow((max(c, vec3(0.0)) + vec3(0.055)) * (1.0 / 1.055), vec3(2.4)), c * (1.0 / 12.92), lessThan(c, vec3(0.04045)));
}

vec3 to_srgb(vec3 c) {
	return max(vec3(1.055) * pow(max(c, vec3(1e-6)), vec3(0.416666667)) - vec3(0.055), vec3(0.0));
}

void fragment() {
	vec3 n = normalize(NORMAL);
	vec2 offset = n.xy * (1.0 - 1.0 / ior) * thickness * 0.12;
	vec3 seen = textureLod(screen_tex, SCREEN_UV - offset, glass_roughness * 8.0).rgb;
	float path = thickness * (1.0 - n.z * 0.5);
	ALBEDO = vec3(0.0);
	// A faint tinted body so that the glass is still visible against a black background.
	if (OUTPUT_IS_SRGB) {
		// Compatibility: the screen texture and the shader's colours are sRGB values, but the tint has to act on linear light.
		vec3 tint_lin = to_linear(tint);
		EMISSION = to_srgb(to_linear(seen) * exp(-(1.0 - tint_lin) * path * 0.8) + tint_lin * tint_lin * path * 0.07);
	} else {
		EMISSION = seen * exp(-(1.0 - tint) * path * 0.8) + tint * tint * path * 0.07;
	}
	ROUGHNESS = glass_roughness;
	SPECULAR = 0.55;
	ALPHA = 1.0; // only to draw after the opaque objects, so that the screen texture contains them
}
