shader_type sky;
// Blue sky with a sun disc and cloud layer. The sun is the first DirectionalLight3D of the scene.

uniform sampler2D clouds : repeat_enable, filter_linear_mipmap;
uniform vec3 zenith : source_color = vec3(0.06, 0.24, 0.8);
uniform vec3 horizon : source_color = vec3(0.6, 0.77, 0.95);
uniform float cloud_cover = 0.56;
uniform float cloud_scale = 0.35;

// Compatibility treats the colour of a sky shader as sRGB, the other renderers as linear: Stage sets this to true there.
uniform bool encode_srgb = false;
// What the visible sky is multiplied by (Stage lowers the exposure in Compatibility, which would darken the sky with it).
uniform float view_gain = 1.0;

vec3 srgb_to_linear_exact(vec3 c) {
	return mix(pow((max(c, vec3(0.0)) + vec3(0.055)) * (1.0 / 1.055), vec3(2.4)), c * (1.0 / 12.92), lessThan(c, vec3(0.04045)));
}

void sky() {
	vec3 d = EYEDIR;
	// Compatibility does not convert source_color uniforms of a sky shader to linear: do it here, the result is encoded again at the end.
	vec3 hz = encode_srgb ? srgb_to_linear_exact(horizon) : horizon;
	vec3 zn = encode_srgb ? srgb_to_linear_exact(zenith) : zenith;
	vec3 sun = normalize(LIGHT0_DIRECTION);
	vec3 col = mix(hz, zn, pow(clamp(d.y, 0.0, 1.0), 0.45));
	float s = max(dot(d, sun), 0.0);
	col += vec3(1.0, 0.85, 0.6) * (pow(s, 12.0) * 0.25 + pow(s, 400.0) * 6.0) * smoothstep(-0.05, 0.05, sun.y);
	if (d.y > 0.0) {
		vec2 uv = d.xz / (d.y + 0.12) * cloud_scale;
		float n = texture(clouds, uv).r * 0.65 + texture(clouds, uv * 2.9 + 0.37).r * 0.35; // large shapes plus finer wisps
		float n2 = texture(clouds, uv + sun.xz * 0.02).r * 0.65 + texture(clouds, (uv + sun.xz * 0.02) * 2.9 + 0.37).r * 0.35; // shifted towards the sun: shading
		float density = smoothstep(cloud_cover, cloud_cover + 0.3, n);
		float cover = density * smoothstep(0.0, 0.25, d.y); // fades into the haze at the horizon
		float lit = clamp(0.8 + (n - n2) * 5.0 - density * 0.25, 0.4, 1.2); // thick parts are darker underneath
		vec3 cloud = mix(vec3(0.5, 0.56, 0.7), vec3(1.0, 0.97, 0.92), lit);
		col = mix(col, cloud * 1.1, pow(cover, 1.3) * 0.92);
	} else {
		col = mix(hz, vec3(0.25, 0.3, 0.33), clamp(-d.y * 3.0, 0.0, 1.0));
	}
	COLOR = col;
	if (!AT_CUBEMAP_PASS) {
		COLOR *= view_gain;
	}
	if (encode_srgb) { // the engine decodes it again, also for the cubemap that lights the scene
		COLOR = max(vec3(1.055) * pow(max(COLOR, vec3(0.0)), vec3(0.416666667)) - vec3(0.055), vec3(0.0));
	}
}
