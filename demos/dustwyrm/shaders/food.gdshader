shader_type spatial;
render_mode unshaded, blend_add, depth_draw_never, cull_disabled, fog_disabled;

varying vec3 v_col;
varying float v_phase;

void vertex() {
	float size = INSTANCE_CUSTOM.y;
	v_phase = INSTANCE_CUSTOM.x;
	v_col = COLOR.rgb;
	vec3 center = (MODEL_MATRIX * vec4(0.0, 0.0, 0.0, 1.0)).xyz;
	center.y += 0.25 * sin(TIME * 2.0 + v_phase);
	// Fade very distant motes down so they do not shimmer in the haze.
	float dist = length((VIEW_MATRIX * vec4(center, 1.0)).xyz);
	size *= 1.0 - smoothstep(180.0, 320.0, dist);
	// camera-facing quad
	vec3 right = INV_VIEW_MATRIX[0].xyz;
	vec3 up = INV_VIEW_MATRIX[1].xyz;
	vec3 wpos = center + (right * VERTEX.x + up * VERTEX.y) * size;
	POSITION = PROJECTION_MATRIX * (VIEW_MATRIX * vec4(wpos, 1.0));
}

void fragment() {
	vec2 p = UV * 2.0 - 1.0;
	float d = length(p);
	float core = pow(clamp(1.0 - d, 0.0, 1.0), 2.2);
	float flare = pow(clamp(1.0 - abs(p.x) * 3.0, 0.0, 1.0) * clamp(1.0 - abs(p.y), 0.0, 1.0), 2.0)
		+ pow(clamp(1.0 - abs(p.y) * 3.0, 0.0, 1.0) * clamp(1.0 - abs(p.x), 0.0, 1.0), 2.0);
	float tw = 0.75 + 0.25 * sin(TIME * 3.0 + v_phase * 2.0);
	float a = (core * 1.4 + flare * 0.35) * tw;
	ALBEDO = v_col * a * 1.5;
	ALPHA = clamp(a, 0.0, 1.0);
}
