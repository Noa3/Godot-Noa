shader_type sky;

uniform vec3 sun_dir = vec3(-0.6, 0.2, -0.77);
uniform vec3 horizon_col : source_color = vec3(0.88, 0.68, 0.5);
uniform vec3 mid_col : source_color = vec3(0.72, 0.55, 0.44);
uniform vec3 zenith_col : source_color = vec3(0.3, 0.32, 0.42);
uniform vec3 ground_col : source_color = vec3(0.6, 0.45, 0.32);

void sky() {
	vec3 d = normalize(EYEDIR);
	vec3 s = normalize(sun_dir);
	float h = d.y;
	float sd = max(dot(d, s), 0.0);
	vec3 col;
	if (h >= 0.0) {
		float t = pow(clamp(h, 0.0, 1.0), 0.5);
		col = mix(horizon_col, mid_col, smoothstep(0.0, 0.35, t));
		col = mix(col, zenith_col, smoothstep(0.25, 1.0, t));
		// dusty layers close to the horizon
		float layer = 0.5 + 0.5 * sin(d.x * 9.0 + d.z * 7.0) * sin(d.z * 5.0 - d.x * 3.0);
		col *= 1.0 - 0.08 * layer * (1.0 - smoothstep(0.0, 0.3, h));
	} else {
		col = mix(horizon_col, ground_col, clamp(-h * 6.0, 0.0, 1.0));
	}
	// sun glow, haze halo and a soft disc
	col += vec3(1.0, 0.7, 0.38) * pow(sd, 6.0) * 0.55;
	col += vec3(1.0, 0.72, 0.38) * pow(sd, 40.0) * 0.8;
	float disc = smoothstep(0.9972, 0.9988, sd);
	float core = smoothstep(0.9972, 0.9985, sd);
	col = mix(col, mix(vec3(1.0, 0.72, 0.4), vec3(1.0, 0.88, 0.66), core) * 1.9, disc);
	COLOR = col;
}
