shader_type spatial;
// A bright planet: a small soft point that faces the camera. Added to the sky, so it shines over the stars.
render_mode unshaded, blend_add, depth_draw_never, cull_disabled, shadows_disabled, fog_disabled;

uniform vec3 tint : source_color = vec3(1.0, 0.95, 0.85);
uniform float intensity = 1.0;

void vertex() {
	mat4 view_model = VIEW_MATRIX * mat4(INV_VIEW_MATRIX[0], INV_VIEW_MATRIX[1], INV_VIEW_MATRIX[2], MODEL_MATRIX[3]);
	float sx = length(MODEL_MATRIX[0].xyz);
	float sy = length(MODEL_MATRIX[1].xyz);
	MODELVIEW_MATRIX = view_model * mat4(vec4(sx, 0.0, 0.0, 0.0), vec4(0.0, sy, 0.0, 0.0), vec4(0.0, 0.0, 1.0, 0.0), vec4(0.0, 0.0, 0.0, 1.0));
}

void fragment() {
	float r = length(UV * 2.0 - 1.0);
	float core = exp(-r * r * 14.0);
	float halo = 0.12 * exp(-r * 4.5) * (1.0 - smoothstep(0.8, 1.0, r));
	ALBEDO = tint * intensity * (core + halo);
	ALPHA = 1.0;
}
