shader_type sky;
// A grey "photo studio": darker floor, lighter walls and a few soft boxes. Used to light a scene
// (reflections, ambient light) while the background itself stays a plain colour.

uniform float energy = 0.45;
uniform vec3 key_color : source_color = vec3(1.0, 0.93, 0.82);
uniform vec3 fill_color : source_color = vec3(0.75, 0.85, 1.0);

float soft_box(vec3 d, vec3 c, vec3 up, vec2 size, float soft) {
	vec3 r = normalize(cross(up, c));
	vec3 u = cross(c, r);
	float f = dot(d, c);
	if (f <= 0.0) {
		return 0.0;
	}
	vec2 p = vec2(dot(d, r), dot(d, u)) / f;
	vec2 q = vec2(1.0) - smoothstep(size - vec2(soft), size, abs(p)); // low edge first: smoothstep() is undefined the other way round
	return q.x * q.y;
}

// The Compatibility renderer stores the sky light in a 10-bit texture that clips everything above 1.0, which
// would flatten the soft boxes. The sky is written divided by radiance_scale and Stage.look multiplies the
// light of the sky by the same number again (background_energy_multiplier). Only Compatibility needs it.
uniform float radiance_scale = 4.0;

void sky() {
	vec3 d = EYEDIR;
	vec3 col = mix(vec3(0.25, 0.24, 0.23), vec3(0.95, 0.9, 0.82), smoothstep(-0.2, 0.5, d.y));
	col += key_color * 6.0 * soft_box(d, normalize(vec3(-0.6, 0.7, 0.5)), vec3(0.0, 1.0, 0.0), vec2(0.9, 0.7), 0.5);
	col += fill_color * 4.0 * soft_box(d, normalize(vec3(0.8, 0.35, 0.3)), vec3(0.0, 1.0, 0.0), vec2(0.5, 1.0), 0.4);
	col += vec3(2.5) * soft_box(d, vec3(0.0, 1.0, 0.0), vec3(0.0, 0.0, 1.0), vec2(1.2, 1.2), 0.6);
	col += vec3(1.5, 1.35, 1.2) * soft_box(d, normalize(vec3(0.0, 0.2, -1.0)), vec3(0.0, 1.0, 0.0), vec2(1.5, 0.6), 0.6);
	COLOR = col * energy / radiance_scale;
}
