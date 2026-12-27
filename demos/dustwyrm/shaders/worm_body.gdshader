shader_type spatial;
render_mode cull_back, specular_schlick_ggx;

varying vec3 v_loc;
varying vec4 v_tint;
varying vec4 v_cust;

void vertex() {
	v_loc = VERTEX;
	v_tint = COLOR;
	v_cust = INSTANCE_CUSTOM;
}

void fragment() {
	// v_loc is the position on a unit sphere that was stretched along the body,
	// so |z| near 1 is where two neighbouring segments overlap: darken it into a crease.
	float crease = smoothstep(0.2, 0.98, abs(v_loc.z));
	float ang = atan(v_loc.x, v_loc.y);
	float plates = 0.5 + 0.5 * sin(ang * 16.0) * sin(v_loc.z * 9.0 + v_cust.x);
	float belly = smoothstep(-0.1, -0.85, v_loc.y);
	float back = smoothstep(0.3, 0.95, v_loc.y);
	vec3 col = v_tint.rgb;
	col *= 1.0 - 0.5 * crease;
	col *= 0.9 + 0.1 * plates * (1.0 - crease);
	col = mix(col, col * 1.18 + vec3(0.04), back * 0.35);
	col = mix(col, vec3(0.7, 0.48, 0.3), belly * 0.55);
	ALBEDO = col * 0.78;
	ROUGHNESS = 0.62;
	SPECULAR = 0.35;
	RIM = 0.35;
	RIM_TINT = 0.6;
	// a faint warm glow in the creases, as if lit from inside
	EMISSION = vec3(1.0, 0.45, 0.15) * crease * 0.06 * v_tint.a;
}
