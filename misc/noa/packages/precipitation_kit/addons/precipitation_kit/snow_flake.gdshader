shader_type spatial;
// A snowflake: a soft round disk that always faces the camera. Fades out right in front of the eyes and at the edge
// of the snow volume.
render_mode unshaded, blend_mix, depth_draw_never, cull_disabled, shadows_disabled, fog_disabled;

uniform vec4 flake_color : source_color = vec4(0.95, 0.96, 0.98, 1.0);
uniform float strength : hint_range(0.0, 1.0) = 0.85;
uniform float near_start = 0.5;
uniform float near_end = 1.6;
uniform float fade_start = 9.0;
uniform float fade_end = 15.0;
uniform float sway = 0.3;           // metres the flakes drift sideways while they fall

varying float dist;

void vertex() {
	// face the camera, keep the particle's scale
	mat4 view_model = VIEW_MATRIX * mat4(INV_VIEW_MATRIX[0], INV_VIEW_MATRIX[1], INV_VIEW_MATRIX[2], MODEL_MATRIX[3]);
	float sx = length(MODEL_MATRIX[0].xyz);
	float sy = length(MODEL_MATRIX[1].xyz);
	view_model = view_model * mat4(vec4(sx, 0.0, 0.0, 0.0), vec4(0.0, sy, 0.0, 0.0), vec4(0.0, 0.0, 1.0, 0.0), vec4(0.0, 0.0, 0.0, 1.0));
	// each flake sways on its own phase
	float id = float(INSTANCE_ID);
	vec3 drift = vec3(sin(TIME * 1.1 + id * 1.7), 0.2 * sin(TIME * 1.9 + id * 0.7), cos(TIME * 0.9 + id * 2.3)) * sway;
	vec3 drift_view = (VIEW_MATRIX * vec4(drift, 0.0)).xyz;
	view_model[3] = vec4(view_model[3].xyz + drift_view, 1.0);
	MODELVIEW_MATRIX = view_model;
	dist = length(MODELVIEW_MATRIX[3].xyz);
}

void fragment() {
	float d = length(UV * 2.0 - 1.0);
	float disk = 1.0 - smoothstep(0.35, 1.0, d);
	float near = smoothstep(near_start, near_end, dist);
	float far = 1.0 - smoothstep(fade_start, fade_end, dist);
	ALBEDO = flake_color.rgb;
	ALPHA = strength * disk * near * far * COLOR.a;
}
