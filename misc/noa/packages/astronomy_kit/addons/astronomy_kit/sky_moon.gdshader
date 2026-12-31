shader_type spatial;
// The moon as a disc that faces the camera, lit by the sun from where the sun really is: the phase and the tilt of the
// bright side come from the two directions, nothing is looked up. The surface is stylised (soft dark maria from noise), no photo.
render_mode unshaded, blend_mix, depth_draw_never, cull_disabled, shadows_disabled, fog_disabled;

uniform vec3 sun_direction = vec3(0.0, 1.0, 0.0);   // world space, towards the sun
uniform float brightness = 1.3;
uniform float day_fade : hint_range(0.0, 1.0) = 0.0;  // 1 in full daylight: the moon is paler against the blue sky
uniform float earthshine : hint_range(0.0, 0.2) = 0.03;
uniform vec3 tint : source_color = vec3(0.93, 0.92, 0.88);

float hash(vec2 p) {
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float vnoise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

void vertex() {
	mat4 view_model = VIEW_MATRIX * mat4(INV_VIEW_MATRIX[0], INV_VIEW_MATRIX[1], INV_VIEW_MATRIX[2], MODEL_MATRIX[3]);
	float sx = length(MODEL_MATRIX[0].xyz);
	float sy = length(MODEL_MATRIX[1].xyz);
	MODELVIEW_MATRIX = view_model * mat4(vec4(sx, 0.0, 0.0, 0.0), vec4(0.0, sy, 0.0, 0.0), vec4(0.0, 0.0, 1.0, 0.0), vec4(0.0, 0.0, 0.0, 1.0));
}

void fragment() {
	vec2 p = UV * 2.0 - 1.0;
	float r2 = dot(p, p);
	float edge = 1.0 - smoothstep(0.94, 1.0, sqrt(r2));
	vec3 n = vec3(p.x, -p.y, sqrt(max(1.0 - r2, 0.0)));   // view space: x right, y up, z to the viewer
	vec3 s = normalize((VIEW_MATRIX * vec4(sun_direction, 0.0)).xyz);
	float lit = pow(clamp(dot(n, s) * 1.15, 0.0, 1.0), 0.45);
	float maria = vnoise(n.xy * 3.2 + 7.0) * 0.55 + vnoise(n.xy * 7.5 + 1.0) * 0.3 + vnoise(n.xy * 17.0) * 0.15;
	float albedo = mix(0.55, 1.0, smoothstep(0.3, 0.7, maria));
	float shade = lit + earthshine * (1.0 - lit);
	ALBEDO = tint * albedo * shade * brightness;
	ALPHA = edge * (1.0 - 0.4 * day_fade) * clamp(shade * 12.0, 0.0, 1.0);
}
