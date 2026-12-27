shader_type spatial;
render_mode cull_back, specular_schlick_ggx;

uniform vec3 tint : source_color = vec3(0.9, 0.8, 0.6);

varying vec4 v_col;
varying vec3 v_loc;

void vertex() {
	v_col = COLOR;
	v_loc = VERTEX;
}

void fragment() {
	vec3 c = mix(v_col.rgb, v_col.rgb * tint, v_col.a);
	float ang = atan(v_loc.x, v_loc.y);
	c *= 0.9 + 0.1 * sin(v_loc.z * 14.0) * v_col.a;
	ALBEDO = c * 0.8;
	ROUGHNESS = 0.6;
	SPECULAR = 0.4;
	RIM = 0.3;
	RIM_TINT = 0.5;
	if (v_col.a < 0.01 && v_col.r > 0.85 && v_col.b < 0.15) {
		EMISSION = vec3(1.0, 0.4, 0.1) * 1.6;
	}
}
